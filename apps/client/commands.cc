#include "commands.h"

#include <poll.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <limits>
#include <optional>
#include <sstream>

namespace bank::cli {

const char kCommandHelp[] =
    "Commands:\n"
    "  balance                     Show the balance\n"
    "  deposit <amount> [source]   Source: cash (default), payroll, external\n"
    "  withdraw <amount>           Withdraw money\n"
    "  transfer <account> <amount> Send money to another account\n"
    "  audit [count]               Show recent entries and fund sources\n"
    "  ping                        Send one heartbeat\n"
    "  shell                       Interactive mode with automatic "
    "heartbeats\n";

namespace {

using Arguments = std::vector<std::string>;

Error UsageError(const std::string& usage) {
  return Error{ErrorCode::kInvalidArgument, "usage: " + usage};
}

// 解析 [1, max] 範圍內的整數。
std::optional<std::int64_t> ParsePositive(
    const std::string& text,
    std::int64_t max = std::numeric_limits<std::int64_t>::max()) {
  std::int64_t value = 0;
  const char* end = text.data() + text.size();
  const auto parsed = std::from_chars(text.data(), end, value);
  if (parsed.ec != std::errc() || parsed.ptr != end || value < 1 ||
      value > max) {
    return std::nullopt;
  }
  return value;
}

Status PrintTransaction(const Result<protocol::TransactionResponse>& result) {
  if (!result.ok()) return result.error();
  std::printf("OK txid=%llu balance=%lld\n",
              static_cast<unsigned long long>(result.value().txid),
              static_cast<long long>(result.value().balance));
  return OkStatus();
}

Status Balance(client::BankClient* client) {
  const Result<Money> balance = client->Balance();
  if (!balance.ok()) return balance.error();
  std::printf("balance=%lld\n", static_cast<long long>(balance.value()));
  return OkStatus();
}

Status Deposit(const Arguments& arguments, client::BankClient* client) {
  const Error usage = UsageError("deposit <amount> [cash|payroll|external]");
  if (arguments.size() < 2 || arguments.size() > 3) return usage;
  const auto amount = ParsePositive(arguments[1]);
  if (!amount.has_value()) return usage;
  const Result<FundSource> source =
      ParseDepositSource(arguments.size() == 3 ? arguments[2] : "cash");
  if (!source.ok()) return source.error();
  return PrintTransaction(client->Deposit(*amount, source.value()));
}

Status Withdraw(const Arguments& arguments, client::BankClient* client) {
  const auto amount =
      arguments.size() == 2 ? ParsePositive(arguments[1]) : std::nullopt;
  if (!amount.has_value()) return UsageError("withdraw <amount>");
  return PrintTransaction(client->Withdraw(*amount));
}

Status Transfer(const Arguments& arguments, client::BankClient* client) {
  const Error usage = UsageError("transfer <account> <amount>");
  if (arguments.size() != 3) return usage;
  const auto account =
      ParsePositive(arguments[1], std::numeric_limits<AccountId>::max());
  const auto amount = ParsePositive(arguments[2]);
  if (!account.has_value() || !amount.has_value()) return usage;
  return PrintTransaction(
      client->Transfer(static_cast<AccountId>(*account), *amount));
}

void PrintHistoryEntry(const HistoryEntry& entry) {
  const std::time_t seconds = entry.timestamp_ms / 1000;
  std::tm local{};
  localtime_r(&seconds, &local);
  char time_text[32];
  std::strftime(time_text, sizeof(time_text), "%Y-%m-%d %H:%M:%S", &local);

  const std::string counterparty = entry.counterparty == kNoAccount
                                       ? "-"
                                       : std::to_string(entry.counterparty);
  std::printf("%-8llu %-19s %-9s %-9s %12s %+12lld %12lld\n",
              static_cast<unsigned long long>(entry.txid), time_text,
              TransactionTypeName(entry.type), FundSourceName(entry.source),
              counterparty.c_str(), static_cast<long long>(entry.delta),
              static_cast<long long>(entry.balance_after));
}

Status Audit(const Arguments& arguments, client::BankClient* client) {
  std::int64_t limit = protocol::kMaxAuditEntries;
  if (arguments.size() > 1) {
    const auto parsed = ParsePositive(arguments[1], protocol::kMaxAuditEntries);
    if (arguments.size() > 2 || !parsed.has_value()) {
      return UsageError("audit [count], count is at most " +
                        std::to_string(protocol::kMaxAuditEntries));
    }
    limit = *parsed;
  }
  const Result<std::vector<HistoryEntry>> entries =
      client->Audit(static_cast<std::uint16_t>(limit));
  if (!entries.ok()) return entries.error();

  std::printf("%-8s %-19s %-9s %-9s %12s %12s %12s\n", "TXID", "TIME", "TYPE",
              "SOURCE", "COUNTERPARTY", "DELTA", "BALANCE");
  for (const HistoryEntry& entry : entries.value()) PrintHistoryEntry(entry);
  return OkStatus();
}

Status Ping(client::BankClient* client) {
  const auto start = std::chrono::steady_clock::now();
  if (Status status = client->Heartbeat(); !status.ok()) return status;
  const std::chrono::duration<double, std::milli> elapsed =
      std::chrono::steady_clock::now() - start;
  std::printf("heartbeat OK in %.2f ms\n", elapsed.count());
  return OkStatus();
}

void PrintError(const Error& error) {
  std::fprintf(stderr, "error: %s: %s\n", ErrorCodeName(error.code),
               error.message.c_str());
}

enum class InputEvent { kLine, kIdle, kEnd };

// 從 stdin 讀取一行，超過 idle_limit 沒有輸入則回傳 kIdle。
// 不使用 std::getline：它會把後面幾行先讀進自己的 buffer，poll 就看不到了。
class LineReader {
 public:
  InputEvent Next(std::chrono::milliseconds idle_limit, std::string* line) {
    while (true) {
      const std::size_t newline = buffer_.find('\n');
      if (newline != std::string::npos) {
        *line = buffer_.substr(0, newline);
        buffer_.erase(0, newline + 1);
        return InputEvent::kLine;
      }

      pollfd entry{STDIN_FILENO, POLLIN, 0};
      const int ready = ::poll(&entry, 1, static_cast<int>(idle_limit.count()));
      if (ready == 0) return InputEvent::kIdle;
      if (ready < 0) {
        if (errno == EINTR) continue;
        return InputEvent::kEnd;
      }
      std::array<char, 1024> chunk;
      const ssize_t count = ::read(STDIN_FILENO, chunk.data(), chunk.size());
      if (count < 0 && errno == EINTR) continue;
      if (count <= 0) return InputEvent::kEnd;
      buffer_.append(chunk.data(), static_cast<std::size_t>(count));
    }
  }

