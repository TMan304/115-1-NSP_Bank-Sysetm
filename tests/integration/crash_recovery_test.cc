// 驗證 ADR-0001：在交易的每個階段 kill -9，資料都必須正確且不重複扣款。
#include <gtest/gtest.h>
#include <signal.h>
#include <sys/wait.h>

#include <string>

#include "client/bank_client.h"
#include "support/server_process.h"
#include "support/temp_directory.h"

namespace bank::testing {
namespace {

using client::BankClient;

constexpr Money kInitialBalance = 100000;

class FailpointTest : public ::testing::TestWithParam<std::string> {};

TEST_P(FailpointTest, TransferHappensExactlyOnce) {
  const TempDirectory directory;
  {
    ServerProcess server(directory.path(), {"--failpoint", GetParam()});
    BankClient sender(server.OptionsFor(1));
    // Worker process 會在處理這筆轉帳時死亡；client 應自動重連並重送。
    const auto transfer = sender.Transfer(2, 700);
    ASSERT_TRUE(transfer.ok()) << transfer.error().message;
    EXPECT_GE(sender.retry_count(), 1U) << "failpoint was not reached";
    EXPECT_EQ(transfer.value().txid, 1U);
    EXPECT_EQ(transfer.value().balance, kInitialBalance - 700);

    BankClient receiver(server.OptionsFor(2));
    EXPECT_EQ(receiver.Balance().value(), kInitialBalance + 700);
    EXPECT_EQ(receiver.Audit(32).value().size(), 1U);

    // 連 master process 也直接死亡，不給任何清理的機會。
    server.Signal(SIGKILL);
    EXPECT_EQ(server.Wait(), -SIGKILL);
  }
  ServerProcess restarted(directory.path());
  EXPECT_EQ(BankClient(restarted.OptionsFor(1)).Balance().value(),
            kInitialBalance - 700);
  EXPECT_EQ(BankClient(restarted.OptionsFor(2)).Balance().value(),
            kInitialBalance + 700);
}

INSTANTIATE_TEST_SUITE_P(EveryStage, FailpointTest,
                         ::testing::Values("before_wal", "after_fsync",
                                           "mid_apply", "before_ack"),
                         [](const auto& test) { return test.param; });

TEST(CrashRecoveryTest, AcknowledgedTransactionsSurviveMasterCrash) {
  const TempDirectory directory;
  ServerProcess server(directory.path());
  BankClient client(server.OptionsFor(1));
  for (int i = 0; i < 50; ++i) {
    ASSERT_TRUE(client.Deposit(1, FundSource::kCash).ok());
  }
  server.Signal(SIGKILL);
  server.Wait();
  server.Start();
  // 同一個 client 物件必須能自動重連到新的 server。
  EXPECT_EQ(client.Balance().value(), kInitialBalance + 50);
}

TEST(CrashRecoveryTest, RepeatedCrashesStopTheServer) {
  const TempDirectory directory;
  ServerProcess server(directory.path(), {"--workers", "1"});
  // 持續殺死 worker process，master process 最後應放棄並以錯誤碼結束。
  const bool stopped = WaitUntil(
      [&server] {
        for (const pid_t worker : server.WorkerPids()) ::kill(worker, SIGKILL);
        siginfo_t exited{};
        ::waitid(P_PID, static_cast<id_t>(server.pid()), &exited,
                 WEXITED | WNOHANG | WNOWAIT);
        return exited.si_pid != 0;
      },
      std::chrono::seconds(10));
  ASSERT_TRUE(stopped);
  EXPECT_EQ(server.Wait(), 1);
}

}  // namespace
}  // namespace bank::testing
