// 以原始 socket 測試 server 面對異常 client 時的行為。
#include <gtest/gtest.h>
#include <poll.h>

#include <array>
#include <chrono>
#include <vector>

#include "client/bank_client.h"
#include "net/frame_stream.h"
#include "net/socket.h"
#include "protocol/messages.h"
#include "support/server_process.h"
#include "support/temp_directory.h"

namespace bank::testing {
namespace {

using namespace bank::protocol;  // 測試大量使用 message 型別
using std::chrono::milliseconds;

constexpr std::uint8_t kXorKey = 90;

net::Deadline After(int ms) { return net::Clock::now() + milliseconds(ms); }

class ProtocolTest : public ::testing::Test {
 protected:
  ProtocolTest()
      : server_(directory_.path(), {"--request-timeout-ms", "300"}) {}

  UniqueFd OpenSocket() const {
    auto fd = net::Connect("127.0.0.1", server_.port(), After(1000));
    EXPECT_TRUE(fd.ok());
    return std::move(fd).value();
  }

  net::FrameStream LoggedInStream(std::uint64_t client_id) const {
    net::FrameStream stream(OpenSocket(), kXorKey);
    LoginRequest login;
    login.request_id = 1;
    login.client_id = client_id;
    login.account_id = 1;
    login.pin = "1234";
    EXPECT_TRUE(Exchange<LoginResponse>(&stream, login).ok());
    return stream;
  }

  template <typename Response, typename Request>
  static Result<Response> Exchange(net::FrameStream* stream,
                                   const Request& request) {
    if (Status sent =
            stream->Send(EncodeMessage(request, kXorKey), After(2000));
        !sent.ok()) {
      return sent.error();
    }
    auto frame = stream->Receive(After(2000));
    if (!frame.ok()) return frame.error();
    return DecodeMessage<Response>(frame.value());
  }

  // 讀取到對方關閉連線為止；逾時則回傳 false。
  static bool IsClosedWithin(int fd, int ms) {
    const net::Deadline deadline = After(ms);
    std::array<std::uint8_t, 65536> buffer;
    while (net::WaitFor(fd, POLLIN, deadline).ok()) {
      const auto io = net::ReadSome(fd, buffer.data(), buffer.size());
      if (io.state == net::IoState::kClosed ||
          io.state == net::IoState::kError) {
        return true;
      }
    }
    return false;
  }

  bool ServerStillWorks() const {
    return client::BankClient(server_.OptionsFor(3)).Balance().ok();
  }

  TempDirectory directory_;
  ServerProcess server_;
};

TEST_F(ProtocolTest, ResentRequestOnNewConnectionIsNotExecutedTwice) {
  WithdrawRequest withdraw;
  withdraw.request_id = 2;
  withdraw.amount = 100;
  net::FrameStream first = LoggedInStream(42);
  const auto original = Exchange<TransactionResponse>(&first, withdraw);
  // 模擬回應遺失：同一個 client_id 以新連線重送。
  net::FrameStream second = LoggedInStream(42);
  const auto resent = Exchange<TransactionResponse>(&second, withdraw);
  ASSERT_TRUE(original.ok());
  ASSERT_TRUE(resent.ok());
  EXPECT_EQ(resent.value().txid, original.value().txid);
  EXPECT_EQ(resent.value().balance, original.value().balance);

  withdraw.amount = 200;  // 相同 request_id、不同內容
  const auto conflict = Exchange<ErrorResponse>(&second, withdraw);
  ASSERT_TRUE(conflict.ok());
  EXPECT_EQ(conflict.value().code, ErrorCode::kRequestConflict);
}

TEST_F(ProtocolTest, CorruptFrameGetsErrorThenClose) {
  Bytes frame = EncodeMessage(BalanceRequest{1}, kXorKey);
  frame.back() ^= 1;
  const UniqueFd fd = OpenSocket();
  ASSERT_EQ(net::WriteSome(fd.get(), frame.data(), frame.size()).bytes,
            frame.size());

  ASSERT_TRUE(net::WaitFor(fd.get(), POLLIN, After(1000)).ok());
  std::array<std::uint8_t, 256> buffer;
  const auto io = net::ReadSome(fd.get(), buffer.data(), buffer.size());
  FrameDecoder decoder(kXorKey);
  decoder.Append(buffer.data(), io.bytes);
  auto response = decoder.Next();
  ASSERT_TRUE(response.ok() && response.value().has_value());
  const auto error = DecodeMessage<ErrorResponse>(*response.value());
  ASSERT_TRUE(error.ok());
  EXPECT_EQ(error.value().code, ErrorCode::kInvalidFrame);
  EXPECT_TRUE(IsClosedWithin(fd.get(), 1000));
  EXPECT_TRUE(ServerStillWorks());
}

TEST_F(ProtocolTest, GarbageDoesNotAffectOtherClients) {
  const UniqueFd fd = OpenSocket();
  const std::string http = "GET / HTTP/1.1\r\nHost: localhost\r\n\r\n";
  net::WriteSome(fd.get(), reinterpret_cast<const std::uint8_t*>(http.data()),
                 http.size());
  EXPECT_TRUE(IsClosedWithin(fd.get(), 1000));
  EXPECT_TRUE(ServerStillWorks());
}

TEST_F(ProtocolTest, ClosesConnectionThatNeverLogsIn) {
  const UniqueFd fd = OpenSocket();
  EXPECT_TRUE(IsClosedWithin(fd.get(), 2000));
}

// 只送出部分 frame 就停住的 client（slowloris）不可以一直占用連線。
TEST_F(ProtocolTest, ClosesConnectionWithIncompleteFrame) {
  net::FrameStream stream = LoggedInStream(7);
  Bytes partial = EncodeMessage(BalanceRequest{2}, kXorKey);
  partial.resize(10);
  ASSERT_TRUE(stream.Send(partial, After(1000)).ok());
  const auto response = stream.Receive(After(2000));
  ASSERT_FALSE(response.ok());
  EXPECT_EQ(response.error().code, ErrorCode::kConnectionClosed);
}

// 只送請求、不收回應的 client 會觸發 backpressure，最後因寫入停滯被關閉。
TEST_F(ProtocolTest, ClosesClientThatNeverReads) {
  client::BankClient seed(server_.OptionsFor(1));
  for (int i = 0; i < 32; ++i) {  // 讓每個稽核回應都有 32 筆資料
    ASSERT_TRUE(seed.Deposit(1, FundSource::kCash).ok());
  }
  net::FrameStream stream = LoggedInStream(8);
  AuditRequest audit;
  audit.request_id = 2;
  const Bytes request = EncodeMessage(audit, kXorKey);
  Status sent = OkStatus();
  while (sent.ok()) sent = stream.Send(request, After(5000));
  // 必須是 server 主動關閉，而不是 client 自己等到逾時。
  EXPECT_EQ(sent.error().code, ErrorCode::kConnectionClosed);
  EXPECT_TRUE(ServerStillWorks());
}

}  // namespace
}  // namespace bank::testing
