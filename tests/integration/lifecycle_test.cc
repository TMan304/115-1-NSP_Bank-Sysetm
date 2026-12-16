// 啟動、關閉、逾時與心跳。
#include <gtest/gtest.h>
#include <signal.h>
#include <sys/wait.h>

#include <atomic>
#include <chrono>
#include <thread>

#include "client/bank_client.h"
#include "support/server_process.h"
#include "support/temp_directory.h"

namespace bank::testing {
namespace {

using client::BankClient;
using std::chrono::milliseconds;

bool ProcessExists(pid_t pid) { return ::kill(pid, 0) == 0; }

class ShutdownTest : public ::testing::TestWithParam<int> {};

TEST_P(ShutdownTest, StopsCleanlyUnderLoad) {
  const TempDirectory directory;
  ServerProcess server(directory.path());
  const auto workers = server.WaitForWorkers(4);
  ASSERT_EQ(workers.size(), 4U);

  // 關閉期間持續有交易，記錄收到 ACK 的筆數。
  std::atomic<Money> acknowledged{0};
  std::atomic<bool> last_unknown{false};
  std::thread traffic([&] {
    client::ClientOptions options = server.OptionsFor(1);
    options.max_attempts = 1;
    BankClient client(options);
    while (client.Deposit(1, FundSource::kCash).ok()) ++acknowledged;
    last_unknown = true;
  });
  std::this_thread::sleep_for(milliseconds(200));
  server.Signal(GetParam());
  EXPECT_EQ(server.Wait(), 0);
  traffic.join();

  EXPECT_GT(acknowledged.load(), 0);
  for (const pid_t worker : workers) EXPECT_FALSE(ProcessExists(worker));

  server.Start();
  const Money balance = BankClient(server.OptionsFor(1)).Balance().value();
  // 每筆收到 ACK 的交易都必須存在；最後一筆失敗的請求可能已經生效。
  EXPECT_GE(balance, 100000 + acknowledged.load());
  EXPECT_LE(balance, 100000 + acknowledged.load() + 1);
}

INSTANTIATE_TEST_SUITE_P(Signals, ShutdownTest,
                         ::testing::Values(SIGTERM, SIGINT),
                         [](const auto& test) {
                           return test.param == SIGTERM ? "SIGTERM" : "SIGINT";
                         });

TEST(LifecycleTest, WorkersDieWithMaster) {
  const TempDirectory directory;
  ServerProcess server(directory.path());
  const auto workers = server.WaitForWorkers(4);
  ASSERT_EQ(workers.size(), 4U);
  server.Signal(SIGKILL);
  server.Wait();
  for (const pid_t worker : workers) {
    EXPECT_TRUE(WaitUntil([worker] { return !ProcessExists(worker); },
                          milliseconds(3000)));
  }
}

TEST(LifecycleTest, HeartbeatKeepsIdleConnectionOpen) {
  const TempDirectory directory;
  ServerProcess server(directory.path(), {"--idle-timeout-ms", "400"});
  BankClient active(server.OptionsFor(1));
  BankClient silent(server.OptionsFor(2));
  ASSERT_TRUE(active.Connect().ok());
  ASSERT_TRUE(silent.Connect().ok());
  EXPECT_EQ(active.heartbeat_interval(), milliseconds(133));

  for (int i = 0; i < 8; ++i) {
    std::this_thread::sleep_for(active.heartbeat_interval());
    ASSERT_TRUE(active.Heartbeat().ok());
  }
  EXPECT_EQ(active.retry_count(), 0U);  // 連線從未中斷

  // 沒有心跳的連線已被關閉，但 client 會自動重連，使用者不會察覺。
  EXPECT_TRUE(silent.Balance().ok());
  EXPECT_EQ(silent.retry_count(), 1U);
}

TEST(LifecycleTest, ListensOnIpv6) {
  const TempDirectory directory;
  const auto probe = net::Listen("::1", 0, 1);
  if (!probe.ok()) GTEST_SKIP() << "IPv6 loopback is not available";
  ServerProcess server(directory.path(), {}, "::1");
  EXPECT_TRUE(BankClient(server.OptionsFor(1)).Balance().ok());
}

}  // namespace
}  // namespace bank::testing