 private:
  std::string buffer_;
};

}  // namespace

Status RunCommand(const Arguments& arguments, client::BankClient* client) {
  const std::string& name = arguments.front();
  if (name == "balance") return Balance(client);
  if (name == "deposit") return Deposit(arguments, client);
  if (name == "withdraw") return Withdraw(arguments, client);
  if (name == "transfer") return Transfer(arguments, client);
  if (name == "audit") return Audit(arguments, client);
  if (name == "ping") return Ping(client);
  return Error{ErrorCode::kInvalidArgument, "unknown command: " + name};
}

int RunShell(client::BankClient* client) {
  if (Status connected = client->Connect(); !connected.ok()) {
    PrintError(connected.error());
    return 1;
  }
  std::printf("Connected. Type 'help' for commands, 'quit' to leave.\n");

  LineReader reader;
  std::string line;
  while (true) {
    std::printf("bank> ");
    std::fflush(stdout);

    // 使用者沒有輸入時定期送出心跳，讓 server 不會因閒置而關閉連線；
    // 若 server 已重新啟動，也會在此時自動重連。
    InputEvent event;
    while ((event = reader.Next(client->heartbeat_interval(), &line)) ==
           InputEvent::kIdle) {
      if (Status alive = client->Heartbeat(); !alive.ok()) {
        PrintError(alive.error());
      }
    }
    if (event == InputEvent::kEnd) break;

    std::istringstream words(line);
    Arguments arguments;
    for (std::string word; words >> word;) arguments.push_back(word);
    if (arguments.empty()) continue;
    if (arguments[0] == "quit" || arguments[0] == "exit") break;
    if (arguments[0] == "help") {
      std::fputs(kCommandHelp, stdout);
      continue;
    }
    if (Status status = RunCommand(arguments, client); !status.ok()) {
      PrintError(status.error());
    }
  }
  std::printf("\n");
  return 0;
}

}  // namespace bank::cli
