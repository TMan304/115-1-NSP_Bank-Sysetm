#include "server/connection.h"

#include <gtest/gtest.h>
#include <poll.h>
#include <sys/socket.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>

#include "net/socket.h"
#include "protocol/messages.h"
#include "support/engine_fixture.h"
#include "support/transactions.h"

namespace bank::server {
namespace {

using namespace bank::protocol;  // 測試大量使用 message 型別

class ConnectionTest : public bank::testing::EngineFixture {
 protected:
  // 用 socketpair 取代 TCP，測試端可以完全控制何時收送。
  void SetUp() override {
    EngineFixture::SetUp();
    engine_ = MakeEngine();
    int fds[2];
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, fds), 0);
    peer_ = UniqueFd(fds[0]);
    connection_.emplace(UniqueFd(fds[1]), &config_, &handler_,
                        &region_->get()->metrics, 0, now_);
    LoginRequest login;
    login.account_id = 1;
    login.pin = config_.pin;
    Write(EncodeMessage(login, config_.xor_key));
    connection_->OnReady(now_);
    ASSERT_EQ(ReceiveAll(), 1U);
  }

  std::size_t Write(const Bytes& data) {
    return net::WriteSome(peer_.get(), data.data(), data.size()).bytes;
  }

  // 收下目前所有的回應，回傳完整 frame 的數量。
  std::size_t ReceiveAll() {
    std::array<std::uint8_t, 65536> buffer;
    while (true) {
      const auto io = net::ReadSome(peer_.get(), buffer.data(), buffer.size());
      if (io.state != net::IoState::kProgress) break;
      decoder_.Append(buffer.data(), io.bytes);
    }
    std::size_t count = 0;
    while (true) {
      auto next = decoder_.Next();
      if (!next.ok() || !next.value().has_value()) return count;
      ++count;
    }
  }

  ServerConfig config_;
  // SetUp 取得 shared memory 後才換成可用的 engine。
  ledger::TransactionEngine engine_{nullptr, nullptr, 0};
  RequestHandler handler_{&config_, &engine_};
  net::Clock::time_point now_ = net::Clock::now();
  UniqueFd peer_;
  std::optional<Connection> connection_;
  FrameDecoder decoder_{config_.xor_key};
};

TEST_F(ConnectionTest, PausesReadingWhilePeerDoesNotReceive) {
  // 每個稽核回應約 1 KB，請求只有 26 bytes，因此很快就會累積輸出。
  for (std::uint64_t i = 1; i <= ledger::kHistoryPerAccount; ++i) {
    ASSERT_TRUE(engine_.Execute(bank::testing::Deposit(i, 1, 1)).ok());
  }
  AuditRequest audit;
  const Bytes request = EncodeMessage(audit, config_.xor_key);

  std::size_t sent = 0;
  while ((connection_->PollEvents() & POLLIN) != 0) {
    ASSERT_LT(sent, 100000U) << "connection never applied backpressure";
    ASSERT_EQ(Write(request), request.size());
    ++sent;
    connection_->OnReady(now_);
  }
  // 暫停期間即使被呼叫，也不再處理新的請求。
  const std::uint64_t handled = region_->get()->metrics.requests_total;
  ASSERT_EQ(Write(request), request.size());
  ++sent;
  connection_->OnReady(now_);
  EXPECT_EQ(region_->get()->metrics.requests_total, handled);

  // 對方開始接收後必須恢復，而且一個回應都不能少。
  std::size_t received = 0;
  for (int i = 0; i < 1000 && received < sent; ++i) {
    received += ReceiveAll();
    connection_->OnReady(now_);
  }
  EXPECT_EQ(received, sent);
  EXPECT_NE(connection_->PollEvents() & POLLIN, 0);
}

TEST_F(ConnectionTest, ResumesWhenFlushEndsPause) {
  // 回應超過暫停門檻，但一次就能全部送出：之後不會再有 POLLOUT，
  // 留在 decoder 的請求也不會觸發 POLLIN，必須在同一次 OnReady 處理完。
  for (std::uint64_t i = 1; i <= ledger::kHistoryPerAccount; ++i) {
    ASSERT_TRUE(engine_.Execute(bank::testing::Deposit(i, 1, 1)).ok());
  }
  // 預設的 send buffer 小於門檻，會留下 POLLOUT 而測不到這個情況。
  int size = static_cast<int>(kMaxPendingOutputBytes) * 2;
  socklen_t length = sizeof(size);
  ASSERT_EQ(
      ::setsockopt(connection_->fd(), SOL_SOCKET, SO_SNDBUF, &size, length), 0);
  ASSERT_EQ(
      ::getsockopt(connection_->fd(), SOL_SOCKET, SO_SNDBUF, &size, &length),
      0);
  if (size < static_cast<int>(kMaxPendingOutputBytes) * 3 / 2) {
    GTEST_SKIP() << "net.core.wmem_max is too small: " << size;
  }

  const Bytes request = EncodeMessage(AuditRequest{}, config_.xor_key);
  const std::size_t sent = 16 * 1024 / request.size();  // 一次讀取就能收完
  Bytes batch;
  for (std::size_t i = 0; i < sent; ++i) {
    batch.insert(batch.end(), request.begin(), request.end());
  }
  ASSERT_EQ(Write(batch), batch.size());

  // 和 event loop 一樣，只有 poll 回報就緒才呼叫 OnReady。
  std::size_t received = 0;
  while (true) {
    pollfd entry{connection_->fd(), connection_->PollEvents(), 0};
    ASSERT_GE(::poll(&entry, 1, 0), 0);
    if (entry.revents == 0) break;
    connection_->OnReady(now_);
    received += ReceiveAll();
  }
  EXPECT_EQ(received, sent);
}

TEST_F(ConnectionTest, HandlesPipelinedRequestsInOneRead) {
  Bytes batch;
  for (std::uint64_t id = 1; id <= 10; ++id) {
    const Bytes request = EncodeMessage(BalanceRequest{id}, config_.xor_key);
    batch.insert(batch.end(), request.begin(), request.end());
  }
  Write(batch);
  connection_->OnReady(now_);
  EXPECT_EQ(ReceiveAll(), 10U);
}

TEST_F(ConnectionTest, ClosesAfterIdleTimeout) {
  connection_->CheckTimeouts(now_ + config_.idle_timeout);
  EXPECT_FALSE(connection_->finished());
  connection_->CheckTimeouts(now_ + config_.idle_timeout +
                             std::chrono::milliseconds(1));
  EXPECT_TRUE(connection_->finished());
}

TEST_F(ConnectionTest, DrainAnswersRequestsAlreadyReceived) {
  Write(EncodeMessage(BalanceRequest{1}, config_.xor_key));
  connection_->BeginDrain(now_);
  EXPECT_EQ(ReceiveAll(), 1U);
  EXPECT_TRUE(connection_->finished());
}

}  // namespace
}  // namespace bank::server
