// BankClient：一條到 server 的連線，提供所有銀行操作。
//
// 斷線或逾時後會自動重連，並以相同的 request_id 重送。Server 依
// (client_id, request_id) 去重，因此重送不會造成重複扣款。
//
// 一個物件只能由一個 thread 使用；多條連線請建立多個物件。
#ifndef BANK_CLIENT_BANK_CLIENT_H_
#define BANK_CLIENT_BANK_CLIENT_H_

#include <chrono>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "common/option_parser.h"
#include "common/result.h"
#include "common/types.h"
#include "net/frame_stream.h"
#include "protocol/messages.h"

namespace bank::client {

struct ClientOptions {
  std::string host = "127.0.0.1";
  std::uint16_t port = 9000;
  AccountId account_id = 1;
  std::string pin = "1234";
  std::uint8_t xor_key = 90;

  // 連線與登入、或等待單一回應的時間上限。
  std::chrono::milliseconds request_timeout{5000};
  // 同一個請求最多嘗試的次數，包含第一次。
  int max_attempts = 10;
  // 重試間隔從 initial_backoff 開始，每次加倍，最多到 max_backoff。
  std::chrono::milliseconds initial_backoff{50};
  std::chrono::milliseconds max_backoff{2000};
};

// bank-client 與 bank-benchmark 共用的連線參數。
// 用法：先 Register，解析完成後再由 Build 取得 ClientOptions。
class ConnectionFlags {
 public:
  void Register(OptionParser* parser);
  ClientOptions Build() const;

 private:
  ClientOptions options_;
  std::int64_t port_ = options_.port;
  std::int64_t xor_key_ = options_.xor_key;
  std::int64_t request_timeout_ms_ = options_.request_timeout.count();
  std::int64_t max_attempts_ = options_.max_attempts;
};

class BankClient {
 public:
  explicit BankClient(ClientOptions options);

  // 建立連線並登入。不一定要先呼叫：其他操作會在需要時自動連線。
  Status Connect();

  Result<protocol::TransactionResponse> Deposit(Money amount,
                                                FundSource source);
  Result<protocol::TransactionResponse> Withdraw(Money amount);
  Result<protocol::TransactionResponse> Transfer(AccountId to_account,
                                                 Money amount);
  Result<Money> Balance();
  Result<std::vector<HistoryEntry>> Audit(std::uint16_t limit);
  Status Heartbeat();

  // 建議的心跳間隔，為 server 閒置逾時的三分之一。
  std::chrono::milliseconds heartbeat_interval() const {
    return heartbeat_interval_;
  }
  // 至今重送請求的次數。
  std::uint64_t retry_count() const { return retry_count_; }

 private:
  // 送出請求並等待回應；連線問題會自動重試，server 明確拒絕則直接回傳錯誤。
  template <typename Response, typename Request>
  Result<Response> Call(Request request);

  // 在目前的連線上嘗試一次，不重試。
  template <typename Response, typename Request>
  Result<Response> Exchange(const Request& request, net::Deadline deadline);

  Status ConnectOnce();
  void WaitBeforeRetry(int failed_attempts);

  ClientOptions options_;
  std::mt19937_64 random_;
  std::uint64_t client_id_;
  std::uint64_t next_request_id_ = 1;
  std::optional<net::FrameStream> stream_;
  std::chrono::milliseconds heartbeat_interval_{10000};
  std::uint64_t retry_count_ = 0;
};

}  // namespace bank::client

#endif  // BANK_CLIENT_BANK_CLIENT_H_
