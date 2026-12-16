#include "report.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <numeric>
#include <vector>

namespace bank::benchmark {
namespace {

struct Summary {
  std::string name;
  std::size_t count = 0;
  double mean_ms = 0;
  double p50_ms = 0;
  double p95_ms = 0;
  double p99_ms = 0;
  double max_ms = 0;
};

double ToMs(std::int64_t nanoseconds) {
  return static_cast<double>(nanoseconds) / 1e6;
}

// Nearest-rank percentile：至少有 percent% 的樣本小於或等於回傳值。
double PercentileMs(const std::vector<std::int64_t>& sorted, double percent) {
  const double rank =
      std::ceil(percent / 100.0 * static_cast<double>(sorted.size()));
  const auto index = static_cast<std::size_t>(std::max(rank, 1.0)) - 1;
  return ToMs(sorted[std::min(index, sorted.size() - 1)]);
}

Summary Summarize(std::string name, std::vector<std::int64_t> latencies) {
  Summary summary;
  summary.name = std::move(name);
  summary.count = latencies.size();
  if (latencies.empty()) return summary;
  std::sort(latencies.begin(), latencies.end());
  const double sum = std::accumulate(
      latencies.begin(), latencies.end(), 0.0,
      [](double total, std::int64_t value) { return total + ToMs(value); });
  summary.mean_ms = sum / static_cast<double>(latencies.size());
  summary.p50_ms = PercentileMs(latencies, 50);
  summary.p95_ms = PercentileMs(latencies, 95);
  summary.p99_ms = PercentileMs(latencies, 99);
  summary.max_ms = ToMs(latencies.back());
  return summary;
}

// 第一項為全部操作合計，其後是各種有執行過的操作。
std::vector<Summary> SummarizeAll(const LoadReport& report) {
  std::vector<std::int64_t> all;
  for (const auto& latencies : report.latencies_ns) {
    all.insert(all.end(), latencies.begin(), latencies.end());
  }
  std::vector<Summary> summaries;
  summaries.push_back(Summarize("all", std::move(all)));
  for (std::size_t i = 0; i < kOperationCount; ++i) {
    if (report.latencies_ns[i].empty()) continue;
    summaries.push_back(Summarize(OperationName(static_cast<Operation>(i)),
                                  report.latencies_ns[i]));
  }
  return summaries;
}

double ErrorRatePercent(std::size_t completed, std::uint64_t errors) {
  const double total =
      static_cast<double>(completed) + static_cast<double>(errors);
  return total > 0 ? 100.0 * static_cast<double>(errors) / total : 0;
}

}  // namespace

void PrintReport(const LoadOptions& options, const LoadReport& report) {
  const std::vector<Summary> summaries = SummarizeAll(report);
  const std::size_t completed = summaries.front().count;

  std::printf("Clients     : %zu concurrent connections\n",
              options.client_count);
  std::printf("Elapsed     : %.2f s\n", report.elapsed.count());
  std::printf("Completed   : %zu requests (%llu rejected by business rules)\n",
              completed, static_cast<unsigned long long>(report.rejected));
  std::printf("Throughput  : %.0f requests/s\n",
              static_cast<double>(completed) / report.elapsed.count());
  std::printf("Errors      : %llu (%.3f%%), retries: %llu\n",
              static_cast<unsigned long long>(report.errors),
              ErrorRatePercent(completed, report.errors),
              static_cast<unsigned long long>(report.retries));
  std::printf("Consistency : %s (expected total %lld, actual %lld)\n\n",
              report.consistent() ? "OK" : "MISMATCH",
              static_cast<long long>(report.expected_total),
              static_cast<long long>(report.actual_total));

  std::printf("%-10s %10s %10s %10s %10s %10s %10s\n", "LATENCY ms", "count",
              "mean", "p50", "p95", "p99", "max");
  for (const Summary& summary : summaries) {
    std::printf("%-10s %10zu %10.3f %10.3f %10.3f %10.3f %10.3f\n",
                summary.name.c_str(), summary.count, summary.mean_ms,
                summary.p50_ms, summary.p95_ms, summary.p99_ms, summary.max_ms);
  }
  for (const std::string& sample : report.error_samples) {
    std::printf("error sample: %s\n", sample.c_str());
  }
}

Status WriteJsonReport(const std::string& path, const LoadOptions& options,
                       const LoadReport& report) {
  const std::vector<Summary> summaries = SummarizeAll(report);
  std::ofstream file(path);
  file << "{\n  \"clients\": " << options.client_count
       << ",\n  \"elapsed_s\": " << report.elapsed.count()
       << ",\n  \"throughput_rps\": "
       << static_cast<double>(summaries.front().count) / report.elapsed.count()
       << ",\n  \"rejected\": " << report.rejected
       << ",\n  \"errors\": " << report.errors
       << ",\n  \"retries\": " << report.retries
       << ",\n  \"consistent\": " << (report.consistent() ? "true" : "false")
       << ",\n  \"latency_ms\": {";
  for (std::size_t i = 0; i < summaries.size(); ++i) {
    const Summary& summary = summaries[i];
    file << (i == 0 ? "\n" : ",\n") << "    \"" << summary.name
         << "\": {\"count\": " << summary.count
         << ", \"mean\": " << summary.mean_ms << ", \"p50\": " << summary.p50_ms
         << ", \"p95\": " << summary.p95_ms << ", \"p99\": " << summary.p99_ms
         << ", \"max\": " << summary.max_ms << "}";
  }
  file << "\n  }\n}\n";
  file.close();
  if (!file) return Error{ErrorCode::kIo, "cannot write " + path};
  return OkStatus();
}

}  // namespace bank::benchmark
