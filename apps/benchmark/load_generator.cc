#include "load_generator.h"

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <thread>

#include "timeline.h"

namespace bank::benchmark {
namespace {

using Clock = std::chrono::steady_clock;

constexpr std::size_t kMaxErrorSamples = 5;
constexpr Money kMaxAmount = 100;

// 讓所有 thread 等到每條連線都建立好才同時開始，確保真的有 N 條並行連線，
// 也避免把建立連線的時間計入 latency。
class StartGate {
 public:
  explicit StartGate(std::size_t expected) : waiting_for_(expected) {}

  // Client thread 呼叫：回報準備完成，然後等待開始。
  // 回傳 false 代表有 client 連線失敗，測試取消。
  bool ArriveAndWait(bool ready) {
    std::unique_lock<std::mutex> lock(mutex_);
    all_ready_ = all_ready_ && ready;
    if (--waiting_for_ == 0) arrived_.notify_one();
    opened_.wait(lock, [this] { return open_; });
    return all_ready_;
  }

  // Main thread 呼叫：等所有 client 到齊後放行。回傳是否全部準備完成。
  bool OpenWhenAllArrived() {
    std::unique_lock<std::mutex> lock(mutex_);
    arrived_.wait(lock, [this] { return waiting_for_ == 0; });
    open_ = true;
    opened_.notify_all();
    return all_ready_;
  }

 private:
  std::mutex mutex_;
  std::condition_variable arrived_;
  std::condition_variable opened_;
  std::size_t waiting_for_;
  bool all_ready_ = true;
  bool open_ = false;
};

// 每個 thread 只寫入自己的統計，結束後才合併，執行期間不需要 lock。
struct ThreadStats {
  std::array<std::vector<std::int64_t>, kOperationCount> latencies_ns;
  std::uint64_t rejected = 0;
  std::uint64_t errors = 0;
  std::uint64_t retries = 0;
  Money net_deposit = 0;  // 成功的儲值減去成功的提款
  std::vector<std::string> error_samples;
};

class LoadThread {
 public:
  LoadThread(const LoadOptions& options, std::size_t index)
      : options_(options),
        account_(static_cast<AccountId>(index % options.account_count + 1)),
        client_(ConnectionFor(options, account_)),
        // 固定 seed：相同參數會產生相同的請求序列，結果才能互相比較。
        random_(index) {}

  void Run(StartGate* gate) {
    const Status connected = client_.Connect();
    if (!connected.ok()) RecordError(connected.error());
    if (!gate->ArriveAndWait(connected.ok())) return;

    const Clock::time_point deadline = Clock::now() + options_.duration;
    for (std::uint64_t count = 0; ShouldContinue(count, deadline); ++count) {
      RunOne(PickOperation());
    }
    stats_.retries = client_.retry_count();
  }

  const ThreadStats& stats() const { return stats_; }
  LiveProgress* progress() { return &progress_; }

 private:
  static client::ClientOptions ConnectionFor(const LoadOptions& options,
                                             AccountId account) {
    client::ClientOptions connection = options.connection;
    connection.account_id = account;
    return connection;
  }

  bool ShouldContinue(std::uint64_t count, Clock::time_point deadline) const {
    if (options_.requests_per_client > 0) {
      return count < options_.requests_per_client;
    }
    return Clock::now() < deadline;
  }

  std::int64_t RandomBetween(std::int64_t low, std::int64_t high) {
    return std::uniform_int_distribution<std::int64_t>(low, high)(random_);
  }

  Operation PickOperation() {
    if (options_.workload == Workload::kRead) return Operation::kBalance;
    if (options_.workload == Workload::kWrite) return Operation::kTransfer;
    const std::int64_t roll = RandomBetween(0, 99);
    if (roll < 50) return Operation::kBalance;
    if (roll < 70) return Operation::kDeposit;
    if (roll < 80) return Operation::kWithdraw;
    return Operation::kTransfer;
  }

  // 隨機選擇自己以外的參與帳戶。
  AccountId PickReceiver() {
    const auto offset =
        static_cast<AccountId>(RandomBetween(1, options_.account_count - 1));
    return (account_ - 1 + offset) % options_.account_count + 1;
  }

  void RunOne(Operation operation) {
    const Money amount = RandomBetween(1, kMaxAmount);
    const AccountId receiver =
        operation == Operation::kTransfer ? PickReceiver() : kNoAccount;

    const Clock::time_point start = Clock::now();
    const std::optional<Error> error = Send(operation, amount, receiver);
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
        Clock::now() - start);
    progress_.retries.store(client_.retry_count(), std::memory_order_relaxed);

    // 業務拒絕也是 server 正常處理完的請求，因此同樣計入 latency。
    if (error.has_value() && error->code != ErrorCode::kInsufficientFunds) {
      RecordError(*error);
      return;
    }
    stats_.latencies_ns[static_cast<std::size_t>(operation)].push_back(
        elapsed.count());
    progress_.RecordCompleted(elapsed.count());
    if (error.has_value()) {
      ++stats_.rejected;
    } else if (operation == Operation::kDeposit) {
      stats_.net_deposit += amount;
    } else if (operation == Operation::kWithdraw) {
      stats_.net_deposit -= amount;
    }
  }

