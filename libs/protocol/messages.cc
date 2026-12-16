#include "protocol/messages.h"

namespace bank::protocol {

void LoginRequest::Write(ByteWriter* writer) const {
  writer->U64(request_id);
  writer->U64(client_id);
  writer->U32(account_id);
  writer->String(pin);
}

LoginRequest LoginRequest::Read(ByteReader* reader) {
  LoginRequest message;
  message.request_id = reader->U64();
  message.client_id = reader->U64();
  message.account_id = reader->U32();
  message.pin = reader->String();
  return message;
}

void LoginResponse::Write(ByteWriter* writer) const {
  writer->U64(request_id);
  writer->U32(idle_timeout_ms);
}

LoginResponse LoginResponse::Read(ByteReader* reader) {
  LoginResponse message;
  message.request_id = reader->U64();
  message.idle_timeout_ms = reader->U32();
  return message;
}

void DepositRequest::Write(ByteWriter* writer) const {
  writer->U64(request_id);
  writer->I64(amount);
  writer->U8(static_cast<std::uint8_t>(source));
}

DepositRequest DepositRequest::Read(ByteReader* reader) {
  DepositRequest message;
  message.request_id = reader->U64();
  message.amount = reader->I64();
  message.source = static_cast<FundSource>(reader->U8());
  return message;
}

void WithdrawRequest::Write(ByteWriter* writer) const {
  writer->U64(request_id);
  writer->I64(amount);
}

WithdrawRequest WithdrawRequest::Read(ByteReader* reader) {
  WithdrawRequest message;
  message.request_id = reader->U64();
  message.amount = reader->I64();
  return message;
}

void TransferRequest::Write(ByteWriter* writer) const {
  writer->U64(request_id);
  writer->U32(to_account);
  writer->I64(amount);
}

TransferRequest TransferRequest::Read(ByteReader* reader) {
  TransferRequest message;
  message.request_id = reader->U64();
  message.to_account = reader->U32();
  message.amount = reader->I64();
  return message;
}

void TransactionResponse::Write(ByteWriter* writer) const {
  writer->U64(request_id);
  writer->U64(txid);
  writer->I64(balance);
}

TransactionResponse TransactionResponse::Read(ByteReader* reader) {
  TransactionResponse message;
  message.request_id = reader->U64();
  message.txid = reader->U64();
  message.balance = reader->I64();
  return message;
}

void BalanceRequest::Write(ByteWriter* writer) const {
  writer->U64(request_id);
}

BalanceRequest BalanceRequest::Read(ByteReader* reader) {
  BalanceRequest message;
  message.request_id = reader->U64();
  return message;
}

void BalanceResponse::Write(ByteWriter* writer) const {
  writer->U64(request_id);
  writer->I64(balance);
}

BalanceResponse BalanceResponse::Read(ByteReader* reader) {
  BalanceResponse message;
  message.request_id = reader->U64();
  message.balance = reader->I64();
  return message;
}

void AuditRequest::Write(ByteWriter* writer) const {
  writer->U64(request_id);
  writer->U16(limit);
}

AuditRequest AuditRequest::Read(ByteReader* reader) {
  AuditRequest message;
  message.request_id = reader->U64();
  message.limit = reader->U16();
  return message;
}

void AuditResponse::Write(ByteWriter* writer) const {
  writer->U64(request_id);
  writer->U16(static_cast<std::uint16_t>(entries.size()));
  for (const HistoryEntry& entry : entries) WriteHistoryEntry(entry, writer);
}

AuditResponse AuditResponse::Read(ByteReader* reader) {
  AuditResponse message;
  message.request_id = reader->U64();
  const std::uint16_t count = reader->U16();
  // 每讀一筆就檢查 ok()，避免偽造的 count 造成大量無意義的配置。
  for (std::uint16_t i = 0; i < count && reader->ok(); ++i) {
    message.entries.push_back(ReadHistoryEntry(reader));
  }
  return message;
}

void HeartbeatRequest::Write(ByteWriter* writer) const {
  writer->U64(request_id);
}

HeartbeatRequest HeartbeatRequest::Read(ByteReader* reader) {
  HeartbeatRequest message;
  message.request_id = reader->U64();
  return message;
}

void HeartbeatResponse::Write(ByteWriter* writer) const {
  writer->U64(request_id);
}

HeartbeatResponse HeartbeatResponse::Read(ByteReader* reader) {
  HeartbeatResponse message;
  message.request_id = reader->U64();
  return message;
}

void ErrorResponse::Write(ByteWriter* writer) const {
  writer->U64(request_id);
  writer->U16(static_cast<std::uint16_t>(code));
  writer->String(message);
}

ErrorResponse ErrorResponse::Read(ByteReader* reader) {
  ErrorResponse message;
  message.request_id = reader->U64();
  message.code = static_cast<ErrorCode>(reader->U16());
  message.message = reader->String();
  return message;
}

std::uint64_t PeekRequestId(const Frame& frame) {
  return ByteReader(frame.body).U64();
}

}  // namespace bank::protocol
