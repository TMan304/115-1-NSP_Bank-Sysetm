// 以真正的 bank-benchmark 執行 100 條並行連線。bank-benchmark 會在有錯誤，
// 或所有帳戶餘額總和不符時回傳非 0。
#include <gtest/gtest.h>
#include <signal.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <string>
#include <thread>

#include "support/server_process.h"
#include "support/temp_directory.h"

namespace bank::testing {
namespace {

int RunBenchmark(const ServerProcess& server, const std::string& workload) {
  return RunProgram({BANK_BENCHMARK_PATH, "--port",
                     std::to_string(server.port()), "--clients", "100",
                     "--workload", workload, "--duration-ms", "2000",
                     "--request-timeout-ms", "20000", "--max-attempts", "30"});
}

TEST(StressTest, HundredConcurrentClients) {
  const TempDirectory directory;
  ServerProcess server(directory.path(), {"--snapshot-interval", "500"});
  EXPECT_EQ(RunBenchmark(server, "mixed"), 0);
  EXPECT_EQ(RunBenchmark(server, "write"), 0);
}

// 圖表的數據來自 timeline，因此各段加總必須等於實際完成的請求數。
TEST(StressTest, TimelineAddsUpToCompletedRequests) {
  const TempDirectory directory;
  ServerProcess server(directory.path() + "/data");
  const std::string path = directory.path() + "/timeline.csv";
  ASSERT_EQ(
      RunProgram({BANK_BENCHMARK_PATH, "--port", std::to_string(server.port()),
                  "--clients", "20", "--requests", "500", "--timeline", path,
                  "--timeline-interval-ms", "10"}),
      0);

  std::ifstream file(path);
  std::string line;
  ASSERT_TRUE(std::getline(file, line));
  EXPECT_EQ(line, "elapsed_ms,completed,errors,retries,mean_ms,max_ms");
  std::uint64_t completed = 0;
  int rows = 0;
  while (std::getline(file, line)) {
    completed += std::stoull(line.substr(line.find(',') + 1));
    ++rows;
  }
  EXPECT_EQ(completed, 20U * 500U);
  EXPECT_GT(rows, 1);
}

// 壓測途中多次 kill -9 worker process，所有請求仍須成功且總額不變。
TEST(StressTest, HundredClientsSurviveWorkerCrashes) {
  const TempDirectory directory;
  ServerProcess server(directory.path());
  std::atomic<int> result{-1};
  std::thread benchmark([&] { result = RunBenchmark(server, "mixed"); });
  for (int i = 0; i < 3; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    const auto workers = server.WaitForWorkers(4);
    ASSERT_FALSE(workers.empty());
    ::kill(workers.front(), SIGKILL);
  }
  benchmark.join();
  EXPECT_EQ(result.load(), 0);
  server.Signal(SIGTERM);
  EXPECT_EQ(server.Wait(), 0);
}

}  // namespace
}  // namespace bank::testing
