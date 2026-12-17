#include "timeline.h"

#include <algorithm>
#include <cerrno>
#include <cstring>

namespace bank::benchmark {

void LiveProgress::RecordCompleted(std::int64_t latency_ns) {
  // 只有一個 thread 寫入，各欄位也不需要彼此同步，因此 relaxed 就足夠。
  completed.fetch_add(1, std::memory_order_relaxed);
  latency_sum_ns.fetch_add(latency_ns, std::memory_order_relaxed);
  if (latency_ns > latency_max_ns.load(std::memory_order_relaxed)) {
    latency_max_ns.store(latency_ns, std::memory_order_relaxed);
  }
}

Result<std::unique_ptr<Timeline>> Timeline::Open(
    const std::string& path, std::chrono::milliseconds interval,
    std::vector<LiveProgress*> progress) {
  std::FILE* file = std::fopen(path.c_str(), "w");
  if (file == nullptr) {
    return Error{ErrorCode::kIo,
                 "cannot write " + path + ": " + std::strerror(errno)};
  }
  return std::unique_ptr<Timeline>(
      new Timeline(file, interval, std::move(progress)));
}

void Timeline::Start() {
  std::fprintf(file_.get(),
               "elapsed_ms,completed,errors,retries,mean_ms,max_ms\n");
  std::fflush(file_.get());
  start_ = Clock::now();
  thread_ = std::thread([this] { Run(); });
}

void Timeline::Stop() {
  if (!thread_.joinable()) return;
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    stopping_ = true;
  }
  stop_changed_.notify_one();
  thread_.join();
}

void Timeline::Run() {
  // 以絕對時間計算下一次取樣，誤差才不會逐次累積。
  Clock::time_point next = start_ + interval_;
  std::unique_lock<std::mutex> lock(mutex_);
  while (!stop_changed_.wait_until(lock, next, [this] { return stopping_; })) {
    WriteRow();
    next += interval_;
  }
  WriteRow();
}

void Timeline::WriteRow() {
  Totals totals;
  std::int64_t max_ns = 0;
  for (LiveProgress* progress : progress_) {
    totals.completed += progress->completed.load(std::memory_order_relaxed);
    totals.errors += progress->errors.load(std::memory_order_relaxed);
    totals.retries += progress->retries.load(std::memory_order_relaxed);
    totals.latency_sum_ns +=
        progress->latency_sum_ns.load(std::memory_order_relaxed);
    max_ns = std::max(max_ns, progress->latency_max_ns.exchange(
                                  0, std::memory_order_relaxed));
  }

  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
      Clock::now() - start_);
  const std::uint64_t completed = totals.completed - previous_.completed;
  const auto latency_sum_ns =
      static_cast<double>(totals.latency_sum_ns - previous_.latency_sum_ns);
  const double mean_ms =
      completed == 0 ? 0
                     : latency_sum_ns / static_cast<double>(completed) / 1e6;
  std::fprintf(
      file_.get(), "%lld,%llu,%llu,%llu,%.3f,%.3f\n",
      static_cast<long long>(elapsed.count()),
      static_cast<unsigned long long>(completed),
      static_cast<unsigned long long>(totals.errors - previous_.errors),
      static_cast<unsigned long long>(totals.retries - previous_.retries),
      mean_ms, static_cast<double>(max_ns) / 1e6);
  std::fflush(file_.get());
  previous_ = totals;
}

}  // namespace bank::benchmark
