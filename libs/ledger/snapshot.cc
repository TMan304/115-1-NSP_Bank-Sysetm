#include "ledger/snapshot.h"

#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>

#include "common/crc32.h"
#include "common/unique_fd.h"
#include "ledger/file_util.h"

namespace bank::ledger {
namespace {

constexpr std::uint32_t kSnapshotMagic = 0x534E4150U;  // ASCII "SNAP"
constexpr std::uint32_t kSnapshotVersion = 1;
constexpr std::size_t kCrcBytes = 4;

Error Corrupt(const char* reason) {
  return Error{ErrorCode::kCorruptData, std::string("snapshot: ") + reason};
}

void WriteTransaction(const Transaction& transaction, ByteWriter* writer) {
  writer->U64(transaction.txid);
  writer->I64(transaction.timestamp_ms);
  writer->U64(transaction.client_id);
  writer->U64(transaction.request_id);
  writer->I64(transaction.amount);
  writer->U32(transaction.account);
  writer->U32(transaction.counterparty);
  writer->U8(static_cast<std::uint8_t>(transaction.type));
  writer->U8(static_cast<std::uint8_t>(transaction.source));
}

Transaction ReadTransaction(ByteReader* reader) {
  Transaction transaction{};
  transaction.txid = reader->U64();
  transaction.timestamp_ms = reader->I64();
  transaction.client_id = reader->U64();
  transaction.request_id = reader->U64();
  transaction.amount = reader->I64();
  transaction.account = reader->U32();
  transaction.counterparty = reader->U32();
  transaction.type = static_cast<TransactionType>(reader->U8());
  transaction.source = static_cast<FundSource>(reader->U8());
  return transaction;
}

std::size_t HistorySize(const Account& account) {
  return static_cast<std::size_t>(
      std::min<std::uint64_t>(account.history_count, kHistoryPerAccount));
}

}  // namespace

Bytes EncodeSnapshot(const LedgerState& state) {
  ByteWriter writer;
  writer.U32(kSnapshotMagic);
  writer.U32(kSnapshotVersion);
  writer.U64(state.last_txid);
  writer.I64(state.expected_total);

  writer.U32(state.account_count);
  for (std::uint32_t i = 0; i < state.account_count; ++i) {
    const Account& account = state.accounts[i];
    writer.I64(account.balance);
    writer.U64(account.history_count);
    for (std::size_t j = 0; j < HistorySize(account); ++j) {
      WriteHistoryEntry(account.history[j], &writer);
    }
  }

  std::uint32_t client_count = 0;
  for (const auto& set : state.clients) {
    for (const ClientSlot& slot : set) {
      if (slot.transaction.txid != 0) ++client_count;
    }
  }
  writer.U32(client_count);
  for (const auto& set : state.clients) {
    for (const ClientSlot& slot : set) {
      if (slot.transaction.txid == 0) continue;
      WriteTransaction(slot.transaction, &writer);
      writer.I64(slot.balance_after);
    }
  }

  writer.U32(Crc32(writer.bytes().data(), writer.bytes().size()));
  return writer.Take();
}

Status DecodeSnapshot(const Bytes& bytes, LedgerState* state) {
  if (bytes.size() < kCrcBytes) return Corrupt("file too short");
  const std::size_t payload_bytes = bytes.size() - kCrcBytes;
  const std::uint32_t expected_crc =
      ByteReader(bytes.data() + payload_bytes, kCrcBytes).U32();
  if (Crc32(bytes.data(), payload_bytes) != expected_crc) {
    return Corrupt("CRC mismatch");
  }

  ByteReader reader(bytes.data(), payload_bytes);
  if (reader.U32() != kSnapshotMagic) return Corrupt("bad magic");
  if (reader.U32() != kSnapshotVersion) return Corrupt("unsupported version");
  state->last_txid = reader.U64();
  state->expected_total = reader.I64();

  state->account_count = reader.U32();
  if (state->account_count > kMaxAccounts) return Corrupt("too many accounts");
  for (std::uint32_t i = 0; i < state->account_count; ++i) {
    Account& account = state->accounts[i];
    account.balance = reader.I64();
    account.history_count = reader.U64();
    for (std::size_t j = 0; j < HistorySize(account); ++j) {
      account.history[j] = ReadHistoryEntry(&reader);
    }
  }

  const std::uint32_t client_count = reader.U32();
  for (std::uint32_t i = 0; i < client_count && reader.ok(); ++i) {
    ClientSlot slot{};
    slot.transaction = ReadTransaction(&reader);
    slot.balance_after = reader.I64();
    StoreClientSlot(slot, state);
  }
  if (!reader.Finished()) return Corrupt("unexpected length");
  return OkStatus();
}

Status SaveSnapshot(const std::string& directory, const LedgerState& state) {
  const std::string path = directory + "/snapshot.bin";
  const std::string temporary_path = path + ".tmp";

  {
    const UniqueFd fd(::open(temporary_path.c_str(),
                             O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600));
    if (!fd.valid()) return ErrnoError("open " + temporary_path);
    if (Status written = WriteFully(fd.get(), EncodeSnapshot(state), 0);
        !written.ok()) {
      return written;
    }
    if (::fsync(fd.get()) != 0) return ErrnoError("fsync " + temporary_path);
  }
  if (::rename(temporary_path.c_str(), path.c_str()) != 0) {
    return ErrnoError("rename " + temporary_path);
  }
  return SyncDirectory(directory);
}

Result<bool> LoadSnapshot(const std::string& directory, LedgerState* state) {
  const std::string path = directory + "/snapshot.bin";
  const UniqueFd fd(::open(path.c_str(), O_RDONLY | O_CLOEXEC));
  if (!fd.valid()) {
    if (errno == ENOENT) return false;
    return ErrnoError("open " + path);
  }
  Result<Bytes> content = ReadWholeFile(fd.get());
  if (!content.ok()) return content.error();
  if (Status decoded = DecodeSnapshot(content.value(), state); !decoded.ok()) {
    return decoded.error();
  }
  return true;
}

}  // namespace bank::ledger
