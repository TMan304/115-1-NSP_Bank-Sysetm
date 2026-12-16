#include "net/frame_stream.h"

#include <poll.h>

#include <array>
#include <optional>

namespace bank::net {

Status FrameStream::Send(const Bytes& encoded_frame, Deadline deadline) {
  std::size_t sent = 0;
  while (sent < encoded_frame.size()) {
    const IoResult io = WriteSome(fd_.get(), encoded_frame.data() + sent,
                                  encoded_frame.size() - sent);
    switch (io.state) {
      case IoState::kProgress: sent += io.bytes; break;
      case IoState::kWouldBlock:
        if (Status ready = WaitFor(fd_.get(), POLLOUT, deadline); !ready.ok()) {
          return ready;
        }
        break;
      case IoState::kClosed:
      case IoState::kError:
        return Error{ErrorCode::kConnectionClosed, "connection lost on send"};
    }
  }
  return OkStatus();
}

Result<protocol::Frame> FrameStream::Receive(Deadline deadline) {
  while (true) {
    Result<std::optional<protocol::Frame>> next = decoder_.Next();
    if (!next.ok()) return next.error();
    if (next.value().has_value()) return *std::move(next).value();

    std::array<std::uint8_t, 4096> buffer;
    const IoResult io = ReadSome(fd_.get(), buffer.data(), buffer.size());
    switch (io.state) {
      case IoState::kProgress: decoder_.Append(buffer.data(), io.bytes); break;
      case IoState::kWouldBlock:
        if (Status ready = WaitFor(fd_.get(), POLLIN, deadline); !ready.ok()) {
          return ready.error();
        }
        break;
      case IoState::kClosed:
      case IoState::kError:
        return Error{ErrorCode::kConnectionClosed,
                     "connection lost on receive"};
    }
  }
}

}  // namespace bank::net
