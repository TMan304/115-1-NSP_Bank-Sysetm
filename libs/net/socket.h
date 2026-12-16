// TCP socket 封裝，支援 IPv4 與 IPv6。建立的 socket 一律為 nonblocking。
#ifndef BANK_NET_SOCKET_H_
#define BANK_NET_SOCKET_H_

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

#include "common/result.h"
#include "common/unique_fd.h"

namespace bank::net {

using Clock = std::chrono::steady_clock;
using Deadline = Clock::time_point;

Result<UniqueFd> Listen(const std::string& host, std::uint16_t port,
                        int backlog);

// 依序嘗試 host 解析出的每個位址，直到成功或超過 deadline。
// 名稱解析（getaddrinfo）本身不受 deadline 限制。
Result<UniqueFd> Connect(const std::string& host, std::uint16_t port,
                         Deadline deadline);

// 接受一條連線；目前沒有等待中的連線時，回傳 valid() 為 false 的 UniqueFd。
Result<UniqueFd> Accept(int listener);

enum class IoState {
  kProgress,    // 傳輸了至少 1 byte
  kWouldBlock,  // 現在無法讀寫，等 poll 通知
  kClosed,      // 對方已關閉連線
  kError,       // 連線已無法使用
};

struct IoResult {
  IoState state;
  std::size_t bytes = 0;
};

// 執行一次 nonblocking 讀寫，自動處理 EINTR，且不會產生 SIGPIPE。
IoResult ReadSome(int fd, std::uint8_t* buffer, std::size_t size);
IoResult WriteSome(int fd, const std::uint8_t* data, std::size_t size);

// 等待 fd 出現 events（POLLIN 或 POLLOUT），逾時回傳 kTimeout。
Status WaitFor(int fd, short events, Deadline deadline);

}  // namespace bank::net

#endif  // BANK_NET_SOCKET_H_
