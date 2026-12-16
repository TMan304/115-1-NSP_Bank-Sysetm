// 壓測核心：N 個 thread 各自使用一條連線，同時對 server 送出請求。
#ifndef BANK_BENCHMARK_LOAD_GENERATOR_H_
#define BANK_BENCHMARK_LOAD_GENERATOR_H_

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "client/bank_client.h"
#include "common/result.h"
#include "common/types.h"

namespace bank::benchmark {

enum class Operation { kBalance, kDeposit, kWithdraw, kTransfer };
constexpr std::size_t kOperationCount = 4;
const char* OperationName(Operation operation);

enum class Workload {
  kMixed,  // 50% 查詢、20% 儲值、10% 提款、20% 轉帳
  kRead,   // 100% 查詢
  kWrite,  // 100% 轉帳
};
Result<Workload> ParseWorkload(const std::string& name);

struct LoadOptions {
  client::ClientOptions connection;
  std::size_t client_count = 100;
  // 參與的帳號為 1..account_count，第 i 個 client 使用帳號 i % account_count + 1。
  AccountId account_count = 100;
  Workload workload = Workload::kMixed;
  std::chrono::milliseconds duration{10000};
  // 每個 client 的請求數；0 代表改以 duration 決定何時停止。
  std::uint64_t requests_per_client = 0;
  // 非空字串時，把逐時統計寫入這個 CSV 檔（見 timeline.h）。
  std::string timeline_path;
  std::chrono::milliseconds timeline_interval{200};
};

struct LoadReport {
  std::chrono::duration<double> elapsed{0};
  std::array<std::vector<std::int64_t>, kOperationCount> latencies_ns;
  std::uint64_t rejected = 0;  // 餘額不足等正常的業務拒絕
  std::uint64_t errors = 0;    // 重試後仍然失敗
  std::uint64_t retries = 0;
  std::vector<std::string> error_samples;

  // 一致性檢查：所有參與帳戶的餘額總和，應等於測試前總和 + 儲值 - 提款。
  Money expected_total = 0;
  Money actual_total = 0;
  bool consistent() const { return expected_total == actual_total; }
};

// 無法開始測試（例如連不上 server）時回傳錯誤；個別請求的失敗記錄在報告中。
Result<LoadReport> RunLoad(const LoadOptions& options);

}  // namespace bank::benchmark

#endif  // BANK_BENCHMARK_LOAD_GENERATOR_H_
