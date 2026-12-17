#include "ledger/ledger.h"

#include <algorithm>
#include <string>

#include "ledger/failpoint.h"

namespace bank::ledger {
namespace {

// client_id 可能是連續的數字，先打散再取 set（splitmix64 的 finalizer）。
std::size_t ClientSetIndex(std::uint64_t client_id) {
  std::uint64_t hash = client_id;
  hash = (hash ^ (hash >> 30)) * 0xBF58476D1CE4E5B9ULL;
  hash = (hash ^ (hash >> 27)) * 0x94D049BB133111EBULL;
  hash ^= hash >> 31;
  return static_cast<std::size_t>(hash % kClientSets);
}

// 比較 client 能決定的欄位；txid 與時間由 server 產生，不列入比較。
bool SameRequest(const Transaction& a, const Transaction& b) {
  return a.type == b.type && a.account == b.account &&
         a.counterparty == b.counterparty && a.amount == b.amount &&
         a.source == b.source;
}

// 變更餘額，並留下對應的異動紀錄。
void PostEntry(const Transaction& transaction, Money delta,
               AccountId counterparty, FundSource source, Account* account) {
  account->balance += delta;

  HistoryEntry& entry =
      account->history[account->history_count % kHistoryPerAccount];
  entry.txid = transaction.txid;
  entry.timestamp_ms = transaction.timestamp_ms;
  entry.delta = delta;
  entry.balance_after = account->balance;
  entry.counterparty = counterparty;
  entry.type = transaction.type;
  entry.source = source;
  ++account->history_count;
}

}  // namespace

void InitializeLedger(std::uint32_t account_count, Money initial_balance,
                      LedgerState* state) {
  state->account_count = account_count;
  state->expected_total = initial_balance * static_cast<Money>(account_count);
  for (std::uint32_t i = 0; i < account_count; ++i) {
    state->accounts[i].balance = initial_balance;
  }
}

const Account* FindAccount(const LedgerState& state, AccountId id) {
  if (id == kNoAccount || id > state.account_count) return nullptr;
  return &state.accounts[id - 1];
}

ErrorCode ValidateTransaction(const LedgerState& state,
                              const Transaction& transaction) {
  const Account* account = FindAccount(state, transaction.account);
  if (account == nullptr) return ErrorCode::kAccountNotFound;
  if (transaction.amount <= 0 || transaction.amount > kMaxBalance) {
    return ErrorCode::kInvalidAmount;
  }

  switch (transaction.type) {
    case TransactionType::kDeposit:
      if (!IsDepositSource(transaction.source)) {
        return ErrorCode::kInvalidFundSource;
      }
      if (account->balance > kMaxBalance - transaction.amount) {
        return ErrorCode::kBalanceLimitExceeded;
      }
      return ErrorCode::kOk;

    case TransactionType::kWithdraw:
      return account->balance < transaction.amount
                 ? ErrorCode::kInsufficientFunds
                 : ErrorCode::kOk;

    case TransactionType::kTransfer: {
      if (transaction.counterparty == transaction.account) {
        return ErrorCode::kSameAccount;
      }
      const Account* receiver = FindAccount(state, transaction.counterparty);
      if (receiver == nullptr) return ErrorCode::kAccountNotFound;
      if (account->balance < transaction.amount) {
        return ErrorCode::kInsufficientFunds;
      }
      if (receiver->balance > kMaxBalance - transaction.amount) {
        return ErrorCode::kBalanceLimitExceeded;
      }
      return ErrorCode::kOk;
    }
  }
  return ErrorCode::kUnknownOpcode;
}

Money ApplyTransaction(const Transaction& transaction, LedgerState* state) {
  Account* account = &state->accounts[transaction.account - 1];
  const Money amount = transaction.amount;

  switch (transaction.type) {
    case TransactionType::kDeposit:
      PostEntry(transaction, amount, kNoAccount, transaction.source, account);
      state->expected_total += amount;
      break;

    case TransactionType::kWithdraw:
      PostEntry(transaction, -amount, kNoAccount, FundSource::kNone, account);
      state->expected_total -= amount;
      break;

    case TransactionType::kTransfer: {
      Account* receiver = &state->accounts[transaction.counterparty - 1];
      PostEntry(transaction, -amount, transaction.counterparty,
                FundSource::kNone, account);
      HitFailpoint(Failpoint::kMidApply);
      PostEntry(transaction, amount, transaction.account,
                FundSource::kInternalTransfer, receiver);
      break;
    }
  }

  state->last_txid = transaction.txid;
  StoreClientSlot(ClientSlot{transaction, account->balance}, state);
  return account->balance;
}

RequestLookup LookupRequest(const LedgerState& state,
                            const Transaction& transaction) {
  for (const ClientSlot& slot :
       state.clients[ClientSetIndex(transaction.client_id)]) {
    const Transaction& previous = slot.transaction;
    if (previous.txid == 0 || previous.client_id != transaction.client_id) {
      continue;
    }
    if (transaction.request_id > previous.request_id) break;
    if (transaction.request_id < previous.request_id) {
      return {RequestKind::kStale, nullptr};
    }
    if (!SameRequest(transaction, previous)) {
      return {RequestKind::kConflict, nullptr};
    }
    return {RequestKind::kDuplicate, &slot};
  }
  return {RequestKind::kNew, nullptr};
}

std::vector<HistoryEntry> RecentHistory(const Account& account,
                                        std::size_t limit) {
  const std::uint64_t available =
      std::min<std::uint64_t>(account.history_count, kHistoryPerAccount);
  const std::uint64_t count = std::min<std::uint64_t>(limit, available);

  std::vector<HistoryEntry> entries;
  entries.reserve(count);
  for (std::uint64_t i = 1; i <= count; ++i) {
    entries.push_back(
        account.history[(account.history_count - i) % kHistoryPerAccount]);
  }
  return entries;
}

Status CheckInvariants(const LedgerState& state) {
  Money total = 0;
  for (std::uint32_t i = 0; i < state.account_count; ++i) {
    const Money balance = state.accounts[i].balance;
    if (balance < 0 || balance > kMaxBalance) {
      return Error{ErrorCode::kCorruptData, "account " + std::to_string(i + 1) +
                                                " has invalid balance " +
                                                std::to_string(balance)};
    }
    total += balance;
  }
  if (total != state.expected_total) {
    return Error{ErrorCode::kCorruptData,
                 "total balance is " + std::to_string(total) + ", expected " +
                     std::to_string(state.expected_total)};
  }
  return OkStatus();
}

void StoreClientSlot(const ClientSlot& slot, LedgerState* state) {
  const std::uint64_t client_id = slot.transaction.client_id;
  ClientSlot(&set)[kClientWays] = state->clients[ClientSetIndex(client_id)];

  // 優先使用該 client 原有的 slot，否則取 txid 最小者：
  // 未使用的 slot 其 txid 為 0，自然會先被選中。
  ClientSlot* target = &set[0];
  for (ClientSlot& candidate : set) {
    const Transaction& existing = candidate.transaction;
    if (existing.txid != 0 && existing.client_id == client_id) {
      target = &candidate;
      break;
    }
    if (existing.txid < target->transaction.txid) target = &candidate;
  }
  *target = slot;
}

}  // namespace bank::ledger
