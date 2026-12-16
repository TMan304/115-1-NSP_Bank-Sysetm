#include "ledger/storage.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

#include "ledger/snapshot.h"
#include "support/temp_directory.h"
#include "support/transactions.h"

namespace bank::ledger {
namespace {

using bank::testing::Deposit;
using bank::testing::TempDirectory;
using bank::testing::Transfer;

class StorageTest : public ::testing::Test {
 protected:
  // 模擬重新啟動：以全新的記憶體狀態執行 recovery。
  Status Recover() {
    state_ = std::make_unique<LedgerState>();
    auto storage = Storage::Open(directory_.path());
    if (!storage.ok()) return storage.error();
    return storage.value().Recover(2, 1000, state_.get());
  }

  // 直接在 WAL 寫入 record，模擬套用 shared memory 之前就中斷的 server。
  void AppendToWal(Transaction transaction, std::uint64_t txid) {
    transaction.txid = txid;
    const Bytes record = EncodeWalRecord(transaction);
    AppendRaw(record.data(), record.size());
  }
  void AppendRaw(const std::uint8_t* data, std::size_t size) {
    std::ofstream file(wal_path(), std::ios::binary | std::ios::app);
    file.write(reinterpret_cast<const char*>(data),
               static_cast<std::streamsize>(size));
  }
  void FlipByte(const std::string& path, std::streamoff offset) {
    std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
    file.seekg(offset);
    const int byte = file.get();
    file.seekp(offset);
    file.put(static_cast<char>(byte ^ 0xFF));
  }
  std::string wal_path() const { return directory_.path() + "/wal.log"; }
  std::string snapshot_path() const {
    return directory_.path() + "/snapshot.bin";
  }
  Money BalanceOf(AccountId id) const {
    return FindAccount(*state_, id)->balance;
  }

  TempDirectory directory_;
  std::unique_ptr<LedgerState> state_;
};

TEST_F(StorageTest, WalRecordRoundTrips) {
  Transaction transaction = Transfer(8, 1, 2, 300);
  transaction.txid = 7;
  transaction.timestamp_ms = 1700000000123;
  const Bytes record = EncodeWalRecord(transaction);
  ASSERT_EQ(record.size(), kWalRecordBytes);
  const auto decoded = DecodeWalRecord(record.data(), record.size());
  ASSERT_TRUE(decoded.ok());
  EXPECT_EQ(decoded.value().txid, 7U);
  EXPECT_EQ(decoded.value().timestamp_ms, 1700000000123);
  EXPECT_EQ(decoded.value().request_id, 8U);
  EXPECT_EQ(decoded.value().counterparty, 2U);
  EXPECT_EQ(decoded.value().amount, 300);
}

TEST_F(StorageTest, FirstStartCreatesAccounts) {
  ASSERT_TRUE(Recover().ok());
  EXPECT_EQ(state_->account_count, 2U);
  EXPECT_EQ(BalanceOf(2), 1000);
}

TEST_F(StorageTest, ReplaysWalAfterSnapshot) {
  ASSERT_TRUE(Recover().ok());
  AppendToWal(Deposit(1, 1, 50), 1);
  AppendToWal(Transfer(2, 1, 2, 200), 2);
  ASSERT_TRUE(Recover().ok());
  EXPECT_EQ(BalanceOf(1), 850);
  EXPECT_EQ(BalanceOf(2), 1200);
  // Idempotency 紀錄也必須一併還原，重送才不會重複扣款。
  EXPECT_EQ(LookupRequest(*state_, Transfer(2, 1, 2, 200)).kind,
            RequestKind::kDuplicate);
  EXPECT_EQ(std::filesystem::file_size(wal_path()), 0U);

  ASSERT_TRUE(Recover().ok());  // 再次啟動時只靠 snapshot
  EXPECT_EQ(BalanceOf(1), 850);
  EXPECT_EQ(RecentHistory(*FindAccount(*state_, 1), 10).size(), 2U);
  EXPECT_EQ(LookupRequest(*state_, Transfer(2, 1, 2, 200)).kind,
            RequestKind::kDuplicate);
}

// 在任何位置中斷的最後一筆 record 都應被忽略，且不影響前面的交易。
TEST_F(StorageTest, IgnoresTornTail) {
  ASSERT_TRUE(Recover().ok());
  Transaction torn = Deposit(2, 1, 999);
  std::uint64_t txid = 0;
  for (std::size_t length = 1; length < kWalRecordBytes; length += 7) {
    AppendToWal(Deposit(txid + 1, 1, 1), txid + 1);
    torn.txid = txid + 2;
    const Bytes record = EncodeWalRecord(torn);
    AppendRaw(record.data(), length);
    ASSERT_TRUE(Recover().ok()) << length;
    ++txid;
    EXPECT_EQ(state_->last_txid, txid);
    EXPECT_EQ(BalanceOf(1), 1000 + static_cast<Money>(txid));
  }
}

TEST_F(StorageTest, RefusesCorruptionBeforeLastRecord) {
  ASSERT_TRUE(Recover().ok());
  AppendToWal(Deposit(1, 1, 1), 1);
  AppendToWal(Deposit(2, 1, 1), 2);
  FlipByte(wal_path(), 20);
  const Status status = Recover();
  ASSERT_FALSE(status.ok());
  EXPECT_EQ(status.error().code, ErrorCode::kCorruptData);
}

// 寫完 snapshot、清空 WAL 之前中斷：WAL 內的交易不可以重複套用。
TEST_F(StorageTest, SkipsTransactionsAlreadyInSnapshot) {
  ASSERT_TRUE(Recover().ok());
  Transaction deposit = Deposit(1, 1, 50);
  deposit.txid = 1;
  ApplyTransaction(deposit, state_.get());
  ASSERT_TRUE(SaveSnapshot(directory_.path(), *state_).ok());
  AppendToWal(deposit, 1);
  AppendToWal(Deposit(2, 1, 5), 2);
  ASSERT_TRUE(Recover().ok());
  EXPECT_EQ(BalanceOf(1), 1055);
}

TEST_F(StorageTest, RefusesMissingTransactions) {
  ASSERT_TRUE(Recover().ok());
  AppendToWal(Deposit(1, 1, 50), 2);
  EXPECT_FALSE(Recover().ok());
}

TEST_F(StorageTest, RefusesCorruptSnapshot) {
  ASSERT_TRUE(Recover().ok());
  FlipByte(snapshot_path(), 30);
  EXPECT_FALSE(Recover().ok());
}

TEST_F(StorageTest, RefusesWalWithoutSnapshot) {
  ASSERT_TRUE(Recover().ok());
  AppendToWal(Deposit(1, 1, 50), 1);
  std::filesystem::remove(snapshot_path());
  EXPECT_FALSE(Recover().ok());
}

TEST_F(StorageTest, DirectoryCannotBeOpenedTwice) {
  const auto first = Storage::Open(directory_.path());
  ASSERT_TRUE(first.ok());
  EXPECT_FALSE(Storage::Open(directory_.path()).ok());
}

}  // namespace
}  // namespace bank::ledger
