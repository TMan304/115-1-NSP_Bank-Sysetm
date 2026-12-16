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

title "1. 啟動：1 個 master process 與 4 個 worker process"
start_server --failpoint mid_apply --idle-timeout-ms 3000
ps -o pid,ppid,stat,args --pid "$server_pid" --ppid "$server_pid" | cut -c1-78

title "2. 登入驗證：PIN 錯誤會被拒絕"
run --pin 0000 balance

title "3. 基本操作"
run deposit 500 payroll
run withdraw 200

title "4. 當機復原：轉帳扣款後、入帳前，worker 被 kill -9"
run transfer 2 700
echo "（client 已自動重連並重送，下面確認只執行一次）"
run audit
run --account 2 audit

title "5. 心跳：閒置逾時為 3 秒，閒置 7 秒後連線仍可使用"
{ echo "balance"; sleep 7; echo "balance"; } | "$bin_dir/bank-client" shell

title "6. Graceful shutdown：SIGINT"
kill -INT "$server_pid"
wait "$server_pid" && echo "server exit code: 0"
server_pid=""
echo "殘留的 process：$(pgrep -fc -- "--data-dir $data_dir" || true)"
echo "殘留的 shared memory：$(find /dev/shm -name 'bank_system_*' | wc -l)"

title "7. 重新啟動：資料仍然存在"
start_server
run balance
