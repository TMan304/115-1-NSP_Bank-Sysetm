#include "protocol/frame.h"

#include <utility>

#include "common/crc32.h"

namespace bank::protocol {
namespace {

// CRC 涵蓋 header 中 CRC 欄位之前的部分，以及實際傳輸的 body。
constexpr std::size_t kCrcCoveredHeaderBytes = 12;

Error InvalidFrame(const char* reason) {
  return Error{ErrorCode::kInvalidFrame, reason};
}

}  // namespace

void ApplyXor(std::uint8_t key, Bytes* data) {
  if (key == 0) return;
  for (std::size_t i = 0; i < data->size(); ++i) {
    // pad 隨位置變化，避免連續相同的 byte 混淆後仍然相同。
    const std::size_t pad = i * 31 + 17;
    (*data)[i] = static_cast<std::uint8_t>((*data)[i] ^ key ^ (pad & 0xFFU));
  }
}

Bytes EncodeFrame(Opcode opcode, Bytes body, std::uint8_t xor_key) {
  ApplyXor(xor_key, &body);

  ByteWriter writer;
  writer.U32(kMagic);
  writer.U32(static_cast<std::uint32_t>(kHeaderBytes + body.size()));
  writer.U16(static_cast<std::uint16_t>(opcode));
  writer.U16(xor_key != 0 ? kFlagObfuscated : 0);

  std::uint32_t crc = Crc32(writer.bytes().data(), kCrcCoveredHeaderBytes);
  crc = Crc32(body.data(), body.size(), crc);
  writer.U32(crc);
  writer.Raw(body);
  return writer.Take();
}

void FrameDecoder::Append(const std::uint8_t* data, std::size_t size) {
  // 先移除處理過的資料，buffer 才不會隨連線時間無限成長。
  if (consumed_ > 0) {
    buffer_.erase(buffer_.begin(),
                  buffer_.begin() + static_cast<std::ptrdiff_t>(consumed_));
    consumed_ = 0;
  }
  buffer_.insert(buffer_.end(), data, data + size);
}

Result<std::optional<Frame>> FrameDecoder::Next() {
  if (buffered_bytes() < kHeaderBytes) return std::optional<Frame>();

  const std::uint8_t* start = buffer_.data() + consumed_;
  ByteReader header(start, kHeaderBytes);
  const std::uint32_t magic = header.U32();
  const std::size_t frame_bytes = header.U32();
  const std::uint16_t opcode = header.U16();
  const std::uint16_t flags = header.U16();
  const std::uint32_t expected_crc = header.U32();

  // 收到 header 就先檢查，不必為了不合法的長度等待或配置記憶體。
  if (magic != kMagic) return InvalidFrame("bad magic");
  if (frame_bytes < kHeaderBytes ||
      frame_bytes > kHeaderBytes + kMaxBodyBytes) {
    return InvalidFrame("bad frame length");
  }
  if ((flags & ~kFlagObfuscated) != 0) return InvalidFrame("unknown flags");
  const bool obfuscated = (flags & kFlagObfuscated) != 0;
  if (obfuscated && xor_key_ == 0) {
    return InvalidFrame("obfuscated frame but no XOR key configured");
  }

  if (buffered_bytes() < frame_bytes) return std::optional<Frame>();

  const std::uint8_t* body = start + kHeaderBytes;
  const std::size_t body_bytes = frame_bytes - kHeaderBytes;
  std::uint32_t crc = Crc32(start, kCrcCoveredHeaderBytes);
  crc = Crc32(body, body_bytes, crc);
  if (crc != expected_crc) return InvalidFrame("CRC mismatch");

  Frame frame;
  frame.opcode = static_cast<Opcode>(opcode);
  frame.body.assign(body, body + body_bytes);
  if (obfuscated) ApplyXor(xor_key_, &frame.body);
  consumed_ += frame_bytes;
  return std::optional<Frame>(std::move(frame));
}

}  // namespace bank::protocol
