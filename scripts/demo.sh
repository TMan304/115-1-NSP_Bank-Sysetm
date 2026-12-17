#!/usr/bin/env bash
# 示範各項安全性與可靠性機制，可直接用來擷取報告所需的畫面。
# 使用獨立的暫存資料目錄，不會影響既有資料。
#
# 用法：scripts/demo.sh [建置 preset，預設 release]
set -euo pipefail

cd "$(dirname "$0")/.."
readonly bin_dir="build/${1:-release}/bin"
export BANK_PORT="${DEMO_PORT:-19200}"
data_dir="$(mktemp -d)"
readonly data_dir
server_pid=""

cleanup() {
  [[ -n "$server_pid" ]] && kill -KILL "$server_pid" 2>/dev/null
  rm -rf "$data_dir"
}
trap cleanup EXIT

title() { printf '\n=== %s ===\n' "$1"; }
# 顯示指令後執行；指令失敗（例如示範登入錯誤）時繼續。
run() { echo "\$ bank-client $*"; "$bin_dir/bank-client" "$@" 2>&1 || true; }

start_server() {
  "$bin_dir/bank-server" --data-dir "$data_dir" "$@" &
  server_pid=$!
  "$bin_dir/bank-client" ping > /dev/null  # 會自動重試到 server 就緒
}

title "1. Startup: 1 master process and 4 worker processes"
start_server --failpoint mid_apply --idle-timeout-ms 3000
ps -o pid,ppid,stat,args --pid "$server_pid" --ppid "$server_pid" | cut -c1-78

title "2. Login: a wrong PIN is rejected"
run --pin 0000 balance

title "3. Basic operations"
run deposit 500 payroll
run withdraw 200

title "4. Crash recovery: worker killed with kill -9 after debit, before credit"
run transfer 2 700
echo "(client reconnected and resent automatically; audit confirms transfer ran once)"
run audit
run --account 2 audit

title "5. Heartbeat: idle timeout is 3 s, connection still works after 7 s idle"
{ echo "balance"; sleep 7; echo "balance"; } | "$bin_dir/bank-client" shell

title "6. Graceful shutdown: SIGINT"
kill -INT "$server_pid"
wait "$server_pid" && echo "server exit code: 0"
server_pid=""
echo "remaining processes: $(pgrep -fc -- "--data-dir $data_dir" || true)"
echo "remaining shared memory: $(find /dev/shm -name 'bank_system_*' | wc -l)"

title "7. Restart: the data is still there"
start_server
run balance
