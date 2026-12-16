#include "net/socket.h"

#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>

#include <algorithm>
#include <cerrno>
#include <memory>

namespace bank::net {
namespace {

struct AddrInfoDeleter {
  void operator()(addrinfo* list) const { freeaddrinfo(list); }
};
using AddrInfoList = std::unique_ptr<addrinfo, AddrInfoDeleter>;

Result<AddrInfoList> Resolve(const std::string& host, std::uint16_t port,
                             int flags) {
  addrinfo hints{};
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_flags = flags | AI_NUMERICSERV;
  addrinfo* list = nullptr;
  const int rc =
      getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &list);
  if (rc != 0) {
    return Error{ErrorCode::kIo, "resolve " + host + ": " + gai_strerror(rc)};
  }
  return AddrInfoList(list);
}

UniqueFd OpenSocket(const addrinfo& address) {
  return UniqueFd(::socket(address.ai_family,
                           address.ai_socktype | SOCK_NONBLOCK | SOCK_CLOEXEC,
                           address.ai_protocol));
}

// 封包都很小，關閉 Nagle 演算法才不會為了湊滿一個 segment 而延後送出。
void DisableNagle(int fd) {
  const int on = 1;
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
}

Status ConnectTo(int fd, const addrinfo& address, Deadline deadline) {
  if (::connect(fd, address.ai_addr, address.ai_addrlen) == 0) {
    return OkStatus();
  }
  if (errno != EINPROGRESS) return ErrnoError("connect");

  // Nonblocking connect：可寫入代表有結果了，成功與否要看 SO_ERROR。
  if (Status ready = WaitFor(fd, POLLOUT, deadline); !ready.ok()) return ready;
  int socket_error = 0;
  socklen_t length = sizeof(socket_error);
  if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &socket_error, &length) != 0) {
    return ErrnoError("getsockopt");
  }
  if (socket_error != 0) {
    errno = socket_error;
    return ErrnoError("connect");
  }
  return OkStatus();
}

IoResult FromReturnValue(ssize_t count) {
  if (count > 0) {
    return {IoState::kProgress, static_cast<std::size_t>(count)};
  }
  if (count == 0) return {IoState::kClosed};
  if (errno == EAGAIN || errno == EWOULDBLOCK) return {IoState::kWouldBlock};
  return {IoState::kError};
}

}  // namespace

Result<UniqueFd> Listen(const std::string& host, std::uint16_t port,
                        int backlog) {
  Result<AddrInfoList> addresses = Resolve(host, port, AI_PASSIVE);
  if (!addresses.ok()) return addresses.error();

  Error last_error{ErrorCode::kIo, "no usable address for " + host};
  for (const addrinfo* address = addresses.value().get(); address != nullptr;
       address = address->ai_next) {
    UniqueFd fd = OpenSocket(*address);
    if (!fd.valid()) {
      last_error = ErrnoError("socket");
      continue;
    }
    // 讓 server 重新啟動時，不必等待舊連線的 TIME_WAIT 結束。
    const int on = 1;
    setsockopt(fd.get(), SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    if (::bind(fd.get(), address->ai_addr, address->ai_addrlen) == 0 &&
        ::listen(fd.get(), backlog) == 0) {
      return fd;
    }
    last_error = ErrnoError("listen on " + host + ":" + std::to_string(port));
  }
  return last_error;
}

Result<UniqueFd> Connect(const std::string& host, std::uint16_t port,
                         Deadline deadline) {
  Result<AddrInfoList> addresses = Resolve(host, port, 0);
  if (!addresses.ok()) return addresses.error();

  Error last_error{ErrorCode::kIo, "no usable address for " + host};
  for (const addrinfo* address = addresses.value().get(); address != nullptr;
       address = address->ai_next) {
    UniqueFd fd = OpenSocket(*address);
    if (!fd.valid()) {
      last_error = ErrnoError("socket");
      continue;
    }
    if (Status status = ConnectTo(fd.get(), *address, deadline); !status.ok()) {
      last_error = status.error();
      continue;
    }
    DisableNagle(fd.get());
    return fd;
  }
  return last_error;
}

Result<UniqueFd> Accept(int listener) {
  UniqueFd fd(
      ::accept4(listener, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC));
  if (fd.valid()) {
    DisableNagle(fd.get());
    return fd;
  }
  // 連線被其他 worker process 取走，或 client 已先放棄，都不是錯誤。
  if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ||
      errno == ECONNABORTED) {
    return UniqueFd();
  }
  return ErrnoError("accept");
}

IoResult ReadSome(int fd, std::uint8_t* buffer, std::size_t size) {
  ssize_t count;
  do {
    count = ::recv(fd, buffer, size, 0);
  } while (count < 0 && errno == EINTR);
  return FromReturnValue(count);
}

IoResult WriteSome(int fd, const std::uint8_t* data, std::size_t size) {
  ssize_t count;
  do {
    count = ::send(fd, data, size, MSG_NOSIGNAL);
  } while (count < 0 && errno == EINTR);
  return FromReturnValue(count);
}

Status WaitFor(int fd, short events, Deadline deadline) {
  while (true) {
    const auto remaining =
        std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now());
    const int timeout_ms = static_cast<int>(
        std::clamp<std::int64_t>(remaining.count(), 0, 3600 * 1000));
    pollfd entry{fd, events, 0};
    const int rc = ::poll(&entry, 1, timeout_ms);
    // POLLERR 與 POLLHUP 也視為就緒，由接下來的讀寫取得實際結果。
    if (rc > 0) return OkStatus();
    if (rc == 0) return Error{ErrorCode::kTimeout, "timed out"};
    if (errno != EINTR) return ErrnoError("poll");
  }
}

}  // namespace bank::net
