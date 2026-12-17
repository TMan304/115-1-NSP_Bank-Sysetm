#!/usr/bin/env bash
# 以不同的 worker 數與 workload 執行壓測，輸出 CSV 摘要。
#
# 用法：scripts/benchmark.sh [輸出目錄]
# 可用環境變數調整（括號內為預設值）：
#   BENCH_DATA_DIR   server 資料目錄的上層，應放在要測試的磁碟上（輸出目錄）
#   BENCH_WORKERS    worker 數清單（"1 2 4 8"）
#   BENCH_CLIENTS    並行 client 數清單（"100"）
#   BENCH_WORKLOADS  workload 清單（"read mixed write"）
#   BENCH_SECONDS    每組測試的秒數（10）
#   BENCH_PORT       使用的 port（19100）
set -euo pipefail

cd "$(dirname "$0")/.."
readonly bin_dir="build/release/bin"
readonly output_dir="${1:-build/benchmark}"
readonly data_dir="${BENCH_DATA_DIR:-$output_dir}/bank-bench-data"
readonly port="${BENCH_PORT:-19100}"
read -r -a workers_list <<< "${BENCH_WORKERS:-1 2 4 8}"
read -r -a clients_list <<< "${BENCH_CLIENTS:-100}"
read -r -a workloads <<< "${BENCH_WORKLOADS:-read mixed write}"
readonly duration_ms=$(( ${BENCH_SECONDS:-10} * 1000 ))

if [[ ! -x "$bin_dir/bank-server" ]]; then
  echo "請先建置：cmake --preset release && cmake --build --preset release" >&2
  exit 1
fi

server_pid=""
stop_server() {
  if [[ -n "$server_pid" ]]; then
    kill -TERM "$server_pid" 2>/dev/null || true
    wait "$server_pid" || true
    server_pid=""
  fi
  rm -rf "$data_dir"
}
trap stop_server EXIT

# 從 JSON 報告的 "all" 那一行取出指定的 latency 欄位。
latency() { sed -n "s/.*\"all\".*\"$2\": \([0-9.e+-]*\).*/\1/p" "$1"; }
field() { sed -n "s/^  \"$2\": \([^,]*\),*$/\1/p" "$1"; }

mkdir -p "$output_dir"
readonly summary="$output_dir/summary.csv"
echo "workers,clients,workload,throughput_rps,p50_ms,p95_ms,p99_ms,errors,consistent" \
  | tee "$summary"

for workers in "${workers_list[@]}"; do
  for clients in "${clients_list[@]}"; do
    rm -rf "$data_dir"
    "$bin_dir/bank-server" --port "$port" --workers "$workers" \
      --data-dir "$data_dir" --log-level warn &
    server_pid=$!
    for workload in "${workloads[@]}"; do
      report="$output_dir/w${workers}_c${clients}_${workload}.json"
      # Client 會自動重試連線，因此不需要另外等待 server 啟動。
      "$bin_dir/bank-benchmark" --port "$port" --clients "$clients" \
        --workload "$workload" --duration-ms "$duration_ms" \
        --request-timeout-ms 60000 --json "$report" > "${report%.json}.txt"
      echo "$workers,$clients,$workload,$(field "$report" throughput_rps),$(latency "$report" p50),$(latency "$report" p95),$(latency "$report" p99),$(field "$report" errors),$(field "$report" consistent)" \
        | tee -a "$summary"
    done
    stop_server
  done
done
echo "完整報告位於 $output_dir"
