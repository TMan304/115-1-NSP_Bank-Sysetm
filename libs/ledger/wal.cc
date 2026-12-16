#include "ledger/wal.h"

#include <fcntl.h>
#include <unistd.h>

#include "common/crc32.h"
#include "common/log.h"
#include "ledger/file_util.h"

namespace bank::ledger {
namespace {

constexpr std::uint32_t kRecordMagic = 0x57414C31U;  // ASCII "WAL1"
constexpr std::size_t kCrcOffset = kWalRecordBytes - 4;

bool IsKnownType(TransactionType type) {
  return type == TransactionType::kDeposit ||
         type == TransactionType::kWithdraw ||
         type == TransactionType::kTransfer;
}

}  // namespace

Bytes EncodeWalRecord(const Transaction& transaction) {
  ByteWriter writer;
  writer.U32(kRecordMagic);
  writer.U64(transaction.txid);
  writer.I64(transaction.timestamp_ms);
  writer.U64(transaction.client_id);
  writer.U64(transaction.request_id);
  writer.I64(transaction.amount);
  writer.U32(transaction.account);
  writer.U32(transaction.counterparty);
  writer.U8(static_cast<std::uint8_t>(transaction.type));
  writer.U8(static_cast<std::uint8_t>(transaction.source));
  while (writer.bytes().size() < kCrcOffset) writer.U8(0);  // 保留欄位
  writer.U32(Crc32(writer.bytes().data(), kCrcOffset));
  return writer.Take();
}

Result<Transaction> DecodeWalRecord(const std::uint8_t* data,
                                    std::size_t size) {
  const Error corrupt{ErrorCode::kCorruptData, "invalid WAL record"};
  if (size < kWalRecordBytes) return corrupt;
  if (ByteReader(data + kCrcOffset, 4).U32() != Crc32(data, kCrcOffset)) {
    return corrupt;
  }

  ByteReader reader(data, kWalRecordBytes);
  if (reader.U32() != kRecordMagic) return corrupt;
  Transaction transaction{};
  transaction.txid = reader.U64();
  transaction.timestamp_ms = reader.I64();
  transaction.client_id = reader.U64();
  transaction.request_id = reader.U64();
  transaction.amount = reader.I64();
  transaction.account = reader.U32();
  transaction.counterparty = reader.U32();
  transaction.type = static_cast<TransactionType>(reader.U8());
  transaction.source = static_cast<FundSource>(reader.U8());
  if (!IsKnownType(transaction.type)) return corrupt;
  return transaction;
}

Result<Wal> Wal::Open(const std::string& directory) {
  const std::string path = directory + "/wal.log";
  UniqueFd fd(::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600));
  if (!fd.valid()) return ErrnoError("open " + path);
  if (Status synced = SyncDirectory(directory); !synced.ok()) {
    return synced.error();
  }
  return Wal(std::move(fd));
}

Result<std::vector<Transaction>> Wal::ReadAll() const {
  Result<Bytes> content = ReadWholeFile(fd_.get());
  if (!content.ok()) return content.error();
  const Bytes& bytes = content.value();

  std::vector<Transaction> transactions;
  std::size_t offset = 0;
  while (offset < bytes.size()) {
    const std::size_t remaining = bytes.size() - offset;
    Result<Transaction> record =
        DecodeWalRecord(bytes.data() + offset, remaining);
    if (!record.ok()) {
      // 每筆 record 都會先持久化才寫下一筆，所以只有最後一筆可能不完整。
      if (remaining > kWalRecordBytes) {
        return Error{ErrorCode::kCorruptData, "WAL is corrupt at offset " +
                                                  std::to_string(offset) +
                                                  ", before the last record"};
      }
      BANK_LOG_WARN("ignoring torn WAL tail: %zu bytes at offset %zu",
                    remaining, offset);
      break;
    }
    transactions.push_back(record.value());
    offset += kWalRecordBytes;
  }
  return transactions;
}

Status Wal::Write(const Transaction& transaction, std::uint64_t offset) const {
  return WriteFully(fd_.get(), EncodeWalRecord(transaction),
                    static_cast<off_t>(offset));
}

Status Wal::Sync() const {
  if (::fdatasync(fd_.get()) != 0) return ErrnoError("fdatasync WAL");
  return OkStatus();
}

Status Wal::Truncate() const {
  if (::ftruncate(fd_.get(), 0) != 0) return ErrnoError("truncate WAL");
  return Sync();
}

}  // namespace bank::ledger
