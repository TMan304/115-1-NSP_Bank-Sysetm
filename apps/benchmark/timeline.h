// 壓測進行中的逐時統計，供即時儀表板與圖表使用。
#ifndef BANK_BENCHMARK_TIMELINE_H_
#define BANK_BENCHMARK_TIMELINE_H_

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "common/result.h"

namespace bank::benchmark {

// 一個 client thread 的即時進度：只有該 thread 寫入，timeline thread 讀取。
// 各 thread 使用不同的 cache line，記錄進度才不會互相拖慢。
struct alignas(64) LiveProgress {
  std::atomic<std::uint64_t> completed{0};
  std::atomic<std::uint64_t> errors{0};
  std::atomic<std::uint64_t> retries{0};
  std::atomic<std::int64_t> latency_sum_ns{0};
  // 上次取樣之後的最大值，取樣時歸零。
  std::atomic<std::int64_t> latency_max_ns{0};

  void RecordCompleted(std::int64_t latency_ns);
};

// 每隔固定時間把所有 thread 的進度加總，寫成一行 CSV 並立即 flush。
// 每行是「這段期間」的數值，不是累計值；各行 completed 的總和等於總請求數。
class Timeline {
 public:
  // `progress` 的內容必須存活到 Stop() 之後。
  static Result<std::unique_ptr<Timeline>> Open(
      const std::string& path, std::chrono::milliseconds interval,
      std::vector<LiveProgress*> progress);
  ~Timeline() { Stop(); }

  Timeline(const Timeline&) = delete;
  Timeline& operator=(const Timeline&) = delete;

  void Start();
  // 寫入最後一段（長度可能不足一個 interval）並結束。可重複呼叫。
  void Stop();

 private:
  using Clock = std::chrono::steady_clock;
  struct Totals {
    std::uint64_t completed = 0;
    std::uint64_t errors = 0;
    std::uint64_t retries = 0;
    std::int64_t latency_sum_ns = 0;
  };
  struct FileCloser {
    void operator()(std::FILE* file) const { std::fclose(file); }
  };

  Timeline(std::FILE* file, std::chrono::milliseconds interval,
           std::vector<LiveProgress*> progress)
      : file_(file), interval_(interval), progress_(std::move(progress)) {}

  void Run();
  void WriteRow();

  std::unique_ptr<std::FILE, FileCloser> file_;
  std::chrono::milliseconds interval_;
  std::vector<LiveProgress*> progress_;

  Clock::time_point start_;
  Totals previous_;

  std::mutex mutex_;
  std::condition_variable stop_changed_;
  bool stopping_ = false;
  std::thread thread_;
};

}  // namespace bank::benchmark

#endif  // BANK_BENCHMARK_TIMELINE_H_
