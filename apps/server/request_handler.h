// RequestHandler：把一個請求 frame 轉換成一個回應 frame。
// 不接觸 socket，因此可以單獨測試。
#ifndef BANK_SERVER_REQUEST_HANDLER_H_
#define BANK_SERVER_REQUEST_HANDLER_H_

#include <cstdint>
#include <string>

#include "common/bytes.h"
#include "common/types.h"
#include "ledger/transaction_engine.h"
#include "protocol/frame.h"
#include "protocol/messages.h"
#include "server/server_config.h"

namespace bank::server {

// 一條連線的登入狀態。登入後只能操作自己的帳戶。
struct Session {
  bool logged_in = false;
  std::uint64_t client_id = 0;
  AccountId account_id = kNoAccount;
};

struct Response {
  Bytes encoded_frame;
  bool close_connection = false;  // 送完回應後關閉連線
};

class RequestHandler {
 public:
  // config 與 engine 必須活得比 handler 久。
  RequestHandler(const ServerConfig* config, ledger::TransactionEngine* engine)
      : config_(config), engine_(engine) {}

  Response Handle(const protocol::Frame& frame, Session* session);

  // 產生錯誤回應。request_id 為 0 代表不知道是哪個請求出錯。
  Bytes EncodeError(std::uint64_t request_id, const Error& error) const;

 private:
  Response HandleLogin(const protocol::Frame& frame, Session* session);

  // 執行交易並編碼結果。transaction 只需填入與交易種類有關的欄位。
  Response RunTransaction(std::uint64_t request_id, const Session& session,
                          ledger::Transaction transaction);

  template <typename Message>
  Response Reply(const Message& message) const {
    return Response{protocol::EncodeMessage(message, config_->xor_key)};
  }
  Response ReplyError(std::uint64_t request_id, const Error& error) const {
    return Response{EncodeError(request_id, error)};
  }

  const ServerConfig* config_;
  ledger::TransactionEngine* engine_;
};

}  // namespace bank::server

#endif  // BANK_SERVER_REQUEST_HANDLER_H_
