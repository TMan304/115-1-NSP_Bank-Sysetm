// 在測試中啟動、控制並清理真正的 bank-server process。
#ifndef BANK_TESTS_SUPPORT_SERVER_PROCESS_H_
#define BANK_TESTS_SUPPORT_SERVER_PROCESS_H_

#include <sys/types.h>

#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include "client/bank_client.h"
#include "common/types.h"

namespace bank::testing {

class ServerProcess {
 public:
  // 啟動 server 並等到它開始接受連線。
  ServerProcess(const std::string& data_directory,
                std::vector<std::string> extra_arguments = {},
                std::string host = "127.0.0.1");
  // 若仍在執行，以 SIGKILL 結束。
  ~ServerProcess();

  ServerProcess(const ServerProcess&) = delete;
  ServerProcess& operator=(const ServerProcess&) = delete;

  std::uint16_t port() const { return port_; }
  pid_t pid() const { return pid_; }
  std::vector<pid_t> WorkerPids() const;
  // Server 開始 listen 時 worker process 可能還沒全部 fork 完，需要等待。
  std::vector<pid_t> WaitForWorkers(std::size_t count) const;

  void Start();
  void Signal(int signal_number) const;
  // 等待 process 結束並回傳 exit code；被 signal 結束時回傳負的 signal 編號。
  int Wait();

  client::ClientOptions OptionsFor(AccountId account) const;

 private:
  std::string data_directory_;
  std::vector<std::string> extra_arguments_;
  std::string host_;
  std::uint16_t port_;
  pid_t pid_ = -1;
};

// 執行外部程式並回傳 exit code。
int RunProgram(const std::vector<std::string>& arguments);

// 反覆檢查 condition，直到成立或逾時。
template <typename Condition>
bool WaitUntil(Condition condition, std::chrono::milliseconds timeout) {
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (!condition()) {
    if (std::chrono::steady_clock::now() >= deadline) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return true;
}

}  // namespace bank::testing

#endif  // BANK_TESTS_SUPPORT_SERVER_PROCESS_H_
