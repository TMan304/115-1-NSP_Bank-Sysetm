#!/usr/bin/env python3
"""即時儀表板：壓測進行中，持續 kill -9 worker process，觀察服務如何復原。

啟動獨立的 bank-server 與 bank-benchmark，在終端機顯示吞吐量、process 狀態與
復原事件；結束後輸出原始數據與 HTML 圖表。只使用 Python 標準函式庫，並且使用
獨立的暫存資料目錄，不會影響既有資料。

用法：scripts/dashboard.py [--seconds 30] [--kill-every 5] [--data-dir DIR] ...
按鍵：k 立即 kill 一個 worker process，q 中止
"""

import argparse
import datetime
import json
import os
import pathlib
import random
import re
import select
import shutil
import signal
import subprocess
import sys
import tempfile
import termios
import threading
import time
import tty
import unicodedata

import report

ROOT = pathlib.Path(__file__).resolve().parent.parent
SAMPLE_MS = 50  # bank-benchmark 每筆逐時數據涵蓋的時間
REFRESH_SECONDS = 0.2
CHART_ROWS = 8
VISIBLE_EVENTS = 8

# Master process 在 10 秒內遇到超過 5 次崩潰就會放棄（見 master.cc），
# 因此限制 kill 的頻率，避免示範到一半 server 自行結束。
MAX_KILLS_IN_WINDOW = 4
KILL_WINDOW_SECONDS = 10

PLAIN, BOLD, DIM = "", "1", "2"
RED, GREEN, YELLOW, BLUE = "31", "32", "33", "34"


# ---------------------------------------------------------------- 終端機輸出


def display_width(text):
    """中文字在終端機佔兩格，不能直接使用 len()。"""
    return sum(2 if unicodedata.east_asian_width(c) in "WF" else 1 for c in text)


def pad(text, width):
    return text + " " * max(0, width - display_width(text))


def render_line(spans, width):
    """把 [(樣式, 文字), ...] 轉成 ANSI 字串，超出 width 的部分截斷。"""
    output, used = [], 0
    for style, text in spans:
        kept = ""
        for char in text:
            char_width = display_width(char)
            if used + char_width > width:
                break
            kept += char
            used += char_width
        output.append(f"\033[{style}m{kept}\033[0m" if style else kept)
    return "".join(output)


class Screen:
    """使用 alternate screen 逐格更新；離開時還原終端機設定。

    輸出不是終端機時（例如導向檔案）不顯示動畫，也不讀取按鍵。
    """

    def __init__(self):
        self.live = sys.stdin.isatty() and sys.stdout.isatty()

    def __enter__(self):
        if self.live:
            self._saved = termios.tcgetattr(sys.stdin)
            tty.setcbreak(sys.stdin)
            sys.stdout.write("\033[?1049h\033[?25l")
        return self

    def __exit__(self, *_):
        if self.live:
            termios.tcsetattr(sys.stdin, termios.TCSADRAIN, self._saved)
            sys.stdout.write("\033[?25h\033[?1049l")
            sys.stdout.flush()

    def width(self):
        return min(shutil.get_terminal_size((100, 40)).columns - 1, 110)

    def draw(self, lines):
        if not self.live:
            return
        body = "\033[K\n".join(render_line(line, self.width()) for line in lines)
        sys.stdout.write("\033[H" + body + "\033[J")
        sys.stdout.flush()

    def read_key(self, timeout):
        """等待按鍵，最多 timeout 秒；同時作為畫面更新的間隔。"""
        if not self.live:
            time.sleep(timeout)
            return None
        ready, _, _ = select.select([sys.stdin], [], [], timeout)
        return os.read(sys.stdin.fileno(), 1).decode(errors="ignore") if ready else None


# ---------------------------------------------------------------- Server


