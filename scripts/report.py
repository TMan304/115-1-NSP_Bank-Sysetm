#!/usr/bin/env python3
"""把壓測數據轉成單一 HTML 圖表檔，可離線開啟，也可直接列印成 PDF。

用法：
  scripts/report.py -o build/report.html \\
      --run build/dashboard \\
      --sweep tmpfs=build/benchmark-tmpfs --sweep NVMe=build/benchmark-nvme

--run    scripts/dashboard.py 的輸出目錄：吞吐量隨時間的變化與復原過程
--sweep  scripts/benchmark.sh 的輸出目錄：不同 worker 數的比較，可重複指定

圖表由 report_template.html 內的 JavaScript 繪製，這裡只負責整理數據。
"""

import argparse
import csv
import json
import math
import pathlib
import sys

TEMPLATE = pathlib.Path(__file__).resolve().with_name("report_template.html")
PLACEHOLDER = "__REPORT_DATA__"
MAX_SWEEPS = 3  # 超過三個顏色就難以分辨


def nice_ceiling(value):
    """不小於 value 的整齊刻度，作為縱軸上限。"""
    if value <= 0:
        return 1
    magnitude = 10 ** math.floor(math.log10(value))
    for step in (1, 1.5, 2, 3, 4, 5, 6, 8, 10):
        if step * magnitude >= value:
            return step * magnitude
    return 10 * magnitude


def compact(value):
    return f"{value / 1000:g}K" if value >= 10000 else f"{value:g}"


def read_csv(path):
    with open(path, newline="") as file:
        return list(csv.DictReader(file))


def load_run(directory):
    run = json.loads((directory / "run.json").read_text())
    run["result"] = json.loads((directory / "result.json").read_text())
    run["samples"] = [{name: float(value) for name, value in row.items()}
                      for row in read_csv(directory / "timeline.csv")]
    return run


def load_sweep(label, directory):
    rows = []
    for row in read_csv(directory / "summary.csv"):
        rows.append({"workers": int(row["workers"]), "clients": int(row["clients"]),
                     "workload": row["workload"],
                     "throughput": float(row["throughput_rps"]),
                     "p50": float(row["p50_ms"]), "p99": float(row["p99_ms"]),
                     "errors": int(row["errors"]),
                     "consistent": row["consistent"] == "true"})
    return {"label": label, "rows": rows}


def write(output, run_dir=None, sweeps=()):
    """sweeps 為 [(名稱, 目錄), ...]。"""
    data = {"run": load_run(run_dir) if run_dir else None,
            "sweeps": [load_sweep(label, path) for label, path in sweeps]}
    # 避免數據中的 "</script>" 提早結束 script 標籤。
    text = json.dumps(data, ensure_ascii=False).replace("<", "\\u003c")
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(TEMPLATE.read_text().replace(PLACEHOLDER, text))


def parse_sweep(text):
    label, separator, path = text.partition("=")
    if not separator or not label or not path:
        raise argparse.ArgumentTypeError("格式為 名稱=目錄")
    return label, pathlib.Path(path)


def main():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("-o", "--output", type=pathlib.Path,
                        default=pathlib.Path("build/report.html"))
    parser.add_argument("--run", type=pathlib.Path)
    parser.add_argument("--sweep", type=parse_sweep, action="append", default=[])
    options = parser.parse_args()
    if options.run is None and not options.sweep:
        parser.error("至少需要 --run 或 --sweep")
    if len(options.sweep) > MAX_SWEEPS:
        parser.error(f"--sweep 最多 {MAX_SWEEPS} 組")
    try:
        write(options.output, options.run, options.sweep)
    except FileNotFoundError as error:
        sys.exit(f"找不到 {error.filename}，請先執行對應的腳本")
    print(f"圖表：{options.output}")


if __name__ == "__main__":
    main()
