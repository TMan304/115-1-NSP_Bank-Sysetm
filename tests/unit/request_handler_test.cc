#include "server/request_handler.h"

#include <gtest/gtest.h>

#include <string>

#include "support/engine_fixture.h"

namespace bank::server {
namespace {

using namespace bank::protocol;  // 測試大量使用 message 型別

class RequestHandlerTest : public bank::testing::EngineFixture {
 protected:
  Response Handle(const Frame& frame, Session* session) {
    ledger::TransactionEngine engine = MakeEngine();
    return RequestHandler(&config_, &engine).Handle(frame, session);
  }

  template <typename Message>
  Frame Send(const Message& message) {
    const Bytes encoded = EncodeMessage(message, config_.xor_key);
    last_response_ = Handle(Decode(encoded), &session_);
    return Decode(last_response_.encoded_frame);
  }

  Frame Decode(const Bytes& encoded) const {
    FrameDecoder decoder(config_.xor_key);
    decoder.Append(encoded.data(), encoded.size());
    auto frame = decoder.Next();
    EXPECT_TRUE(frame.ok() && frame.value().has_value());
    return *frame.value();
  }

  Frame Login(AccountId account, const std::string& pin) {
    LoginRequest login;
    login.request_id = 1;
    login.client_id = 5;
    login.account_id = account;
    login.pin = pin;
    return Send(login);
  }

  static ErrorCode ErrorOf(const Frame& frame) {
    auto error = DecodeMessage<ErrorResponse>(frame);
    return error.ok() ? error.value().code : ErrorCode::kOk;
  }

  ServerConfig config_;
  Session session_;
  Response last_response_;
};

TEST_F(RequestHandlerTest, RequiresLogin) {
  EXPECT_EQ(ErrorOf(Send(BalanceRequest{2})), ErrorCode::kNotLoggedIn);
}

TEST_F(RequestHandlerTest, FailedLoginClosesConnection) {
  EXPECT_EQ(ErrorOf(Login(1, "wrong")), ErrorCode::kAuthFailed);
  EXPECT_TRUE(last_response_.close_connection);
  // 不存在的帳戶必須得到一樣的錯誤。
  EXPECT_EQ(ErrorOf(Login(999, config_.pin)), ErrorCode::kAuthFailed);
  EXPECT_FALSE(session_.logged_in);
}

TEST_F(RequestHandlerTest, TransactionsUseLoggedInAccount) {
  ASSERT_TRUE(DecodeMessage<LoginResponse>(Login(2, config_.pin)).ok());
  EXPECT_EQ(ErrorOf(Login(1, config_.pin)), ErrorCode::kAlreadyLoggedIn);

  TransferRequest transfer;
  transfer.request_id = 2;
  transfer.to_account = 3;
  transfer.amount = 100;
  auto response = DecodeMessage<TransactionResponse>(Send(transfer));
  ASSERT_TRUE(response.ok());
  EXPECT_EQ(response.value().request_id, 2U);
  EXPECT_EQ(response.value().balance, 900);
  EXPECT_EQ(MakeEngine().Balance(3).value(), 1100);

  auto balance = DecodeMessage<BalanceResponse>(Send(BalanceRequest{3}));
  ASSERT_TRUE(balance.ok());
  EXPECT_EQ(balance.value().balance, 900);

  AuditRequest audit;
  audit.request_id = 4;
  auto history = DecodeMessage<AuditResponse>(Send(audit));
  ASSERT_TRUE(history.ok());
  ASSERT_EQ(history.value().entries.size(), 1U);
  EXPECT_EQ(history.value().entries[0].counterparty, 3U);
}

TEST_F(RequestHandlerTest, RejectsMalformedAndUnknownRequests) {
  ASSERT_TRUE(DecodeMessage<LoginResponse>(Login(1, config_.pin)).ok());
  const auto handle = [this](Opcode opcode, const Bytes& body) {
    return ErrorOf(
        Decode(Handle(Frame{opcode, body}, &session_).encoded_frame));
  };
  EXPECT_EQ(handle(Opcode::kDepositRequest, Bytes(3)),
            ErrorCode::kMalformedBody);
  EXPECT_EQ(handle(static_cast<Opcode>(0x7777), Bytes(8)),
            ErrorCode::kUnknownOpcode);
}

}  // namespace
}  // namespace bank::server
