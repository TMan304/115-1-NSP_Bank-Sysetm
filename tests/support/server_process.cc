#include "support/server_process.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>

#include <cerrno>
#include <fstream>
#include <stdexcept>
#include <utility>

#include "common/unique_fd.h"
#include "net/socket.h"

extern char** environ;

namespace bank::testing {
namespace {

// 讓 kernel 分配一個目前沒有人使用的 port。
std::uint16_t FindFreePort() {
  const UniqueFd fd(::socket(AF_INET, SOCK_STREAM, 0));
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  socklen_t length = sizeof(address);
  auto* generic = reinterpret_cast<sockaddr*>(&address);
  if (::bind(fd.get(), generic, length) != 0 ||
      ::getsockname(fd.get(), generic, &length) != 0) {
    throw std::runtime_error("cannot find a free port");
  }
  return ntohs(address.sin_port);
}

pid_t Spawn(const std::vector<std::string>& arguments) {
  std::vector<char*> argv;
  for (const std::string& argument : arguments) {
    argv.push_back(const_cast<char*>(argument.c_str()));
  }
  argv.push_back(nullptr);
  pid_t pid = -1;
  if (::posix_spawn(&pid, argv[0], nullptr, nullptr, argv.data(), environ) !=
      0) {
    throw std::runtime_error("cannot start " + arguments[0]);
  }
  return pid;
}

int WaitForExit(pid_t pid) {
  int status = 0;
  while (::waitpid(pid, &status, 0) < 0) {
    if (errno != EINTR) throw std::runtime_error("waitpid failed");
  }
  return WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status);
}

}  // namespace

ServerProcess::ServerProcess(const std::string& data_directory,
                             std::vector<std::string> extra_arguments,
                             std::string host)
    : data_directory_(data_directory),
      extra_arguments_(std::move(extra_arguments)),
      host_(std::move(host)),
      port_(FindFreePort()) {
  Start();
}

ServerProcess::~ServerProcess() {
  if (pid_ > 0) {
    Signal(SIGKILL);
    Wait();
  }
}

void ServerProcess::Start() {
  std::vector<std::string> arguments = {BANK_SERVER_PATH,
                                        "--bind",
                                        host_,
                                        "--port",
                                        std::to_string(port_),
                                        "--data-dir",
                                        data_directory_,
                                        "--log-level",
                                        "warn"};
  arguments.insert(arguments.end(), extra_arguments_.begin(),
                   extra_arguments_.end());
  pid_ = Spawn(arguments);

  const bool ready = WaitUntil(
      [this] {
        return net::Connect(host_, port_,
                            net::Clock::now() + std::chrono::seconds(1))
            .ok();
      },
      std::chrono::seconds(15));
  if (!ready) throw std::runtime_error("server did not start listening");
}

void ServerProcess::Signal(int signal_number) const {
  ::kill(pid_, signal_number);
}

int ServerProcess::Wait() { return WaitForExit(std::exchange(pid_, -1)); }

std::vector<pid_t> ServerProcess::WorkerPids() const {
  const std::string pid = std::to_string(pid_);
  std::ifstream file("/proc/" + pid + "/task/" + pid + "/children");
  std::vector<pid_t> children;
  for (pid_t child; file >> child;) children.push_back(child);
  return children;
}

std::vector<pid_t> ServerProcess::WaitForWorkers(std::size_t count) const {
  WaitUntil([this, count] { return WorkerPids().size() == count; },
            std::chrono::seconds(5));
  return WorkerPids();
}

client::ClientOptions ServerProcess::OptionsFor(AccountId account) const {
  client::ClientOptions options;
  options.host = host_;
  options.port = port_;
  options.account_id = account;
  return options;
}

int RunProgram(const std::vector<std::string>& arguments) {
  return WaitForExit(Spawn(arguments));
}

}  // namespace bank::testing
