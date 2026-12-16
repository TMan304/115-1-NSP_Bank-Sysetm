// Worker process 的進入點。
#ifndef BANK_SERVER_WORKER_H_
#define BANK_SERVER_WORKER_H_

#include <sys/types.h>

#include <cstddef>

#include "ledger/shared_region.h"
#include "ledger/storage.h"
#include "server/server_config.h"

namespace bank::server {

// 在 fork 出來的 child process 中執行 event loop，直到收到 SIGTERM。
// 回傳值是 process 的 exit code，0 代表正常結束。
int RunWorker(const ServerConfig& config, std::size_t worker_index,
              pid_t master_pid, int listener, ledger::SharedData* data,
              const ledger::Storage& storage);

}  // namespace bank::server

#endif  // BANK_SERVER_WORKER_H_
