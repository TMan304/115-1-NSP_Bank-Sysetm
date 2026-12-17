#include "protocol/messages.h"

#include <gtest/gtest.h>

namespace bank::protocol {
namespace {

// 經過完整的 frame 編碼與解碼，另外確認截斷或多出資料時會被拒絕。
template <typename Message>
Message RoundTrip(const Message& message) {
  ByteWriter writer;
  message.Write(&writer);
  const Bytes body = writer.Take();

  Bytes truncated = body;
  truncated.pop_back();
  EXPECT_FALSE(DecodeMessage<Message>(Frame{Message::kOpcode, truncated}).ok());
  Bytes extended = body;
  extended.push_back(0);
  EXPECT_FALSE(DecodeMessage<Message>(Frame{Message::kOpcode, extended}).ok());

  const Bytes encoded = EncodeMessage(message, 0x33);
  FrameDecoder decoder(0x33);
  decoder.Append(encoded.data(), encoded.size());
  auto frame = decoder.Next();
  EXPECT_TRUE(frame.ok() && frame.value().has_value());
  EXPECT_EQ(PeekRequestId(*frame.value()), message.request_id);
  auto decoded = DecodeMessage<Message>(*frame.value());
  EXPECT_TRUE(decoded.ok());
  return decoded.ok() ? decoded.value() : Message{};
}

TEST(MessagesTest, Login) {
  LoginRequest request;
  request.request_id = 1;
  request.client_id = 0xFEEDFACECAFEBEEF;
  request.account_id = 42;
  request.pin = "9876";
  const LoginRequest decoded = RoundTrip(request);
  EXPECT_EQ(decoded.client_id, request.client_id);
  EXPECT_EQ(decoded.account_id, 42U);
  EXPECT_EQ(decoded.pin, "9876");

  LoginResponse response;
  response.request_id = 1;
  response.idle_timeout_ms = 30000;
  EXPECT_EQ(RoundTrip(response).idle_timeout_ms, 30000U);
}

TEST(MessagesTest, Transactions) {
  DepositRequest deposit;
  deposit.request_id = 2;
  deposit.amount = 500;
  deposit.source = FundSource::kPayroll;
  EXPECT_EQ(RoundTrip(deposit).amount, 500);
  EXPECT_EQ(RoundTrip(deposit).source, FundSource::kPayroll);

  WithdrawRequest withdraw;
  withdraw.request_id = 3;
  withdraw.amount = -1;  // 負數也要能正確傳輸，由帳本負責拒絕
  EXPECT_EQ(RoundTrip(withdraw).amount, -1);

  TransferRequest transfer;
  transfer.request_id = 4;
  transfer.to_account = 7;
  transfer.amount = 25;
  EXPECT_EQ(RoundTrip(transfer).to_account, 7U);
  EXPECT_EQ(RoundTrip(transfer).amount, 25);

  TransactionResponse response;
  response.request_id = 4;
  response.txid = 99;
  response.balance = 1000;
  EXPECT_EQ(RoundTrip(response).txid, 99U);
  EXPECT_EQ(RoundTrip(response).balance, 1000);
}

TEST(MessagesTest, Queries) {
  RoundTrip(BalanceRequest{5});
  RoundTrip(HeartbeatRequest{6});
  RoundTrip(HeartbeatResponse{6});

  BalanceResponse balance;
  balance.request_id = 5;
  balance.balance = 123;
  EXPECT_EQ(RoundTrip(balance).balance, 123);

  AuditRequest audit;
  audit.request_id = 7;
  audit.limit = 10;
  EXPECT_EQ(RoundTrip(audit).limit, 10);

  AuditResponse entries;
  entries.request_id = 7;
  entries.entries.push_back({8, 1700000000000, -50, 950, 3,
                             TransactionType::kTransfer, FundSource::kNone});
  const AuditResponse decoded = RoundTrip(entries);
  ASSERT_EQ(decoded.entries.size(), 1U);
  EXPECT_EQ(decoded.entries[0].txid, 8U);
  EXPECT_EQ(decoded.entries[0].delta, -50);
  EXPECT_EQ(decoded.entries[0].counterparty, 3U);
}

TEST(MessagesTest, ErrorResponse) {
  ErrorResponse error;
  error.request_id = 9;
  error.code = ErrorCode::kInsufficientFunds;
  error.message = "no money";
  const ErrorResponse decoded = RoundTrip(error);
  EXPECT_EQ(decoded.code, ErrorCode::kInsufficientFunds);
  EXPECT_EQ(decoded.message, "no money");
}

TEST(MessagesTest, RejectsWrongOpcode) {
  EXPECT_FALSE(
      DecodeMessage<BalanceRequest>(Frame{Opcode::kHeartbeatRequest, Bytes(8)})
          .ok());
}

}  // namespace
}  // namespace bank::protocol
