// Master process：建立共用資源、監督 worker process，並負責 recovery 與關閉。
#ifndef BANK_SERVER_MASTER_H_
#define BANK_SERVER_MASTER_H_

#include <signal.h>
#include <sys/types.h>

#include <deque>
#include <memory>
#include <optional>
#include <vector>

#include "common/result.h"
#include "common/unique_fd.h"
#include "ledger/shared_region.h"
#include "ledger/storage.h"
#include "net/socket.h"
#include "server/server_config.h"

namespace bank::server {

class Master {
 public:
  explicit Master(ServerConfig config) : config_(std::move(config)) {}

  // 執行到收到 SIGTERM/SIGINT 為止。回傳值是 process 的 exit code。
  int Run();

 private:
  Status Start();

  // 建立新的 shared memory，並從 snapshot + WAL 還原帳本。
  Status BuildSharedState();
  Status SpawnWorkers();

  // Fail-stop recovery（ADR-0001）：停止所有 worker process 後重建狀態。
  Status RecoverFromCrash();
  bool CrashingTooOften();

  // 回收所有已結束的 worker process，回傳其中是否有不正常結束的。
  bool ReapWorkers();
  void KillAllWorkers();
  int Shutdown();
  void LogMetrics() const;

  ServerConfig config_;
  sigset_t signals_{};
  UniqueFd listener_;
  std::optional<ledger::Storage> storage_;
  std::optional<ledger::SharedRegion> region_;
  std::vector<pid_t> workers_;
  std::deque<net::Clock::time_point> recent_crashes_;
};

}  // namespace bank::server

#endif  // BANK_SERVER_MASTER_H_
