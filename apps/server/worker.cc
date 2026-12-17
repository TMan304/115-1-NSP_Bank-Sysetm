#include "server/worker.h"

#include <poll.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/signalfd.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <memory>
#include <vector>

#include "common/log.h"
#include "common/unique_fd.h"
#include "ledger/failpoint.h"
#include "ledger/transaction_engine.h"
#include "net/socket.h"
#include "server/connection.h"
#include "server/request_handler.h"

namespace bank::server {
namespace {

using net::Clock;

class Worker {
 public:
  Worker(const ServerConfig& config, std::size_t worker_index, int listener,
         ledger::SharedData* data, const ledger::Storage& storage)
      : config_(config),
        worker_index_(worker_index),
        listener_(listener),
        metrics_(&data->metrics),
        engine_(data, &storage, config.snapshot_interval),
        handler_(&config_, &engine_) {}

  int Run();

 private:
  bool OpenSignalFd();
  int PollTimeoutMs() const;
  void AcceptOne();
  void BeginDrain();
  void RemoveFinishedConnections();

  const ServerConfig& config_;
  std::size_t worker_index_;
  int listener_;
  ledger::Metrics* metrics_;
  ledger::TransactionEngine engine_;
  RequestHandler handler_;

  UniqueFd signal_fd_;
  std::vector<std::unique_ptr<Connection>> connections_;
  bool draining_ = false;
};

bool Worker::OpenSignalFd() {
  // Master process 在 fork 前已封鎖這些 signal。改用 signalfd 接收 SIGTERM，
  // 就能和 socket 一樣由 poll 通知，不需要撰寫 signal handler。
  sigset_t signals;
  sigemptyset(&signals);
  sigaddset(&signals, SIGTERM);
  signal_fd_ = UniqueFd(::signalfd(-1, &signals, SFD_NONBLOCK | SFD_CLOEXEC));
  return signal_fd_.valid();
}

int Worker::Run() {
  if (!OpenSignalFd()) {
    BANK_LOG_ERROR("%s", ErrnoError("signalfd").message.c_str());
    return 1;
  }

  std::vector<pollfd> entries;
  while (!draining_ || !connections_.empty()) {
    // entries[0] 是 signal，entries[1] 是 listener，其餘依序對應 connections_。
    // 連線數達到上限或正在關閉時，以 fd = -1 讓 poll 忽略 listener。
    const bool accepting =
        !draining_ && connections_.size() < config_.max_connections_per_worker;
    entries.clear();
    entries.push_back({signal_fd_.get(), POLLIN, 0});
    entries.push_back({accepting ? listener_ : -1, POLLIN, 0});
    for (const auto& connection : connections_) {
      entries.push_back({connection->fd(), connection->PollEvents(), 0});
    }

    if (::poll(entries.data(), entries.size(), PollTimeoutMs()) < 0 &&
        errno != EINTR) {
      BANK_LOG_ERROR("%s", ErrnoError("poll").message.c_str());
      return 1;
    }

    const Clock::time_point now = Clock::now();
    for (std::size_t i = 0; i < connections_.size(); ++i) {
      if (entries[i + 2].revents != 0) connections_[i]->OnReady(now);
      connections_[i]->CheckTimeouts(now);
    }
    // 先處理完既有連線才修改 connections_，上面的索引對應才不會錯位。
    if (entries[1].revents != 0) AcceptOne();
    if (entries[0].revents != 0 && !draining_) BeginDrain();
    RemoveFinishedConnections();
  }
  return 0;
}

int Worker::PollTimeoutMs() const {
  if (connections_.empty()) return -1;  // 沒有需要檢查逾時的連線
  const auto shortest = std::min(config_.idle_timeout, config_.request_timeout);
  return static_cast<int>(
      std::clamp<std::int64_t>(shortest.count() / 4, 20, 1000));
}

void Worker::AcceptOne() {
  // 每輪只接受一條，讓其他 worker process 也有機會取得連線，負載較平均。
  Result<UniqueFd> accepted = net::Accept(listener_);
  if (!accepted.ok()) {
    BANK_LOG_WARN("%s", accepted.error().message.c_str());
    return;
  }
  if (!accepted.value().valid()) return;
  metrics_->connections_accepted.fetch_add(1);
  connections_.push_back(std::make_unique<Connection>(
      std::move(accepted).value(), &config_, &handler_, metrics_, worker_index_,
      Clock::now()));
}

void Worker::BeginDrain() {
  BANK_LOG_DEBUG("worker %zu draining %zu connections", worker_index_,
                 connections_.size());
  draining_ = true;
  const Clock::time_point now = Clock::now();
  for (const auto& connection : connections_) connection->BeginDrain(now);
}

void Worker::RemoveFinishedConnections() {
  connections_.erase(std::remove_if(connections_.begin(), connections_.end(),
                                    [](const auto& connection) {
                                      return connection->finished();
                                    }),
                     connections_.end());
}

}  // namespace

int RunWorker(const ServerConfig& config, std::size_t worker_index,
              pid_t master_pid, int listener, ledger::SharedData* data,
              const ledger::Storage& storage) {
  // Master process 若意外死亡，kernel 會一併終止 worker process，
  // 避免沒有人監督的 worker 繼續修改資料。
  ::prctl(PR_SET_PDEATHSIG, SIGKILL);
  // Master 可能在 prctl 生效之前就已經死亡，需要再確認一次。
  if (::getppid() != master_pid) return 1;

  ledger::ArmFailpoint(config.failpoint);
  return Worker(config, worker_index, listener, data, storage).Run();
}

}  // namespace bank::server
