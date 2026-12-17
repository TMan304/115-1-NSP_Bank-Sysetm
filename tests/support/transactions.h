// 建立測試用交易的 helper。
#ifndef BANK_TESTS_SUPPORT_TRANSACTIONS_H_
#define BANK_TESTS_SUPPORT_TRANSACTIONS_H_

#include <cstdint>

#include "common/types.h"
#include "ledger/ledger.h"

namespace bank::testing {

constexpr std::uint64_t kTestClient = 77;

inline ledger::Transaction MakeTransaction(TransactionType type,
                                           std::uint64_t request_id,
                                           AccountId account, Money amount) {
  ledger::Transaction transaction{};
  transaction.type = type;
  transaction.client_id = kTestClient;
  transaction.request_id = request_id;
  transaction.account = account;
  transaction.amount = amount;
  return transaction;
}

inline ledger::Transaction Deposit(std::uint64_t request_id, AccountId account,
                                   Money amount) {
  auto transaction =
      MakeTransaction(TransactionType::kDeposit, request_id, account, amount);
  transaction.source = FundSource::kCash;
  return transaction;
}

inline ledger::Transaction Withdraw(std::uint64_t request_id, AccountId account,
                                    Money amount) {
  return MakeTransaction(TransactionType::kWithdraw, request_id, account,
                         amount);
}

inline ledger::Transaction Transfer(std::uint64_t request_id, AccountId from,
                                    AccountId to, Money amount) {
  auto transaction =
      MakeTransaction(TransactionType::kTransfer, request_id, from, amount);
  transaction.counterparty = to;
  return transaction;
}

}  // namespace bank::testing

#endif  // BANK_TESTS_SUPPORT_TRANSACTIONS_H_
