// Connection：worker process 中一條 client 連線的狀態。
// 全部使用 nonblocking I/O，任何操作都不會讓 event loop 停下來等待。
#ifndef BANK_SERVER_CONNECTION_H_
#define BANK_SERVER_CONNECTION_H_

#include <cstddef>
#include <cstdint>
#include <optional>

#include "common/bytes.h"
#include "common/unique_fd.h"
#include "ledger/shared_region.h"
#include "net/socket.h"
#include "protocol/frame.h"
#include "server/request_handler.h"
#include "server/server_config.h"

namespace bank::server {

// 尚未送出的回應超過此大小時，停止讀取並暫停處理請求（backpressure），
// 避免只送請求、不收回應的 client 耗盡 server 的記憶體。
constexpr std::size_t kMaxPendingOutputBytes = 256 * 1024;

class Connection {
 public:
  // config、handler 與 metrics 必須活得比 connection 久。
  Connection(UniqueFd fd, const ServerConfig* config, RequestHandler* handler,
             ledger::Metrics* metrics, std::size_t worker_index,
             net::Clock::time_point now);

  int fd() const { return fd_.get(); }
  // 目前應該交給 poll 監看的事件。
  short PollEvents() const;
  // 連線已結束，event loop 應該移除它。
  bool finished() const { return finished_; }

  // poll 回報就緒後呼叫：讀取、處理請求、寫出回應。
  void OnReady(net::Clock::time_point now);

  // 檢查是否逾時，逾時的連線會變成 finished。
  void CheckTimeouts(net::Clock::time_point now);

  // Graceful shutdown：處理已經送達的請求，送完回應後關閉。
  void BeginDrain(net::Clock::time_point now);

 private:
  std::size_t pending_output() const { return output_.size() - output_sent_; }
  bool paused() const { return pending_output() >= kMaxPendingOutputBytes; }

  void Read(net::Clock::time_point now);
  void ProcessFrames(net::Clock::time_point now);
  void Flush(net::Clock::time_point now);
  void Queue(const Bytes& encoded_frame, net::Clock::time_point now);

  UniqueFd fd_;
  const ServerConfig* config_;
  RequestHandler* handler_;
  ledger::Metrics* metrics_;
  std::size_t worker_index_;

  Session session_;
  protocol::FrameDecoder decoder_;
  Bytes output_;
  std::size_t output_sent_ = 0;  // output_ 開頭已送出的 bytes 數

  bool finished_ = false;
  bool close_after_flush_ = false;

  net::Clock::time_point connected_at_;
  net::Clock::time_point last_received_at_;
  net::Clock::time_point last_write_progress_at_;
  // 目前這個不完整的 frame 是何時開始接收的。
  std::optional<net::Clock::time_point> partial_frame_since_;
};

}  // namespace bank::server

#endif  // BANK_SERVER_CONNECTION_H_
