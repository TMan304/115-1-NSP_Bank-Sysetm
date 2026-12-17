// 以 big-endian 逐欄位讀寫二進位資料。封包、WAL 與 snapshot 都用它序列化，
// 不直接複製 struct，避免 padding 與主機 byte order 影響格式。
#ifndef BANK_COMMON_BYTES_H_
#define BANK_COMMON_BYTES_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace bank {

using Bytes = std::vector<std::uint8_t>;

class ByteWriter {
 public:
  void U8(std::uint8_t value) { bytes_.push_back(value); }
  void U16(std::uint16_t value) { BigEndian(value, 2); }
  void U32(std::uint32_t value) { BigEndian(value, 4); }
  void U64(std::uint64_t value) { BigEndian(value, 8); }
  void I64(std::int64_t value) { U64(static_cast<std::uint64_t>(value)); }

  // 格式：長度（2 bytes）+ 內容。超過 65535 bytes 的部分會被截斷。
  void String(const std::string& value) {
    const std::size_t size = value.size() < 0xFFFF ? value.size() : 0xFFFF;
    U16(static_cast<std::uint16_t>(size));
    bytes_.insert(bytes_.end(), value.begin(),
                  value.begin() + static_cast<std::ptrdiff_t>(size));
  }

  void Raw(const Bytes& value) {
    bytes_.insert(bytes_.end(), value.begin(), value.end());
  }

  const Bytes& bytes() const { return bytes_; }
  Bytes Take() { return std::move(bytes_); }

 private:
  void BigEndian(std::uint64_t value, int width) {
    for (int shift = (width - 1) * 8; shift >= 0; shift -= 8) {
      bytes_.push_back(static_cast<std::uint8_t>(value >> shift));
    }
  }

  Bytes bytes_;
};

// 讀取超出範圍時不會存取非法記憶體，而是回傳 0 並讓 ok() 變成 false。
// 呼叫端可以連續讀完所有欄位，最後再檢查一次。
class ByteReader {
 public:
  ByteReader(const std::uint8_t* data, std::size_t size)
      : data_(data), size_(size) {}
  explicit ByteReader(const Bytes& bytes)
      : ByteReader(bytes.data(), bytes.size()) {}

  std::uint8_t U8() { return static_cast<std::uint8_t>(BigEndian(1)); }
  std::uint16_t U16() { return static_cast<std::uint16_t>(BigEndian(2)); }
  std::uint32_t U32() { return static_cast<std::uint32_t>(BigEndian(4)); }
  std::uint64_t U64() { return BigEndian(8); }
  std::int64_t I64() { return static_cast<std::int64_t>(U64()); }

  std::string String() {
    const std::size_t size = U16();
    if (!Require(size)) return {};
    std::string value(data_ + offset_, data_ + offset_ + size);
    offset_ += size;
    return value;
  }

  bool ok() const { return ok_; }
  std::size_t remaining() const { return size_ - offset_; }
  // 所有欄位都讀取成功，而且沒有多餘的資料。
  bool Finished() const { return ok_ && remaining() == 0; }

 private:
  bool Require(std::size_t count) {
    if (!ok_ || remaining() < count) ok_ = false;
    return ok_;
  }

  std::uint64_t BigEndian(std::size_t width) {
    if (!Require(width)) return 0;
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < width; ++i) {
      value = (value << 8) | data_[offset_ + i];
    }
    offset_ += width;
    return value;
  }

  const std::uint8_t* data_;
  std::size_t size_;
  std::size_t offset_ = 0;
  bool ok_ = true;
};

}  // namespace bank

#endif  // BANK_COMMON_BYTES_H_
