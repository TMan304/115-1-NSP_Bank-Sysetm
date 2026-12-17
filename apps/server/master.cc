#include "server/master.h"

#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <string>
#include <utility>

#include "common/log.h"
#include "server/worker.h"

namespace bank::server {
namespace {

// 短時間內反覆 recovery 代表問題不是重建狀態能解決的，應該停止服務，
// 交給外部 supervisor（例如 Docker restart policy）處理。
constexpr std::size_t kMaxCrashesInWindow = 5;
constexpr std::chrono::seconds kCrashWindow{10};

std::string DescribeExit(int status) {
  if (WIFSIGNALED(status)) {
    return "killed by signal " + std::to_string(WTERMSIG(status));
  }
  return "exited with code " + std::to_string(WEXITSTATUS(status));
}

// 累計的統計數字在 recovery 後繼續沿用，不從 0 開始。
void CopyMetrics(const ledger::Metrics& from, ledger::Metrics* to) {
  to->connections_accepted = from.connections_accepted.load();
  to->requests_total = from.requests_total.load();
  to->transactions_committed = from.transactions_committed.load();
  to->duplicate_requests = from.duplicate_requests.load();
  for (std::size_t i = 0; i < ledger::kMaxWorkers; ++i) {
    to->worker_requests[i] = from.worker_requests[i].load();
  }
}

}  // namespace

int Master::Run() {
  if (Status started = Start(); !started.ok()) {
    BANK_LOG_ERROR("cannot start: %s", started.error().message.c_str());
    KillAllWorkers();
    return 1;
  }

  while (true) {
    // 這些 signal 都已封鎖，只會在這裡依序取出，因此不會有 signal handler
    // 打斷其他程式碼所造成的 race condition。
    const int signal_number = ::sigwaitinfo(&signals_, nullptr);
    if (signal_number == SIGTERM || signal_number == SIGINT) {
      BANK_LOG_INFO("received %s, shutting down",
                    signal_number == SIGTERM ? "SIGTERM" : "SIGINT");
      return Shutdown();
    }
    if (signal_number != SIGCHLD) continue;

    // 沒有要求關閉，所以任何 worker process 結束都是非預期的。
    const std::size_t before = workers_.size();
    ReapWorkers();
    if (workers_.size() == before) continue;
    if (Status recovered = RecoverFromCrash(); !recovered.ok()) {
      BANK_LOG_ERROR("recovery failed: %s", recovered.error().message.c_str());
      KillAllWorkers();
      return 1;
    }
  }
}

Status Master::Start() {
  // 必須在 fork 之前封鎖，worker process 才會繼承相同的設定，
  // 而且不會漏掉任何一個 SIGCHLD。
  sigemptyset(&signals_);
  sigaddset(&signals_, SIGTERM);
  sigaddset(&signals_, SIGINT);
  sigaddset(&signals_, SIGCHLD);
  if (::sigprocmask(SIG_BLOCK, &signals_, nullptr) != 0) {
    return ErrnoError("sigprocmask");
  }
  ::signal(SIGPIPE, SIG_IGN);

  Result<ledger::Storage> storage =
      ledger::Storage::Open(config_.data_directory);
  if (!storage.ok()) return storage.error();
  storage_.emplace(std::move(storage).value());
  if (Status built = BuildSharedState(); !built.ok()) return built;

  // Recovery 完成後才開始 listen，client 不會連上尚未就緒的 server。
  Result<UniqueFd> listener =
      net::Listen(config_.bind_address, config_.port, SOMAXCONN);
  if (!listener.ok()) return listener.error();
  listener_ = std::move(listener).value();

  if (Status spawned = SpawnWorkers(); !spawned.ok()) return spawned;
  BANK_LOG_INFO("listening on %s:%u with %zu workers",
                config_.bind_address.c_str(), config_.port, workers_.size());
  return OkStatus();
}

Status Master::BuildSharedState() {
  Result<ledger::SharedRegion> region = ledger::SharedRegion::Create();
  if (!region.ok()) return region.error();
  if (Status recovered =
          storage_->Recover(config_.account_count, config_.initial_balance,
                            &region.value()->ledger);
      !recovered.ok()) {
    return recovered;
  }
  if (region_.has_value()) {
    CopyMetrics((*region_)->metrics, &region.value()->metrics);
  }
  region_.emplace(std::move(region).value());
  return OkStatus();
}

Status Master::SpawnWorkers() {
  const pid_t master_pid = ::getpid();
  for (std::size_t index = 0; index < config_.worker_count; ++index) {
    const pid_t pid = ::fork();
    if (pid < 0) return ErrnoError("fork");
    if (pid == 0) {
      // 使用 _exit：child process 不應執行屬於 master process 的清理工作。
      ::_exit(RunWorker(config_, index, master_pid, listener_.get(),
                        region_->get(), *storage_));
    }
    workers_.push_back(pid);
  }
  return OkStatus();
}

Status Master::RecoverFromCrash() {
  if (CrashingTooOften()) {
    return Error{ErrorCode::kIo, "workers keep crashing, giving up"};
  }
  BANK_LOG_WARN("starting fail-stop recovery");
  // listener 保持開啟：這段期間的新連線會留在 backlog 等待，不會被拒絕。
  KillAllWorkers();
  // Failpoint 只觸發一次，否則 client 重送時又會讓 worker process 死亡。
  config_.failpoint = ledger::Failpoint::kNone;

  if (Status built = BuildSharedState(); !built.ok()) return built;
  if (Status spawned = SpawnWorkers(); !spawned.ok()) return spawned;
  BANK_LOG_INFO("recovery complete, %zu workers running", workers_.size());
  return OkStatus();
}

bool Master::CrashingTooOften() {
  const net::Clock::time_point now = net::Clock::now();
  recent_crashes_.push_back(now);
  while (now - recent_crashes_.front() > kCrashWindow) {
    recent_crashes_.pop_front();
  }
  return recent_crashes_.size() > kMaxCrashesInWindow;
}

bool Master::ReapWorkers() {
  // 多個 SIGCHLD 可能合併成一個，因此要一直回收到沒有為止。
  bool any_abnormal = false;
  while (true) {
    int status = 0;
    const pid_t pid = ::waitpid(-1, &status, WNOHANG);
    if (pid <= 0) return any_abnormal;

    workers_.erase(std::remove(workers_.begin(), workers_.end(), pid),
                   workers_.end());
    const bool normal = WIFEXITED(status) && WEXITSTATUS(status) == 0;
    if (!normal) {
      any_abnormal = true;
      BANK_LOG_WARN("worker pid=%d %s", static_cast<int>(pid),
                    DescribeExit(status).c_str());
    }
  }
}

void Master::KillAllWorkers() {
  // 直接使用 SIGKILL 是安全的：已回覆的交易都在 WAL 中，
  // 進行到一半的交易會由 recovery 決定結果。
  for (const pid_t pid : workers_) ::kill(pid, SIGKILL);
  for (const pid_t pid : workers_) {
    while (::waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {
    }
  }
  workers_.clear();
}

int Master::Shutdown() {
  listener_.Reset();
  for (const pid_t pid : workers_) ::kill(pid, SIGTERM);

  bool clean = true;
  const net::Deadline deadline = net::Clock::now() + config_.shutdown_timeout;
  while (!workers_.empty()) {
    const auto remaining = deadline - net::Clock::now();
    if (remaining <= net::Clock::duration::zero()) {
      BANK_LOG_WARN("shutdown timed out, killing %zu workers", workers_.size());
      KillAllWorkers();
      clean = false;
      break;
    }
    const auto seconds =
        std::chrono::duration_cast<std::chrono::seconds>(remaining);
    timespec timeout{};
    timeout.tv_sec = seconds.count();
    timeout.tv_nsec = std::chrono::duration_cast<std::chrono::nanoseconds>(
                          remaining - seconds)
                          .count();
    ::sigtimedwait(&signals_, nullptr, &timeout);
    if (ReapWorkers()) clean = false;
  }

  LogMetrics();
  if (clean) {
    if (Status saved = storage_->Checkpoint(region_->get()->ledger);
        !saved.ok()) {
      BANK_LOG_ERROR("final checkpoint failed: %s",
                     saved.error().message.c_str());
    }
  } else {
    // Worker process 可能在交易途中死亡，shared memory 不可信。
    // 略過 checkpoint，下次啟動時由 snapshot + WAL 還原。
    BANK_LOG_WARN("skipping final checkpoint, next start will replay the WAL");
  }
  BANK_LOG_INFO("shutdown complete");
  return 0;
}

void Master::LogMetrics() const {
  const ledger::Metrics& metrics = region_->get()->metrics;
  const auto load = [](const std::atomic<std::uint64_t>& value) {
    return static_cast<unsigned long long>(value.load());
  };
  BANK_LOG_INFO(
      "served %llu requests on %llu connections: %llu transactions, "
      "%llu duplicates",
      load(metrics.requests_total), load(metrics.connections_accepted),
      load(metrics.transactions_committed), load(metrics.duplicate_requests));
  for (std::size_t i = 0; i < config_.worker_count; ++i) {
    BANK_LOG_INFO("  worker %zu handled %llu requests", i,
                  load(metrics.worker_requests[i]));
  }
}

}  // namespace bank::server
