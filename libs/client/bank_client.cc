#include "client/bank_client.h"

#include <algorithm>
#include <thread>
#include <utility>

#include "common/log.h"

namespace bank::client {
namespace {

// Server 已明確處理並拒絕請求，重送也不會有不同結果。
bool IsFinalAnswer(ErrorCode code) {
  switch (code) {
    case ErrorCode::kIo:
    case ErrorCode::kTimeout:
    case ErrorCode::kConnectionClosed:
    case ErrorCode::kInvalidFrame: return false;
    default: return true;
  }
}

std::mt19937_64 SeededGenerator() {
  std::random_device device;
  std::seed_seq seed{device(), device(), device(), device()};
  return std::mt19937_64(seed);
}

}  // namespace

void ConnectionFlags::Register(OptionParser* parser) {
  parser->AddString("host", "BANK_HOST", "Server address", &options_.host);
  parser->AddInteger("port", "BANK_PORT", "Server port", 1, 65535, &port_);
  parser->AddString("pin", "BANK_PIN", "PIN used to log in", &options_.pin);
  parser->AddInteger("xor-key", "BANK_XOR_KEY",
                     "Payload obfuscation key, must match the server", 0, 255,
                     &xor_key_);
  parser->AddInteger("request-timeout-ms", "BANK_REQUEST_TIMEOUT_MS",
                     "Time limit of one attempt", 100, 600000,
                     &request_timeout_ms_);
  parser->AddInteger("max-attempts", "BANK_MAX_ATTEMPTS",
                     "Attempts per request, including the first", 1, 1000,
                     &max_attempts_);
}

ClientOptions ConnectionFlags::Build() const {
  ClientOptions options = options_;
  options.port = static_cast<std::uint16_t>(port_);
  options.xor_key = static_cast<std::uint8_t>(xor_key_);
  options.request_timeout = std::chrono::milliseconds(request_timeout_ms_);
  options.max_attempts = static_cast<int>(max_attempts_);
  return options;
}

BankClient::BankClient(ClientOptions options)
    : options_(std::move(options)),
      random_(SeededGenerator()),
      client_id_(random_()) {}

Status BankClient::Connect() {
  for (int attempt = 1;; ++attempt) {
    if (stream_.has_value()) return OkStatus();
    Status connected = ConnectOnce();
    if (connected.ok() || IsFinalAnswer(connected.error().code) ||
        attempt >= options_.max_attempts) {
      return connected;
    }
    BANK_LOG_DEBUG("connect attempt %d failed: %s", attempt,
                   connected.error().message.c_str());
    WaitBeforeRetry(attempt);
  }
}

Result<protocol::TransactionResponse> BankClient::Deposit(Money amount,
                                                          FundSource source) {
  protocol::DepositRequest request;
  request.amount = amount;
  request.source = source;
  return Call<protocol::TransactionResponse>(request);
}

Result<protocol::TransactionResponse> BankClient::Withdraw(Money amount) {
  protocol::WithdrawRequest request;
  request.amount = amount;
  return Call<protocol::TransactionResponse>(request);
}

Result<protocol::TransactionResponse> BankClient::Transfer(AccountId to_account,
                                                           Money amount) {
  protocol::TransferRequest request;
  request.to_account = to_account;
  request.amount = amount;
  return Call<protocol::TransactionResponse>(request);
}

Result<Money> BankClient::Balance() {
  auto response = Call<protocol::BalanceResponse>(protocol::BalanceRequest{});
  if (!response.ok()) return response.error();
  return response.value().balance;
}

Result<std::vector<HistoryEntry>> BankClient::Audit(std::uint16_t limit) {
  protocol::AuditRequest request;
  request.limit = limit;
  auto response = Call<protocol::AuditResponse>(request);
  if (!response.ok()) return response.error();
  return std::move(response).value().entries;
}

Status BankClient::Heartbeat() {
  auto response =
      Call<protocol::HeartbeatResponse>(protocol::HeartbeatRequest{});
  if (!response.ok()) return response.error();
  return OkStatus();
}

template <typename Response, typename Request>
Result<Response> BankClient::Call(Request request) {
  // 所有嘗試共用同一個 request_id，server 才能認出這是重送。
  request.request_id = next_request_id_++;

  for (int attempt = 1;; ++attempt) {
    Error error;
    if (Status connected = stream_.has_value() ? OkStatus() : ConnectOnce();
        !connected.ok()) {
      error = connected.error();
    } else {
      Result<Response> response = Exchange<Response>(
          request, net::Clock::now() + options_.request_timeout);
      if (response.ok()) return response;
      error = response.error();
    }

    if (IsFinalAnswer(error.code)) return error;
    // 連線狀態不明：晚到的回應可能被誤認為下一個請求的回應，必須重新連線。
    stream_.reset();
    if (attempt >= options_.max_attempts) return error;
    ++retry_count_;
    BANK_LOG_DEBUG("attempt %d failed: %s", attempt, error.message.c_str());
    WaitBeforeRetry(attempt);
  }
}

template <typename Response, typename Request>
Result<Response> BankClient::Exchange(const Request& request,
                                      net::Deadline deadline) {
  if (Status sent = stream_->Send(
          protocol::EncodeMessage(request, options_.xor_key), deadline);
      !sent.ok()) {
    return sent.error();
  }
  Result<protocol::Frame> frame = stream_->Receive(deadline);
  if (!frame.ok()) return frame.error();

  if (frame.value().opcode == protocol::Opcode::kErrorResponse) {
    auto rejected =
        protocol::DecodeMessage<protocol::ErrorResponse>(frame.value());
    if (!rejected.ok()) return Error{ErrorCode::kInvalidFrame, "bad response"};
    return Error{rejected.value().code, rejected.value().message};
  }
  Result<Response> response = protocol::DecodeMessage<Response>(frame.value());
  if (!response.ok() || response.value().request_id != request.request_id) {
    return Error{ErrorCode::kInvalidFrame, "response does not match request"};
  }
  return response;
}

Status BankClient::ConnectOnce() {
  const net::Deadline deadline = net::Clock::now() + options_.request_timeout;
  Result<UniqueFd> fd = net::Connect(options_.host, options_.port, deadline);
  if (!fd.ok()) return fd.error();
  stream_.emplace(std::move(fd).value(), options_.xor_key);

  protocol::LoginRequest login;
  login.request_id = next_request_id_++;
  login.client_id = client_id_;
  login.account_id = options_.account_id;
  login.pin = options_.pin;
  Result<protocol::LoginResponse> response =
      Exchange<protocol::LoginResponse>(login, deadline);
  if (!response.ok()) {
    stream_.reset();
    return response.error();
  }
  heartbeat_interval_ =
      std::chrono::milliseconds(response.value().idle_timeout_ms / 3);
  return OkStatus();
}

void BankClient::WaitBeforeRetry(int failed_attempts) {
  // 指數成長的等待時間，並隨機縮短至 50%~100%，避免大量 client 在 server
  // 恢復的瞬間同時重連。
  auto delay = options_.initial_backoff;
  for (int i = 1; i < failed_attempts && delay < options_.max_backoff; ++i) {
    delay *= 2;
  }
  delay = std::min(delay, options_.max_backoff);
  std::uniform_int_distribution<std::int64_t> jitter(delay.count() / 2,
                                                     delay.count());
  std::this_thread::sleep_for(std::chrono::milliseconds(jitter(random_)));
}

}  // namespace bank::client
