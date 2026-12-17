#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>

#include "client/bank_client.h"
#include "common/option_parser.h"
#include "load_generator.h"
#include "report.h"

int main(int argc, char** argv) {
  bank::client::ConnectionFlags flags;
  std::int64_t clients = 100;
  std::int64_t accounts = 0;
  std::int64_t duration_ms = 10000;
  std::int64_t requests = 0;
  std::string workload_name = "mixed";
  std::string json_path;
  std::string timeline_path;
  std::int64_t timeline_interval_ms = 200;

  bank::OptionParser parser("bank-benchmark [options]");
  flags.Register(&parser);
  parser.AddInteger("clients", "BANK_BENCH_CLIENTS",
                    "Concurrent connections, one thread each", 1, 10000,
                    &clients);
  parser.AddInteger("accounts", "BANK_BENCH_ACCOUNTS",
                    "Use accounts 1..N; 0 means one per client, at least 2 "
                    "and at most 200",
                    0, 4096, &accounts);
  parser.AddString("workload", "BANK_BENCH_WORKLOAD", "mixed, read or write",
                   &workload_name);
  parser.AddInteger("duration-ms", "BANK_BENCH_DURATION_MS", "Test length", 100,
                    3600000, &duration_ms);
  parser.AddInteger("requests", "BANK_BENCH_REQUESTS",
                    "Requests per client; 0 means use --duration-ms", 0,
                    1000000000, &requests);
  parser.AddString("json", "BANK_BENCH_JSON", "Also write the result to a file",
                   &json_path);
  parser.AddString("timeline", "BANK_BENCH_TIMELINE",
                   "Write live per-interval statistics to a CSV file",
                   &timeline_path);
  parser.AddInteger("timeline-interval-ms", "BANK_BENCH_TIMELINE_INTERVAL_MS",
                    "Time covered by one --timeline row", 10, 60000,
                    &timeline_interval_ms);

  const auto positional = parser.Parse(argc, argv);
  const auto workload = bank::benchmark::ParseWorkload(workload_name);
  if (!positional.ok() || !workload.ok() || !positional.value().empty()) {
    const std::string reason =
        !positional.ok() ? positional.error().message
        : !workload.ok() ? workload.error().message
                         : "unexpected argument: " + positional.value().front();
    std::fprintf(stderr, "bank-benchmark: %s\nTry --help.\n", reason.c_str());
    return 2;
  }
  if (parser.help_requested()) {
    std::fputs(parser.Usage().c_str(), stdout);
    return 0;
  }
  if (accounts == 0) accounts = std::clamp<std::int64_t>(clients, 2, 200);
  if (accounts == 1 && workload.value() != bank::benchmark::Workload::kRead) {
    std::fprintf(stderr, "bank-benchmark: transfers need --accounts >= 2\n");
    return 2;
  }

  bank::benchmark::LoadOptions options;
  options.connection = flags.Build();
  options.client_count = static_cast<std::size_t>(clients);
  options.account_count = static_cast<bank::AccountId>(accounts);
  options.workload = workload.value();
  options.duration = std::chrono::milliseconds(duration_ms);
  options.requests_per_client = static_cast<std::uint64_t>(requests);
  options.timeline_path = timeline_path;
  options.timeline_interval = std::chrono::milliseconds(timeline_interval_ms);

  const auto report = bank::benchmark::RunLoad(options);
  if (!report.ok()) {
    std::fprintf(stderr, "bank-benchmark: %s\n",
                 report.error().message.c_str());
    return 1;
  }
  bank::benchmark::PrintReport(options, report.value());
  if (!json_path.empty()) {
    const bank::Status written =
        bank::benchmark::WriteJsonReport(json_path, options, report.value());
    if (!written.ok()) {
      std::fprintf(stderr, "bank-benchmark: %s\n",
                   written.error().message.c_str());
      return 1;
    }
  }
  // 讓 CI 與腳本可以直接用 exit code 判斷壓測是否通過。
  return report.value().errors == 0 && report.value().consistent() ? 0 : 1;
}
