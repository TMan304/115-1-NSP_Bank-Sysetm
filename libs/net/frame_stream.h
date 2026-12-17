// FrameStream：在一條連線上以「等待到完成或逾時」的方式收送 frame。
// 供一個 thread 只負責一條連線的 client 使用；server 使用 event loop，不用它。
#ifndef BANK_NET_FRAME_STREAM_H_
#define BANK_NET_FRAME_STREAM_H_

#include <cstdint>

#include "common/bytes.h"
#include "common/result.h"
#include "common/unique_fd.h"
#include "net/socket.h"
#include "protocol/frame.h"

namespace bank::net {

class FrameStream {
 public:
  FrameStream(UniqueFd fd, std::uint8_t xor_key)
      : fd_(std::move(fd)), decoder_(xor_key) {}

  // 任何一個函式回傳錯誤後，stream 的狀態都不再可靠，必須捨棄並重新連線。
  Status Send(const Bytes& encoded_frame, Deadline deadline);
  Result<protocol::Frame> Receive(Deadline deadline);

 private:
  UniqueFd fd_;
  protocol::FrameDecoder decoder_;
};

}  // namespace bank::net

#endif  // BANK_NET_FRAME_STREAM_H_
