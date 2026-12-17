#include "ledger/storage.h"

#include <fcntl.h>
#include <sys/file.h>

#include <chrono>
#include <filesystem>
#include <system_error>
#include <thread>
#include <vector>

#include "common/log.h"
#include "ledger/snapshot.h"

namespace bank::ledger {
namespace {

// Master process 被 kill -9 後，worker process 還需要一點時間才會全部結束並
// 釋放 lock。等待一小段時間，讓立即重新啟動的 server 不會失敗。
constexpr int kLockAttempts = 60;
constexpr std::chrono::milliseconds kLockRetryInterval{50};

Result<UniqueFd> LockDirectory(const std::string& directory) {
  const std::string path = directory + "/lock";
  UniqueFd fd(::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600));
  if (!fd.valid()) return ErrnoError("open " + path);
  for (int attempt = 0; attempt < kLockAttempts; ++attempt) {
    if (::flock(fd.get(), LOCK_EX | LOCK_NB) == 0) return fd;
    std::this_thread::sleep_for(kLockRetryInterval);
  }
  return Error{ErrorCode::kIo,
               "data directory " + directory + " is used by another server"};
}

// 依序重放 snapshot 之後的交易。
Status Replay(const std::vector<Transaction>& transactions,
              LedgerState* state) {
  std::size_t applied = 0;
  for (const Transaction& transaction : transactions) {
    // 寫完 snapshot、清空 WAL 之前中斷時，WAL 會留有 snapshot 已包含的交易。
    if (transaction.txid <= state->last_txid) continue;
    if (transaction.txid != state->last_txid + 1) {
      return Error{
          ErrorCode::kCorruptData,
          "WAL is missing transaction " + std::to_string(state->last_txid + 1)};
    }
    const ErrorCode code = ValidateTransaction(*state, transaction);
    if (code != ErrorCode::kOk) {
      return Error{ErrorCode::kCorruptData,
                   "WAL transaction " + std::to_string(transaction.txid) +
                       " cannot be replayed: " + ErrorCodeName(code)};
    }
    ApplyTransaction(transaction, state);
    ++applied;
  }
  BANK_LOG_INFO("replayed %zu transactions from WAL, last txid %llu", applied,
                static_cast<unsigned long long>(state->last_txid));
  return OkStatus();
}

}  // namespace

Result<Storage> Storage::Open(const std::string& directory) {
  std::error_code error;
  std::filesystem::create_directories(directory, error);
  if (error) {
    return Error{ErrorCode::kIo,
                 "create " + directory + ": " + error.message()};
  }
  Result<UniqueFd> lock = LockDirectory(directory);
  if (!lock.ok()) return lock.error();
  Result<Wal> wal = Wal::Open(directory);
  if (!wal.ok()) return wal.error();
  return Storage(directory, std::move(lock).value(), std::move(wal).value());
}

Status Storage::Recover(std::uint32_t account_count, Money initial_balance,
                        LedgerState* state) const {
  Result<bool> loaded = LoadSnapshot(directory_, state);
  if (!loaded.ok()) return loaded.error();
  Result<std::vector<Transaction>> transactions = wal_.ReadAll();
  if (!transactions.ok()) return transactions.error();

  if (!loaded.value()) {
    // 正常流程一定先有 snapshot 才會有 WAL；只剩 WAL 代表資料遺失，
    // 此時建立新帳本會掩蓋問題，因此拒絕啟動。
    if (!transactions.value().empty()) {
      return Error{ErrorCode::kCorruptData,
                   "WAL has transactions but snapshot.bin is missing"};
    }
    InitializeLedger(account_count, initial_balance, state);
    BANK_LOG_INFO("created new ledger with %u accounts", account_count);
  } else if (state->account_count != account_count) {
    BANK_LOG_WARN("existing ledger has %u accounts; --accounts %u is ignored",
                  state->account_count, account_count);
  }

  if (Status replayed = Replay(transactions.value(), state); !replayed.ok()) {
    return replayed;
  }
  if (Status valid = CheckInvariants(*state); !valid.ok()) return valid;
  return Checkpoint(*state);
}

Status Storage::SaveState(const LedgerState& state) const {
  return SaveSnapshot(directory_, state);
}

Status Storage::Checkpoint(const LedgerState& state) const {
  if (Status saved = SaveState(state); !saved.ok()) return saved;
  return wal_.Truncate();
}

}  // namespace bank::ledger
