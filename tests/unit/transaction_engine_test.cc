#include "ledger/transaction_engine.h"

#include <gtest/gtest.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <filesystem>
#include <vector>

#include "support/engine_fixture.h"
#include "support/transactions.h"

namespace bank::ledger {
namespace {

using bank::testing::Deposit;
using bank::testing::Transfer;
using bank::testing::Withdraw;

class TransactionEngineTest : public bank::testing::EngineFixture {
 protected:
  std::uintmax_t WalSize() const {
    return std::filesystem::file_size(directory_.path() + "/wal.log");
  }
};

TEST_F(TransactionEngineTest, CommittedTransactionIsInWal) {
  auto result = MakeEngine().Execute(Deposit(1, 1, 100));
  ASSERT_TRUE(result.ok());
  EXPECT_EQ(result.value().txid, 1U);
  EXPECT_EQ(result.value().balance, 1100);
  const auto records = storage_->wal().ReadAll();
  ASSERT_TRUE(records.ok());
  ASSERT_EQ(records.value().size(), 1U);
  EXPECT_EQ(records.value()[0].amount, 100);
}

TEST_F(TransactionEngineTest, RetryReturnsOriginalResult) {
  TransactionEngine engine = MakeEngine();
  const auto first = engine.Execute(Withdraw(1, 1, 400));
  const auto retry = engine.Execute(Withdraw(1, 1, 400));
  ASSERT_TRUE(first.ok());
  ASSERT_TRUE(retry.ok());
  EXPECT_EQ(retry.value().txid, first.value().txid);
  EXPECT_EQ(retry.value().balance, 600);
  EXPECT_EQ(engine.Balance(1).value(), 600);
  EXPECT_EQ(WalSize(), kWalRecordBytes);
}

TEST_F(TransactionEngineTest, RejectedTransactionLeavesNoTrace) {
  const auto result = MakeEngine().Execute(Withdraw(1, 1, 5000));
  ASSERT_FALSE(result.ok());
  EXPECT_EQ(result.error().code, ErrorCode::kInsufficientFunds);
  EXPECT_EQ(WalSize(), 0U);
  EXPECT_EQ(region_->get()->ledger.last_txid, 0U);
}

TEST_F(TransactionEngineTest, SnapshotTruncatesWal) {
  TransactionEngine engine = MakeEngine(3);
  for (std::uint64_t i = 1; i <= 4; ++i) {
    ASSERT_TRUE(engine.Execute(Deposit(i, 1, 10)).ok());
  }
  // 第 3 筆之後清空，因此只剩第 4 筆。
  EXPECT_EQ(WalSize(), kWalRecordBytes);
  EXPECT_EQ(storage_->wal().ReadAll().value()[0].txid, 4U);
}

// 多個 process 同時轉帳，驗證 process-shared mutex 確實讓交易依序執行。
TEST_F(TransactionEngineTest, ConcurrentProcessesPreserveTotal) {
  constexpr int kProcesses = 6;
  constexpr std::uint64_t kTransactions = 300;
  std::vector<pid_t> children;
  for (int p = 0; p < kProcesses; ++p) {
    const pid_t pid = ::fork();
    ASSERT_GE(pid, 0);
    if (pid == 0) {
      TransactionEngine engine = MakeEngine(250);  // 過程中也會觸發 snapshot
      for (std::uint64_t i = 1; i <= kTransactions; ++i) {
        const auto from = static_cast<AccountId>(i % 4 + 1);
        Transaction transaction = Transfer(i, from, from % 4 + 1, 1);
        transaction.client_id = static_cast<std::uint64_t>(p) + 1;
        if (!engine.Execute(transaction).ok()) ::_exit(1);
      }
      ::_exit(0);
    }
    children.push_back(pid);
  }
  for (const pid_t pid : children) {
    int status = 0;
    ASSERT_EQ(::waitpid(pid, &status, 0), pid);
    EXPECT_TRUE(WIFEXITED(status) && WEXITSTATUS(status) == 0);
  }
  EXPECT_EQ(region_->get()->ledger.last_txid, kProcesses * kTransactions);
  EXPECT_TRUE(CheckInvariants(region_->get()->ledger).ok());
}

// 持有 lock 的 process 死亡後，其他 process 必須 fail-stop，不可繼續交易。
TEST_F(TransactionEngineTest, FailsStopWhenLockOwnerDied) {
  const pid_t owner = ::fork();
  ASSERT_GE(owner, 0);
  if (owner == 0) {
    pthread_mutex_lock(&region_->get()->mutex);
    ::kill(::getpid(), SIGKILL);
  }
  ASSERT_EQ(::waitpid(owner, nullptr, 0), owner);

  // 第一個收到 EOWNERDEAD，第二個收到 ENOTRECOVERABLE。
  for (int attempt = 0; attempt < 2; ++attempt) {
    const pid_t next = ::fork();
    ASSERT_GE(next, 0);
    if (next == 0) {
      // 正確的行為是在 Execute 內結束 process，不會回到這裡。
      [[maybe_unused]] const auto result =
          MakeEngine().Execute(Deposit(1, 1, 1));
      ::_exit(0);
    }
    int status = 0;
    ASSERT_EQ(::waitpid(next, &status, 0), next);
    EXPECT_TRUE(WIFEXITED(status));
    EXPECT_NE(WEXITSTATUS(status), 0);
  }
}

}  // namespace
}  // namespace bank::ledger
