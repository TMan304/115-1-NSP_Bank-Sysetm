#include "server/request_handler.h"

#include <vector>

#include "ledger/failpoint.h"

namespace bank::server {
namespace {

using protocol::DecodeMessage;
using protocol::Frame;
using protocol::Opcode;

// 比較時間不隨相符的字元數改變，避免從回應時間逐字猜出 PIN。
bool ConstantTimeEquals(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  unsigned difference = 0;
  for (std::size_t i = 0; i < a.size(); ++i) {
    difference |=
        static_cast<unsigned char>(a[i]) ^ static_cast<unsigned char>(b[i]);
  }
  return difference == 0;
}

}  // namespace

Response RequestHandler::Handle(const Frame& frame, Session* session) {
  const std::uint64_t request_id = protocol::PeekRequestId(frame);

  if (frame.opcode == Opcode::kLoginRequest) return HandleLogin(frame, session);
  if (!session->logged_in) {
    return ReplyError(request_id, {ErrorCode::kNotLoggedIn, "login first"});
  }

  switch (frame.opcode) {
    case Opcode::kDepositRequest: {
      auto request = DecodeMessage<protocol::DepositRequest>(frame);
      if (!request.ok()) return ReplyError(request_id, request.error());
      ledger::Transaction transaction{};
      transaction.type = TransactionType::kDeposit;
      transaction.amount = request.value().amount;
      transaction.source = request.value().source;
      return RunTransaction(request_id, *session, transaction);
    }

    case Opcode::kWithdrawRequest: {
      auto request = DecodeMessage<protocol::WithdrawRequest>(frame);
      if (!request.ok()) return ReplyError(request_id, request.error());
      ledger::Transaction transaction{};
      transaction.type = TransactionType::kWithdraw;
      transaction.amount = request.value().amount;
      return RunTransaction(request_id, *session, transaction);
    }

    case Opcode::kTransferRequest: {
      auto request = DecodeMessage<protocol::TransferRequest>(frame);
      if (!request.ok()) return ReplyError(request_id, request.error());
      ledger::Transaction transaction{};
      transaction.type = TransactionType::kTransfer;
      transaction.amount = request.value().amount;
      transaction.counterparty = request.value().to_account;
      return RunTransaction(request_id, *session, transaction);
    }

    case Opcode::kBalanceRequest: {
      auto request = DecodeMessage<protocol::BalanceRequest>(frame);
      if (!request.ok()) return ReplyError(request_id, request.error());
      Result<Money> balance = engine_->Balance(session->account_id);
      if (!balance.ok()) return ReplyError(request_id, balance.error());
      protocol::BalanceResponse response;
      response.request_id = request_id;
      response.balance = balance.value();
      return Reply(response);
    }

    case Opcode::kAuditRequest: {
      auto request = DecodeMessage<protocol::AuditRequest>(frame);
      if (!request.ok()) return ReplyError(request_id, request.error());
      Result<std::vector<HistoryEntry>> history =
          engine_->History(session->account_id, request.value().limit);
      if (!history.ok()) return ReplyError(request_id, history.error());
      protocol::AuditResponse response;
      response.request_id = request_id;
      response.entries = std::move(history).value();
      return Reply(response);
    }

    case Opcode::kHeartbeatRequest: {
      auto request = DecodeMessage<protocol::HeartbeatRequest>(frame);
      if (!request.ok()) return ReplyError(request_id, request.error());
      protocol::HeartbeatResponse response;
      response.request_id = request_id;
      return Reply(response);
    }

    default:
      return ReplyError(request_id,
                        {ErrorCode::kUnknownOpcode, "unsupported opcode"});
  }
}

Bytes RequestHandler::EncodeError(std::uint64_t request_id,
                                  const Error& error) const {
  protocol::ErrorResponse response;
  response.request_id = request_id;
  response.code = error.code;
  response.message = error.message;
  return protocol::EncodeMessage(response, config_->xor_key);
}

Response RequestHandler::HandleLogin(const Frame& frame, Session* session) {
  const std::uint64_t request_id = protocol::PeekRequestId(frame);
  if (session->logged_in) {
    return ReplyError(request_id,
                      {ErrorCode::kAlreadyLoggedIn, "already logged in"});
  }
  auto request = DecodeMessage<protocol::LoginRequest>(frame);
  if (!request.ok()) return ReplyError(request_id, request.error());
  const protocol::LoginRequest& login = request.value();

  // 帳戶不存在與 PIN 錯誤使用相同的回應，避免洩漏哪些帳戶存在。
  // 登入失敗就關閉連線，讓猜測 PIN 的成本提高。
  if (!engine_->Balance(login.account_id).ok() ||
      !ConstantTimeEquals(login.pin, config_->pin)) {
    Response response = ReplyError(
        request_id, {ErrorCode::kAuthFailed, "wrong account or PIN"});
    response.close_connection = true;
    return response;
  }

  session->logged_in = true;
  session->client_id = login.client_id;
  session->account_id = login.account_id;

  protocol::LoginResponse response;
  response.request_id = request_id;
  response.idle_timeout_ms =
      static_cast<std::uint32_t>(config_->idle_timeout.count());
  return Reply(response);
}

Response RequestHandler::RunTransaction(std::uint64_t request_id,
                                        const Session& session,
                                        ledger::Transaction transaction) {
  transaction.client_id = session.client_id;
  transaction.request_id = request_id;
  transaction.account = session.account_id;

  Result<ledger::TransactionResult> result = engine_->Execute(transaction);
  if (!result.ok()) return ReplyError(request_id, result.error());
  ledger::HitFailpoint(ledger::Failpoint::kBeforeAck);

  protocol::TransactionResponse response;
  response.request_id = request_id;
  response.txid = result.value().txid;
  response.balance = result.value().balance;
  return Reply(response);
}

}  // namespace bank::server
