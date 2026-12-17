// Frame：固定 16 bytes header + 可變長度 body。完整格式見 docs/protocol.md。
#ifndef BANK_PROTOCOL_FRAME_H_
#define BANK_PROTOCOL_FRAME_H_

#include <cstddef>
#include <cstdint>
#include <optional>

#include "common/bytes.h"
#include "common/result.h"

namespace bank::protocol {

constexpr std::uint32_t kMagic = 0x48435350U;  // ASCII "HCSP"
constexpr std::size_t kHeaderBytes = 16;
constexpr std::size_t kMaxBodyBytes = 64 * 1024;

// Body 經過 XOR 混淆。其餘 flag 位元保留，必須為 0。
constexpr std::uint16_t kFlagObfuscated = 0x0001;

// 數值屬於 wire format，不可更動。
enum class Opcode : std::uint16_t {
  kLoginRequest = 0x0001,
  kLoginResponse = 0x0002,
  kDepositRequest = 0x0010,
  kWithdrawRequest = 0x0011,
  kBalanceRequest = 0x0012,
  kTransactionResponse = 0x0013,
  kTransferRequest = 0x0014,
  kBalanceResponse = 0x0015,
  kAuditRequest = 0x0016,
  kAuditResponse = 0x0017,
  kHeartbeatRequest = 0x0020,
  kHeartbeatResponse = 0x0021,
  kErrorResponse = 0x00FF,
};

struct Frame {
  Opcode opcode = Opcode::kErrorResponse;
  Bytes body;  // 已還原 XOR 的內容
};

// xor_key 為 0 時以明文傳送；非 0 時混淆 body 並設定 kFlagObfuscated。
// body 不可超過 kMaxBodyBytes。
Bytes EncodeFrame(Opcode opcode, Bytes body, std::uint8_t xor_key);

// 對 data 就地做 XOR 混淆；以同一個 key 執行兩次會還原。這不是安全加密。
void ApplyXor(std::uint8_t key, Bytes* data);

// 從 TCP byte stream 切出 frame。TCP 不保留訊息邊界，一次 read 可能只拿到
// 半個 frame，也可能拿到好幾個，因此由 decoder 累積尚未處理的資料。
class FrameDecoder {
 public:
  explicit FrameDecoder(std::uint8_t xor_key) : xor_key_(xor_key) {}

  void Append(const std::uint8_t* data, std::size_t size);

  // 回傳下一個完整 frame；資料不足時回傳 std::nullopt。
  // 回傳錯誤後無法再找到 frame 邊界，呼叫端必須關閉連線。
  Result<std::optional<Frame>> Next();

  std::size_t buffered_bytes() const { return buffer_.size() - consumed_; }

 private:
  std::uint8_t xor_key_;
  Bytes buffer_;
  std::size_t consumed_ = 0;  // buffer_ 開頭已處理完的 bytes 數
};

}  // namespace bank::protocol

#endif  // BANK_PROTOCOL_FRAME_H_
