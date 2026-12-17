#include "ledger/ledger.h"

#include <gtest/gtest.h>

#include <memory>

#include "support/transactions.h"

namespace bank::ledger {
namespace {

using bank::testing::Deposit;
using bank::testing::Transfer;
using bank::testing::Withdraw;

class LedgerTest : public ::testing::Test {
 protected:
  LedgerTest() { InitializeLedger(3, 1000, state_.get()); }

  Money Apply(Transaction transaction) {
    transaction.txid = state_->last_txid + 1;
    EXPECT_EQ(ValidateTransaction(*state_, transaction), ErrorCode::kOk);
    return ApplyTransaction(transaction, state_.get());
  }
  ErrorCode Validate(const Transaction& transaction) const {
    return ValidateTransaction(*state_, transaction);
  }
  Money BalanceOf(AccountId id) const {
    return FindAccount(*state_, id)->balance;
  }

  std::unique_ptr<LedgerState> state_ = std::make_unique<LedgerState>();
};

TEST_F(LedgerTest, AppliesEveryTransactionType) {
  EXPECT_EQ(Apply(Deposit(1, 1, 500)), 1500);
  EXPECT_EQ(Apply(Withdraw(2, 1, 200)), 1300);
  EXPECT_EQ(Apply(Transfer(3, 1, 2, 300)), 1000);
  EXPECT_EQ(BalanceOf(2), 1300);
  EXPECT_EQ(BalanceOf(3), 1000);
  EXPECT_TRUE(CheckInvariants(*state_).ok());
}

TEST_F(LedgerTest, RejectsInvalidTransactions) {
  EXPECT_EQ(Validate(Deposit(1, 1, 0)), ErrorCode::kInvalidAmount);
  EXPECT_EQ(Validate(Withdraw(1, 1, -5)), ErrorCode::kInvalidAmount);
  EXPECT_EQ(Validate(Deposit(1, 1, kMaxBalance)),
            ErrorCode::kBalanceLimitExceeded);
  EXPECT_EQ(Validate(Withdraw(1, 1, 1001)), ErrorCode::kInsufficientFunds);
  EXPECT_EQ(Validate(Transfer(1, 1, 2, 1001)), ErrorCode::kInsufficientFunds);
  EXPECT_EQ(Validate(Transfer(1, 1, 1, 1)), ErrorCode::kSameAccount);
  EXPECT_EQ(Validate(Transfer(1, 1, 4, 1)), ErrorCode::kAccountNotFound);
  EXPECT_EQ(Validate(Deposit(1, 0, 1)), ErrorCode::kAccountNotFound);

  Transaction forged = Deposit(1, 1, 1);
  forged.source = FundSource::kInternalTransfer;  // client 不可偽造行內轉帳
  EXPECT_EQ(Validate(forged), ErrorCode::kInvalidFundSource);
}

TEST_F(LedgerTest, WithdrawingEntireBalanceIsAllowed) {
  EXPECT_EQ(Apply(Withdraw(1, 1, 1000)), 0);
}

TEST_F(LedgerTest, HistoryRecordsFundSource) {
  Apply(Deposit(1, 2, 10));
  Apply(Transfer(2, 1, 2, 30));
  const auto entries = RecentHistory(*FindAccount(*state_, 2), 10);
  ASSERT_EQ(entries.size(), 2U);
  EXPECT_EQ(entries[0].delta, 30);  // 最新的在前面
  EXPECT_EQ(entries[0].source, FundSource::kInternalTransfer);
  EXPECT_EQ(entries[0].counterparty, 1U);
  EXPECT_EQ(entries[1].source, FundSource::kCash);
  EXPECT_EQ(entries[1].balance_after, 1010);
}

TEST_F(LedgerTest, HistoryKeepsOnlyNewestEntries) {
  for (std::uint64_t i = 1; i <= kHistoryPerAccount + 5; ++i) {
    Apply(Deposit(i, 1, static_cast<Money>(i)));
  }
  const auto entries = RecentHistory(*FindAccount(*state_, 1), 1000);
  ASSERT_EQ(entries.size(), kHistoryPerAccount);
  EXPECT_EQ(entries.front().txid, kHistoryPerAccount + 5);
  EXPECT_EQ(entries.back().txid, 6U);
}

TEST_F(LedgerTest, ClassifiesRepeatedRequests) {
  const Transaction original = Deposit(5, 1, 100);
  EXPECT_EQ(LookupRequest(*state_, original).kind, RequestKind::kNew);
  Apply(original);

  const RequestLookup repeated = LookupRequest(*state_, original);
  ASSERT_EQ(repeated.kind, RequestKind::kDuplicate);
  EXPECT_EQ(repeated.previous->balance_after, 1100);

  EXPECT_EQ(LookupRequest(*state_, Deposit(5, 1, 101)).kind,
            RequestKind::kConflict);
  EXPECT_EQ(LookupRequest(*state_, Deposit(4, 1, 100)).kind,
            RequestKind::kStale);
  EXPECT_EQ(LookupRequest(*state_, Deposit(6, 1, 100)).kind, RequestKind::kNew);

  Transaction other_client = original;
  other_client.client_id = 12345;
  EXPECT_EQ(LookupRequest(*state_, other_client).kind, RequestKind::kNew);
}

// 大量 client 出現過之後，最近的 client 仍必須被記得。
TEST_F(LedgerTest, EvictsOldestClientsFirst) {
  constexpr std::uint64_t kTotal = kClientSets * kClientWays * 2;
  Transaction last{};
  for (std::uint64_t client = 1; client <= kTotal; ++client) {
    last = Deposit(1, 1, 1);
    last.client_id = client;
    Apply(last);
    ASSERT_EQ(LookupRequest(*state_, last).kind, RequestKind::kDuplicate);
  }
}

TEST_F(LedgerTest, InvariantCheckDetectsCorruption) {
  state_->accounts[0].balance += 1;
  EXPECT_FALSE(CheckInvariants(*state_).ok());
  state_->accounts[0].balance = -1;
  EXPECT_FALSE(CheckInvariants(*state_).ok());
}

}  // namespace
}  // namespace bank::ledger
