#include "server/connection.h"

#include <poll.h>

#include <array>
#include <utility>

#include "common/log.h"

namespace bank::server {

Connection::Connection(UniqueFd fd, const ServerConfig* config,
                       RequestHandler* handler, ledger::Metrics* metrics,
                       std::size_t worker_index, net::Clock::time_point now)
    : fd_(std::move(fd)),
      config_(config),
      handler_(handler),
      metrics_(metrics),
      worker_index_(worker_index),
      decoder_(config->xor_key),
      connected_at_(now),
      last_received_at_(now),
      last_write_progress_at_(now) {}

short Connection::PollEvents() const {
  short events = 0;
  if (!close_after_flush_ && !paused()) events |= POLLIN;
  if (pending_output() > 0) events |= POLLOUT;
  return events;
}

void Connection::OnReady(net::Clock::time_point now) {
  // 先寫出舊的回應以騰出空間，再讀取與處理，最後立即送出新的回應。
  Flush(now);
  if (!finished_ && !close_after_flush_ && !paused()) Read(now);

  // ProcessFrames 可能因回應過多而暫停。若 Flush 隨即送完，就不會再有 POLLOUT，
  // 而留在 decoder 的請求也不會觸發 POLLIN，所以必須在這裡繼續處理。
  // 每次最多讀取一個 buffer，因此重複的次數有上限。
  bool resumed = true;
  while (!finished_ && resumed) {
    ProcessFrames(now);
    const bool was_paused = paused();
    Flush(now);
    resumed = was_paused && !paused();
  }
}

void Connection::CheckTimeouts(net::Clock::time_point now) {
  const char* reason = nullptr;
  if (pending_output() > 0) {
    // Client 不收回應。此時可能已因 backpressure 停止讀取，不檢查其他逾時。
    if (now - last_write_progress_at_ > config_->request_timeout) {
      reason = "write stalled";
    }
  } else if (!session_.logged_in &&
             now - connected_at_ > config_->request_timeout) {
    reason = "login timeout";
  } else if (partial_frame_since_.has_value() &&
             now - *partial_frame_since_ > config_->request_timeout) {
    reason = "incomplete frame";
  } else if (now - last_received_at_ > config_->idle_timeout) {
    reason = "idle";
  }

  if (reason != nullptr) {
    BANK_LOG_INFO("closing connection fd=%d: %s", fd_.get(), reason);
    finished_ = true;
  }
}

void Connection::BeginDrain(net::Clock::time_point now) {
  OnReady(now);
  close_after_flush_ = true;
  if (pending_output() == 0) finished_ = true;
}

void Connection::Read(net::Clock::time_point now) {
  // 每次就緒只讀一次，避免單一忙碌的連線占用整個 event loop。
  std::array<std::uint8_t, 16 * 1024> buffer;
  const net::IoResult io =
      net::ReadSome(fd_.get(), buffer.data(), buffer.size());
  switch (io.state) {
    case net::IoState::kProgress:
      decoder_.Append(buffer.data(), io.bytes);
      last_received_at_ = now;
      break;
    case net::IoState::kWouldBlock: break;
    case net::IoState::kClosed:
    case net::IoState::kError: finished_ = true; break;
  }
}

void Connection::ProcessFrames(net::Clock::time_point now) {
  while (!close_after_flush_ && !paused()) {
    Result<std::optional<protocol::Frame>> next = decoder_.Next();
    if (!next.ok()) {
      // 已經無法判斷下一個 frame 從哪裡開始，只能回報錯誤並關閉。
      BANK_LOG_WARN("closing connection fd=%d: %s", fd_.get(),
                    next.error().message.c_str());
      Queue(handler_->EncodeError(0, next.error()), now);
      close_after_flush_ = true;
      return;
    }
    if (!next.value().has_value()) {
      // 剩下的資料不足一個 frame。只在剛開始等待時記錄時間。
      if (decoder_.buffered_bytes() == 0) {
        partial_frame_since_.reset();
      } else if (!partial_frame_since_.has_value()) {
        partial_frame_since_ = now;
      }
      return;
    }

    partial_frame_since_.reset();
    metrics_->requests_total.fetch_add(1, std::memory_order_relaxed);
    metrics_->worker_requests[worker_index_].fetch_add(
        1, std::memory_order_relaxed);

    const Response response = handler_->Handle(*next.value(), &session_);
    Queue(response.encoded_frame, now);
    if (response.close_connection) close_after_flush_ = true;
  }
}

void Connection::Flush(net::Clock::time_point now) {
  while (pending_output() > 0) {
    const net::IoResult io = net::WriteSome(
        fd_.get(), output_.data() + output_sent_, pending_output());
    if (io.state == net::IoState::kWouldBlock) return;
    if (io.state != net::IoState::kProgress) {
      finished_ = true;
      return;
    }
    output_sent_ += io.bytes;
    last_write_progress_at_ = now;
  }
  output_.clear();
  output_sent_ = 0;
  if (close_after_flush_) finished_ = true;
}

void Connection::Queue(const Bytes& encoded_frame, net::Clock::time_point now) {
  if (pending_output() == 0) last_write_progress_at_ = now;
  output_.insert(output_.end(), encoded_frame.begin(), encoded_frame.end());
}

}  // namespace bank::server
