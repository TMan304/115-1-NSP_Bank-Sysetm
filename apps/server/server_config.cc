#include "server/server_config.h"

#include <vector>

#include "common/option_parser.h"
#include "ledger/ledger.h"
#include "ledger/shared_region.h"

namespace bank::server {

Result<ParsedServerConfig> ParseServerConfig(int argc,
                                             const char* const* argv) {
  ParsedServerConfig parsed;
  ServerConfig& config = parsed.config;

  // 解析器只處理 int64 與字串，先讀進來再轉成設定實際使用的型別。
  std::int64_t port = config.port;
  auto workers = static_cast<std::int64_t>(config.worker_count);
  auto max_connections =
      static_cast<std::int64_t>(config.max_connections_per_worker);
  std::int64_t accounts = config.account_count;
  auto snapshot_interval = static_cast<std::int64_t>(config.snapshot_interval);
  std::int64_t xor_key = config.xor_key;
  std::int64_t idle_timeout = config.idle_timeout.count();
  std::int64_t request_timeout = config.request_timeout.count();
  std::int64_t shutdown_timeout = config.shutdown_timeout.count();
  std::string log_level = "info";
  std::string failpoint = "none";

  OptionParser parser("bank-server [options]");
  parser.AddString("bind", "BANK_BIND", "Address to listen on",
                   &config.bind_address);
  parser.AddInteger("port", "BANK_PORT", "TCP port to listen on", 1, 65535,
                    &port);
  parser.AddInteger("workers", "BANK_WORKERS", "Number of worker processes", 1,
                    ledger::kMaxWorkers, &workers);
  parser.AddInteger("max-connections", "BANK_MAX_CONNECTIONS",
                    "Connection limit of each worker process", 1, 65536,
                    &max_connections);
  parser.AddString("data-dir", "BANK_DATA_DIR",
                   "Directory for the WAL and snapshot",
                   &config.data_directory);
  parser.AddInteger("accounts", "BANK_ACCOUNTS",
                    "Accounts to create on first start (ids 1..N)", 1,
                    ledger::kMaxAccounts, &accounts);
  parser.AddInteger("initial-balance", "BANK_INITIAL_BALANCE",
                    "Balance of each account on first start", 0,
                    ledger::kMaxBalance, &config.initial_balance);
  parser.AddInteger("snapshot-interval", "BANK_SNAPSHOT_INTERVAL",
                    "Transactions between two snapshots", 1, 1000000000,
                    &snapshot_interval);
  parser.AddString("pin", "BANK_PIN", "Demo PIN shared by all accounts",
                   &config.pin);
  parser.AddInteger("xor-key", "BANK_XOR_KEY",
                    "Payload obfuscation key, 0 disables it", 0, 255, &xor_key);
  parser.AddInteger("idle-timeout-ms", "BANK_IDLE_TIMEOUT_MS",
                    "Close a connection that stays silent this long", 100,
                    3600000, &idle_timeout);
  parser.AddInteger("request-timeout-ms", "BANK_REQUEST_TIMEOUT_MS",
                    "Limit for login, one incomplete frame or a stalled write",
                    100, 600000, &request_timeout);
  parser.AddInteger("shutdown-timeout-ms", "BANK_SHUTDOWN_TIMEOUT_MS",
                    "Wait this long for workers before killing them", 100,
                    600000, &shutdown_timeout);
  parser.AddString("log-level", "BANK_LOG_LEVEL", "debug, info, warn or error",
                   &log_level);
  parser.AddString("failpoint", "BANK_FAILPOINT",
                   "TESTING ONLY: none, before_wal, after_fsync, mid_apply or "
                   "before_ack",
                   &failpoint);

  Result<std::vector<std::string>> positional = parser.Parse(argc, argv);
  if (!positional.ok()) return positional.error();
  if (parser.help_requested()) {
    parsed.help_text = parser.Usage();
    return parsed;
  }
  if (!positional.value().empty()) {
    return Error{ErrorCode::kInvalidArgument,
                 "unexpected argument: " + positional.value().front()};
  }

  Result<LogLevel> parsed_level = ParseLogLevel(log_level);
  if (!parsed_level.ok()) return parsed_level.error();
  Result<ledger::Failpoint> parsed_failpoint =
      ledger::ParseFailpoint(failpoint);
  if (!parsed_failpoint.ok()) return parsed_failpoint.error();

  config.port = static_cast<std::uint16_t>(port);
  config.worker_count = static_cast<std::size_t>(workers);
  config.max_connections_per_worker = static_cast<std::size_t>(max_connections);
  config.account_count = static_cast<std::uint32_t>(accounts);
  config.snapshot_interval = static_cast<std::uint64_t>(snapshot_interval);
  config.xor_key = static_cast<std::uint8_t>(xor_key);
  config.idle_timeout = std::chrono::milliseconds(idle_timeout);
  config.request_timeout = std::chrono::milliseconds(request_timeout);
  config.shutdown_timeout = std::chrono::milliseconds(shutdown_timeout);
  config.log_level = parsed_level.value();
  config.failpoint = parsed_failpoint.value();
  return parsed;
}

}  // namespace bank::server
