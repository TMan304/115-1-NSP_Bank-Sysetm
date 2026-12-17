// 各 opcode 的 body 定義。每個 message 都有：
//   kOpcode      對應的 opcode
//   Write()      依 docs/protocol.md 的欄位順序寫入
//   Read()       以相同順序讀取；長度是否正確由 DecodeMessage 統一檢查
//
// 所有 body 都以 request_id 開頭，response 會原樣帶回，讓 client 能對應請求。
#ifndef BANK_PROTOCOL_MESSAGES_H_
#define BANK_PROTOCOL_MESSAGES_H_

#include <cstdint>
#include <string>
#include <vector>

#include "common/bytes.h"
#include "common/result.h"
#include "common/types.h"
#include "protocol/frame.h"

namespace bank::protocol {

// 一次稽核查詢最多回傳的筆數，等於每個帳戶保留的紀錄數。
constexpr std::uint16_t kMaxAuditEntries = 32;

struct LoginRequest {
  static constexpr Opcode kOpcode = Opcode::kLoginRequest;
  std::uint64_t request_id = 0;
  std::uint64_t client_id = 0;  // 與 request_id 組成 idempotency key
  AccountId account_id = kNoAccount;
  std::string pin;

  void Write(ByteWriter* writer) const;
  static LoginRequest Read(ByteReader* reader);
};

struct LoginResponse {
  static constexpr Opcode kOpcode = Opcode::kLoginResponse;
  std::uint64_t request_id = 0;
  std::uint32_t idle_timeout_ms = 0;  // client 必須在此時間內送出下一個請求

  void Write(ByteWriter* writer) const;
  static LoginResponse Read(ByteReader* reader);
};

struct DepositRequest {
  static constexpr Opcode kOpcode = Opcode::kDepositRequest;
  std::uint64_t request_id = 0;
  Money amount = 0;
  FundSource source = FundSource::kCash;

  void Write(ByteWriter* writer) const;
  static DepositRequest Read(ByteReader* reader);
};

struct WithdrawRequest {
  static constexpr Opcode kOpcode = Opcode::kWithdrawRequest;
  std::uint64_t request_id = 0;
  Money amount = 0;

  void Write(ByteWriter* writer) const;
  static WithdrawRequest Read(ByteReader* reader);
};

struct TransferRequest {
  static constexpr Opcode kOpcode = Opcode::kTransferRequest;
  std::uint64_t request_id = 0;
  AccountId to_account = kNoAccount;
  Money amount = 0;

  void Write(ByteWriter* writer) const;
  static TransferRequest Read(ByteReader* reader);
};

// 儲值、提款、轉帳成功後的共用回應。
struct TransactionResponse {
  static constexpr Opcode kOpcode = Opcode::kTransactionResponse;
  std::uint64_t request_id = 0;
  std::uint64_t txid = 0;
  Money balance = 0;  // 登入帳戶在該筆交易完成當下的餘額

  void Write(ByteWriter* writer) const;
  static TransactionResponse Read(ByteReader* reader);
};

struct BalanceRequest {
  static constexpr Opcode kOpcode = Opcode::kBalanceRequest;
  std::uint64_t request_id = 0;

  void Write(ByteWriter* writer) const;
  static BalanceRequest Read(ByteReader* reader);
};

struct BalanceResponse {
  static constexpr Opcode kOpcode = Opcode::kBalanceResponse;
  std::uint64_t request_id = 0;
  Money balance = 0;

  void Write(ByteWriter* writer) const;
  static BalanceResponse Read(ByteReader* reader);
};

struct AuditRequest {
  static constexpr Opcode kOpcode = Opcode::kAuditRequest;
  std::uint64_t request_id = 0;
  std::uint16_t limit = kMaxAuditEntries;

  void Write(ByteWriter* writer) const;
  static AuditRequest Read(ByteReader* reader);
};

struct AuditResponse {
  static constexpr Opcode kOpcode = Opcode::kAuditResponse;
  std::uint64_t request_id = 0;
  std::vector<HistoryEntry> entries;  // 由新到舊

  void Write(ByteWriter* writer) const;
  static AuditResponse Read(ByteReader* reader);
};

struct HeartbeatRequest {
  static constexpr Opcode kOpcode = Opcode::kHeartbeatRequest;
  std::uint64_t request_id = 0;

  void Write(ByteWriter* writer) const;
  static HeartbeatRequest Read(ByteReader* reader);
};

struct HeartbeatResponse {
  static constexpr Opcode kOpcode = Opcode::kHeartbeatResponse;
  std::uint64_t request_id = 0;

  void Write(ByteWriter* writer) const;
  static HeartbeatResponse Read(ByteReader* reader);
};

struct ErrorResponse {
  static constexpr Opcode kOpcode = Opcode::kErrorResponse;
  std::uint64_t request_id = 0;  // 無法得知是哪個請求出錯時為 0
  ErrorCode code = ErrorCode::kOk;
  std::string message;

  void Write(ByteWriter* writer) const;
  static ErrorResponse Read(ByteReader* reader);
};

// 將 message 編碼成可以直接送出的完整 frame。
template <typename Message>
Bytes EncodeMessage(const Message& message, std::uint8_t xor_key) {
  ByteWriter writer;
  message.Write(&writer);
  return EncodeFrame(Message::kOpcode, writer.Take(), xor_key);
}

// 將 frame 解碼成指定的 message。opcode 不符、欄位不足或有多餘資料都是錯誤。
template <typename Message>
Result<Message> DecodeMessage(const Frame& frame) {
  if (frame.opcode != Message::kOpcode) {
    return Error{ErrorCode::kUnknownOpcode, "unexpected opcode"};
  }
  ByteReader reader(frame.body);
  Message message = Message::Read(&reader);
  if (!reader.Finished()) {
    return Error{ErrorCode::kMalformedBody, "body does not match opcode"};
  }
  return message;
}

// 只讀取 body 開頭的 request_id；body 太短時回傳 0。
std::uint64_t PeekRequestId(const Frame& frame);

}  // namespace bank::protocol

#endif  // BANK_PROTOCOL_MESSAGES_H_