class Server:
    """啟動 bank-server，並從 /proc 與日誌觀察它的狀態。"""

    LOG_LINE = re.compile(r"\[(.+?)\]\[\d+\]\[(\w+) *\]\[(.+?):\d+\] (.*)")

    def __init__(self, binary, options, data_dir):
        self.worker_count = options.workers
        self.logs = []  # (monotonic 時間, level, 訊息)
        self.recovery_ms = []  # 每次復原所花的時間，依日誌的 timestamp 計算
        self._crashed_at = None
        self._cpu_previous = {}
        self.process = subprocess.Popen(
            [binary, "--port", str(options.port), "--workers", str(options.workers),
             "--data-dir", data_dir],
            stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
        # 只有這個 thread 會 append，main thread 只讀取，因此不需要 lock。
        self._reader = threading.Thread(target=self._read_log, daemon=True)
        self._reader.start()

    def _read_log(self):
        for line in self.process.stderr:
            match = self.LOG_LINE.match(line)
            if not match:
                continue
            timestamp, level, source, message = match.groups()
            # 只顯示監督與復原的訊息，不顯示個別連線。
            if source not in ("master.cc", "storage.cc"):
                continue
            at = datetime.datetime.strptime(timestamp, "%Y-%m-%d %H:%M:%S.%f")
            if "killed by signal" in message:
                self._crashed_at = at
            elif "recovery complete" in message and self._crashed_at:
                elapsed = at - self._crashed_at
                self.recovery_ms.append(elapsed.total_seconds() * 1000)
                self._crashed_at = None
            self.logs.append((time.monotonic(), level, message))

    def wait_until_ready(self):
        """等到開始 listen。若 port 已被使用，回傳 False，避免壓測到別的 server。"""
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline and self.process.poll() is None:
            if any(message.startswith("listening on") for _, _, message in self.logs):
                return True
            time.sleep(0.01)
        return False

    def workers(self):
        pid = self.process.pid
        try:
            text = pathlib.Path(f"/proc/{pid}/task/{pid}/children").read_text()
        except OSError:
            return []
        return [int(child) for child in text.split()]

    def cpu_percent(self, pid):
        """自上次呼叫以來的 CPU 使用率；100% 代表用滿一個核心。"""
        try:
            stat = pathlib.Path(f"/proc/{pid}/stat").read_text()
        except OSError:
            return 0.0
        # 第 2 欄是 process 名稱，可能含有空白，因此從右括號之後開始切。
        fields = stat.rsplit(")", 1)[1].split()
        ticks = int(fields[11]) + int(fields[12])  # utime + stime
        now = time.monotonic()
        before_ticks, before = self._cpu_previous.get(pid, (ticks, now))
        self._cpu_previous[pid] = (ticks, now)
        if now <= before:
            return 0.0
        return 100 * (ticks - before_ticks) / os.sysconf("SC_CLK_TCK") / (now - before)

    @staticmethod
    def connections(pid):
        """Worker process 的 socket 數，扣除從 master process 繼承的 listener。"""
        count = 0
        try:
            for fd in os.scandir(f"/proc/{pid}/fd"):
                count += os.readlink(fd.path).startswith("socket:")
        except OSError:
            pass  # 讀取途中 process 結束，或 fd 剛好關閉
        return max(0, count - 1)

    def stop(self):
        if self.process.poll() is None:
            self.process.send_signal(signal.SIGTERM)
            try:
                self.process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                self.process.kill()
        self._reader.join(timeout=1)
        return self.process.wait()


# ---------------------------------------------------------------- 壓測


class Load:
    """執行 bank-benchmark，並經由 pipe 即時接收逐時數據。"""

    def __init__(self, binary, options, output_dir):
        self.samples = []  # 每筆為一段 SAMPLE_MS 的 dict，欄位見 timeline.h
        self.started_at = None  # 所有連線就緒、開始計時的時間
        self._csv_path = output_dir / "timeline.csv"
        self.text_path = output_dir / "benchmark.txt"
        read_fd, write_fd = os.pipe()
        with open(self.text_path, "w") as text:
            self.process = subprocess.Popen(
                [binary, "--port", str(options.port),
                 "--clients", str(options.clients), "--workload", options.workload,
                 "--duration-ms", str(options.seconds * 1000),
                 "--request-timeout-ms", "20000", "--max-attempts", "30",
                 "--json", str(output_dir / "result.json"),
                 "--timeline", f"/dev/fd/{write_fd}",
                 "--timeline-interval-ms", str(SAMPLE_MS)],
                stdout=text, stderr=subprocess.STDOUT, pass_fds=[write_fd])
        os.close(write_fd)  # 只留壓測程式持有，它結束時才會讀到 EOF
        self._reader = threading.Thread(target=self._read, args=(read_fd,), daemon=True)
        self._reader.start()

    def _read(self, read_fd):
        with os.fdopen(read_fd) as pipe, open(self._csv_path, "w") as csv_file:
            header = pipe.readline()
            if not header:
                return
            self.started_at = time.monotonic()
            csv_file.write(header)
            names = header.strip().split(",")
            for line in pipe:
                csv_file.write(line)
                self.samples.append(dict(zip(names, map(float, line.split(",")))))

    def elapsed(self):
        return 0.0 if self.started_at is None else time.monotonic() - self.started_at

    def total(self, name):
        return int(sum(sample[name] for sample in self.samples))

    def finish(self):
        """等待結束。Exit code 0 代表沒有錯誤，而且餘額總和正確。"""
        code = self.process.wait()
        self._reader.join(timeout=5)
        return code

    def stop(self):
        if self.process.poll() is None:
            self.process.kill()
        self.process.wait()


# ---------------------------------------------------------------- 畫面


def throughput_chart(samples, kills, options, width):
    """長條圖：橫軸固定為整段測試時間，kill 的位置以 ▲ 標示。"""
    axis = 7
    columns = max(10, width - axis - 2)
    total_samples = options.seconds * 1000 // SAMPLE_MS
    per_column = max(1, -(-total_samples // columns))  # 無條件進位
    used_columns = -(-total_samples // per_column)
    # 最後一筆可能遠短於 SAMPLE_MS，換算成速率會失真，因此不畫。
    complete = samples[:total_samples]
    rates = []
    for start in range(0, len(complete), per_column):
        group = complete[start:start + per_column]
        completed = sum(sample["completed"] for sample in group)
        rates.append(completed * 1000 / SAMPLE_MS / len(group))
    top = report.nice_ceiling(max(rates, default=1))

    lines = []
    for row in range(CHART_ROWS, 0, -1):
        label = {CHART_ROWS: report.compact(top),
                 CHART_ROWS // 2: report.compact(top / 2)}.get(row, "")
        bars = ""
        for rate in rates:
            eighths = round(rate / top * CHART_ROWS * 8) - (row - 1) * 8
            bars += " ▁▂▃▄▅▆▇█"[min(8, max(0, eighths))]
        lines.append([(DIM, label.rjust(axis - 1) + " │"), (BLUE, bars)])
    lines.append([(DIM, "0".rjust(axis - 1) + " └" + "─" * used_columns)])

    markers = [" "] * used_columns
    for kill in kills:
        column = int(kill["at_s"] * 1000 / SAMPLE_MS / per_column)
        if column < used_columns:
            markers[column] = "▲"
    lines.append([(RED, " " * (axis + 1) + "".join(markers))])
    return lines


def process_lines(server):
    pids = server.workers()
    master = server.process.pid
    lines = [[(BOLD, "Process"),
              (DIM, "   all worker PIDs change after each recovery")],
             [(PLAIN, f"  master  {master:>8}  CPU {server.cpu_percent(master):4.0f}%")]]
    for pid in pids[:8]:
        cpu = server.cpu_percent(pid)
        bar = "█" * round(min(cpu, 100) / 5)
        lines.append([(PLAIN, f"  worker  {pid:>8}  CPU {cpu:4.0f}%  "),
                      (BLUE, bar.ljust(20)),
                      (PLAIN, f"  {server.connections(pid):>4} connections")])
    if len(pids) > 8:
        lines.append([(DIM, f"  ... and {len(pids) - 8} more workers")])
    # 復原期間 worker 數會短暫減少，補上空行讓畫面不會跳動。
    expected = min(server.worker_count, 9)
    lines += [[]] * (expected - min(len(pids), 9))
    return lines


def build_frame(options, storage, server, load, kills, processes, status, width):
    finished = load.process.poll() is not None
    # 進行中顯示最近 0.5 秒，結束後顯示整段測試的平均。
    recent = load.samples if finished else load.samples[-500 // SAMPLE_MS:]
    seconds = (load.samples[-1]["elapsed_ms"] / 1000 if finished and recent
               else len(recent) * SAMPLE_MS / 1000 or 1)
    completed = sum(sample["completed"] for sample in recent)
    latency_sum = sum(sample["mean_ms"] * sample["completed"] for sample in recent)
    errors = load.total("errors")
    slowest = max((sample["max_ms"] for sample in load.samples), default=0)
    recovery = f"{server.recovery_ms[-1]:.0f} ms" if server.recovery_ms else "—"
    shown_elapsed = min(load.elapsed(), options.seconds)

    lines = [
        [(BOLD, "bank-server live dashboard"),
         (DIM, f"   {options.clients} connections · {options.workload} · "
               f"{storage} · {shown_elapsed:.0f}/{options.seconds} s")],
        [],
        [(PLAIN, pad("Avg throughput" if finished else "Throughput", 16)),
         (BOLD, pad(f"{completed / seconds:,.0f} req/s", 16)),
         (PLAIN, pad("Mean latency", 15)),
         (BOLD, pad(f"{latency_sum / completed:.2f} ms" if completed else "—", 10)),
         (PLAIN, pad("Slowest request", 17)), (BOLD, f"{slowest:,.0f} ms")],
        [(PLAIN, pad("Completed", 16)), (BOLD, pad(f"{load.total('completed'):,}", 16)),
         (PLAIN, pad("Errors", 15)),
         (RED if errors else GREEN, pad(f"{errors:,}", 10)),
         (PLAIN, pad("Auto retries", 17)), (BOLD, f"{load.total('retries'):,}")],
        [(PLAIN, pad("kill -9 count", 16)), (BOLD, pad(f"{len(kills)}", 16)),
         (PLAIN, pad("Last recovery", 15)), (BOLD, pad(recovery, 10)),
         (DIM, "crash detected to workers running")],
        [],
        [(BOLD, "Throughput (req/s)"), (RED, "   ▲ "), (DIM, "kill -9 one worker process")],
    ]
    lines += throughput_chart(load.samples, kills, options, width)
    lines += processes
    lines += [[], [(BOLD, "Events")]]

    origin = load.started_at
    events = server.logs[-VISIBLE_EVENTS:]
    for at, level, message in events:
        when = "" if origin is None or at < origin else f"{at - origin:.1f}s"
        style = {"WARN": YELLOW, "ERROR": RED}.get(level, PLAIN)
        lines.append([(DIM, when.rjust(7) + "  "), (style, message)])
    lines += [[]] * (VISIBLE_EVENTS - len(events))
    lines += [[], status]
    return lines


# ---------------------------------------------------------------- 主流程


def kill_one_worker(server, load, kills):
    """kill -9 一個隨機的 worker process；回傳無法執行的原因，成功則為 None。"""
    now = load.elapsed()
    recent = [kill for kill in kills if now - kill["at_s"] < KILL_WINDOW_SECONDS]
    if len(recent) >= MAX_KILLS_IN_WINDOW:
        return "Too many kills in a short time; the server would give up. Please wait"
    workers = server.workers()
    recovering = len(server.recovery_ms) < len(kills)
    if load.started_at is None or recovering or len(workers) < server.worker_count:
        return "Workers are not ready yet"
    pid = random.choice(workers)
    os.kill(pid, signal.SIGKILL)
    kills.append({"at_s": round(now, 3), "pid": pid})
    return None


def run_live(screen, options, storage, server, load, kills):
    """更新畫面直到壓測結束。回傳最後的 process 狀態；使用者中止時回傳 None。"""
    hint = [(DIM, "[k] kill -9 one worker process   [q] quit")]
    notice, notice_until = None, 0.0
    next_kill = options.kill_every or float("inf")
    processes = process_lines(server)
    while load.process.poll() is None and server.process.poll() is None:
        now = load.elapsed()
        # 最後一秒不再 kill，讓圖表看得到完整的復原過程。
        if next_kill <= now < options.seconds - 1:
            kill_one_worker(server, load, kills)
            next_kill += options.kill_every
        # 時間到之後連線會陸續關閉，保留最後一次壓測中的狀態。
        if now < options.seconds:
            processes = process_lines(server)
        status = [(YELLOW, notice)] if notice and now < notice_until else hint
        screen.draw(build_frame(options, storage, server, load, kills, processes,
                                status, screen.width()))
        key = screen.read_key(REFRESH_SECONDS)
        if key == "q":
            return None
        if key == "k":
            notice, notice_until = kill_one_worker(server, load, kills), now + 3
    return processes


def describe_storage(directory):
    result = subprocess.run(["stat", "-f", "-c", "%T", directory],
                            capture_output=True, text=True, check=True)
    name = result.stdout.strip()
    return "tmpfs (in memory)" if name == "tmpfs" else name


def parse_options():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--seconds", type=int, default=30, help="壓測秒數（30）")
    parser.add_argument("--clients", type=int, default=100, help="並行連線數（100）")
    parser.add_argument("--workers", type=int, default=4, help="worker 數（4）")
    parser.add_argument("--workload", default="mixed",
                        choices=["mixed", "read", "write"], help="請求組合（mixed）")
    parser.add_argument("--kill-every", type=float, default=5,
                        help="每隔幾秒自動 kill 一個 worker，0 代表只用按鍵（5）")
    parser.add_argument("--data-dir", default="/dev/shm",
                        help="暫存資料目錄的上層，決定使用哪個儲存裝置（/dev/shm）")
    parser.add_argument("--output", type=pathlib.Path,
                        default=ROOT / "build/dashboard", help="輸出目錄")
    parser.add_argument("--port", type=int, default=19300)
    parser.add_argument("--preset", default="release", help="使用的建置 preset")
    options = parser.parse_args()
    if options.seconds < 2 or options.clients < 1 or options.workers < 1:
        parser.error("--seconds must be at least 2; --clients and --workers at least 1")
    if not os.access(options.data_dir, os.W_OK):
        parser.error(f"--data-dir is not writable: {options.data_dir}")
    shortest = KILL_WINDOW_SECONDS / MAX_KILLS_IN_WINDOW
    if options.kill_every and options.kill_every < shortest:
        parser.error(f"--kill-every must be 0 or at least {shortest} seconds, "
                     "or the server gives up and stops")
    return options


def main():
    options = parse_options()
    bin_dir = ROOT / "build" / options.preset / "bin"
    if not (bin_dir / "bank-benchmark").exists():
        sys.exit("Build first: cmake --preset release && cmake --build --preset release")
    options.output.mkdir(parents=True, exist_ok=True)
    # 讓 SIGTERM 與 Ctrl-C 走相同的清理流程，不會留下 server 或暫存資料。
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))

    data_dir = tempfile.mkdtemp(prefix="bank-dashboard-", dir=options.data_dir)
    storage = describe_storage(data_dir)
    kills, server, load = [], None, None
    try:
        server = Server(bin_dir / "bank-server", options, data_dir)
        if not server.wait_until_ready():
            print("Server failed to start:", *[log[2] for log in server.logs[-3:]],
                  sep="\n  ", file=sys.stderr)
            return 1
        load = Load(bin_dir / "bank-benchmark", options, options.output)
        with Screen() as screen:
            processes = run_live(screen, options, storage, server, load, kills)
            width = screen.width()
        if processes is None:
            print("Aborted")
            return 1
        if load.process.poll() is None:
            load.stop()  # Server 已經結束，壓測不可能成功
            print("Server stopped unexpectedly. Last messages:", file=sys.stderr)
            for _, _, message in server.logs[-5:]:
                print("  " + message, file=sys.stderr)
            return 1
        passed = load.finish() == 0
        verdict = ((GREEN, "✔ PASSED: no errors, and the total balance is correct") if passed
                   else (RED, f"✘ FAILED: see {load.text_path}"))
        # 離開 alternate screen 後重印最後一格，方便截圖。
        frame = build_frame(options, storage, server, load, kills, processes,
                            [verdict], width)
        print("\n".join(render_line(line, width) for line in frame))
    except KeyboardInterrupt:
        print("Aborted")
        return 130
    finally:
        if load is not None:
            load.stop()
        if server is not None:
            server.stop()
        shutil.rmtree(data_dir, ignore_errors=True)

    for kill, recovery in zip(kills, server.recovery_ms):
        kill["recovery_ms"] = round(recovery, 1)
    run = {"clients": options.clients, "workers": options.workers,
           "workload": options.workload, "seconds": options.seconds,
           "storage": storage, "sample_ms": SAMPLE_MS, "kills": kills}
    (options.output / "run.json").write_text(
        json.dumps(run, ensure_ascii=False, indent=2) + "\n")
    html = options.output / "report.html"
    report.write(html, run_dir=options.output)
    print(f"\nReport: {html}")
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