  std::optional<Error> Send(Operation operation, Money amount,
                            AccountId receiver) {
    const auto error_of = [](const auto& result) -> std::optional<Error> {
      if (result.ok()) return std::nullopt;
      return result.error();
    };
    switch (operation) {
      case Operation::kBalance: return error_of(client_.Balance());
      case Operation::kDeposit:
        return error_of(client_.Deposit(amount, FundSource::kCash));
      case Operation::kWithdraw: return error_of(client_.Withdraw(amount));
      case Operation::kTransfer:
        return error_of(client_.Transfer(receiver, amount));
    }
    return std::nullopt;
  }

  void RecordError(const Error& error) {
    ++stats_.errors;
    progress_.errors.fetch_add(1, std::memory_order_relaxed);
    if (stats_.error_samples.size() < kMaxErrorSamples) {
      stats_.error_samples.push_back(std::string(ErrorCodeName(error.code)) +
                                     ": " + error.message);
    }
  }

  const LoadOptions& options_;
  AccountId account_;
  client::BankClient client_;
  std::mt19937_64 random_;
  ThreadStats stats_;
  LiveProgress progress_;
};

// 逐一登入每個參與帳戶並加總餘額。
Result<Money> SumBalances(const LoadOptions& options) {
  Money total = 0;
  for (AccountId account = 1; account <= options.account_count; ++account) {
    client::ClientOptions connection = options.connection;
    connection.account_id = account;
    const Result<Money> balance = client::BankClient(connection).Balance();
    if (!balance.ok()) {
      return Error{balance.error().code, "account " + std::to_string(account) +
                                             ": " + balance.error().message};
    }
    total += balance.value();
  }
  return total;
}

void Merge(const ThreadStats& stats, LoadReport* report) {
  for (std::size_t i = 0; i < kOperationCount; ++i) {
    report->latencies_ns[i].insert(report->latencies_ns[i].end(),
                                   stats.latencies_ns[i].begin(),
                                   stats.latencies_ns[i].end());
  }
  report->rejected += stats.rejected;
  report->errors += stats.errors;
  report->retries += stats.retries;
  report->expected_total += stats.net_deposit;
  for (const std::string& sample : stats.error_samples) {
    if (report->error_samples.size() >= kMaxErrorSamples) break;
    report->error_samples.push_back(sample);
  }
}

}  // namespace

const char* OperationName(Operation operation) {
  switch (operation) {
    case Operation::kBalance: return "balance";
    case Operation::kDeposit: return "deposit";
    case Operation::kWithdraw: return "withdraw";
    case Operation::kTransfer: return "transfer";
  }
  return "unknown";
}

Result<Workload> ParseWorkload(const std::string& name) {
  if (name == "mixed") return Workload::kMixed;
  if (name == "read") return Workload::kRead;
  if (name == "write") return Workload::kWrite;
  return Error{ErrorCode::kInvalidArgument,
               "workload must be mixed, read or write"};
}

Result<LoadReport> RunLoad(const LoadOptions& options) {
  const Result<Money> total_before = SumBalances(options);
  if (!total_before.ok()) return total_before.error();

  std::vector<std::unique_ptr<LoadThread>> clients;
  for (std::size_t i = 0; i < options.client_count; ++i) {
    clients.push_back(std::make_unique<LoadThread>(options, i));
  }

  std::unique_ptr<Timeline> timeline;
  if (!options.timeline_path.empty()) {
    std::vector<LiveProgress*> progress;
    for (const auto& client : clients) progress.push_back(client->progress());
    auto opened = Timeline::Open(options.timeline_path,
                                 options.timeline_interval, progress);
    if (!opened.ok()) return opened.error();
    timeline = std::move(opened).value();
  }

  StartGate gate(options.client_count);
  std::vector<std::thread> threads;
  for (const auto& client : clients) {
    threads.emplace_back([&gate, &client] { client->Run(&gate); });
  }
  const bool all_connected = gate.OpenWhenAllArrived();
  const Clock::time_point start = Clock::now();
  if (timeline != nullptr) timeline->Start();
  for (std::thread& thread : threads) thread.join();
  if (timeline != nullptr) timeline->Stop();

  LoadReport report;
  report.elapsed = Clock::now() - start;
  report.expected_total = total_before.value();
  for (const auto& client : clients) Merge(client->stats(), &report);
  if (!all_connected) {
    return Error{ErrorCode::kIo, "not all clients could connect: " +
                                     (report.error_samples.empty()
                                          ? std::string("unknown reason")
                                          : report.error_samples.front())};
  }

  const Result<Money> total_after = SumBalances(options);
  if (!total_after.ok()) return total_after.error();
  report.actual_total = total_after.value();
  return report;
}

}  // namespace bank::benchmark
