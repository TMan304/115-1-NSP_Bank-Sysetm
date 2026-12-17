#include "common/types.h"

namespace bank {

const char* TransactionTypeName(TransactionType type) {
  switch (type) {
    case TransactionType::kDeposit: return "deposit";
    case TransactionType::kWithdraw: return "withdraw";
    case TransactionType::kTransfer: return "transfer";
  }
  return "unknown";
}

const char* FundSourceName(FundSource source) {
  switch (source) {
    case FundSource::kNone: return "-";
    case FundSource::kCash: return "cash";
    case FundSource::kPayroll: return "payroll";
    case FundSource::kExternalBank: return "external";
    case FundSource::kInternalTransfer: return "internal";
  }
  return "unknown";
}

Result<FundSource> ParseDepositSource(const std::string& name) {
  for (const FundSource source :
       {FundSource::kCash, FundSource::kPayroll, FundSource::kExternalBank}) {
    if (name == FundSourceName(source)) return source;
  }
  return Error{ErrorCode::kInvalidFundSource,
               "fund source must be cash, payroll or external"};
}

bool IsDepositSource(FundSource source) {
  return source == FundSource::kCash || source == FundSource::kPayroll ||
         source == FundSource::kExternalBank;
}

void WriteHistoryEntry(const HistoryEntry& entry, ByteWriter* writer) {
  writer->U64(entry.txid);
  writer->I64(entry.timestamp_ms);
  writer->I64(entry.delta);
  writer->I64(entry.balance_after);
  writer->U32(entry.counterparty);
  writer->U8(static_cast<std::uint8_t>(entry.type));
  writer->U8(static_cast<std::uint8_t>(entry.source));
}

HistoryEntry ReadHistoryEntry(ByteReader* reader) {
  HistoryEntry entry{};
  entry.txid = reader->U64();
  entry.timestamp_ms = reader->I64();
  entry.delta = reader->I64();
  entry.balance_after = reader->I64();
  entry.counterparty = reader->U32();
  entry.type = static_cast<TransactionType>(reader->U8());
  entry.source = static_cast<FundSource>(reader->U8());
  return entry;
}

}  // namespace bank
