// bank-server 的設定。所有選項的說明見 docs/CONFIGURATION.md。
#ifndef BANK_SERVER_SERVER_CONFIG_H_
#define BANK_SERVER_SERVER_CONFIG_H_

#include <chrono>
#include <cstdint>
#include <string>

#include "common/log.h"
#include "common/result.h"
#include "common/types.h"
#include "ledger/failpoint.h"

namespace bank::server {

struct ServerConfig {
  std::string bind_address = "127.0.0.1";
  std::uint16_t port = 9000;
  std::size_t worker_count = 4;
  std::size_t max_connections_per_worker = 1024;

  std::string data_directory = "data";
  std::uint32_t account_count = 200;
  Money initial_balance = 100000;
  std::uint64_t snapshot_interval = 100000;

  std::string pin = "1234";
  std::uint8_t xor_key = 90;

  std::chrono::milliseconds idle_timeout{30000};
  std::chrono::milliseconds request_timeout{5000};
  std::chrono::milliseconds shutdown_timeout{5000};

  LogLevel log_level = LogLevel::kInfo;
  ledger::Failpoint failpoint = ledger::Failpoint::kNone;
};

struct ParsedServerConfig {
  ServerConfig config;
  std::string help_text;  // 使用者要求 --help 時才有內容
};

Result<ParsedServerConfig> ParseServerConfig(int argc, const char* const* argv);

}  // namespace bank::server

#endif  // BANK_SERVER_SERVER_CONFIG_H_
