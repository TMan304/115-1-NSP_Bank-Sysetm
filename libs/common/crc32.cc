#include "common/crc32.h"

#include <array>

namespace bank {
namespace {

constexpr std::uint32_t kReversedPolynomial = 0xEDB88320U;

constexpr std::array<std::uint32_t, 256> BuildTable() {
  std::array<std::uint32_t, 256> table{};
  for (std::uint32_t byte = 0; byte < 256; ++byte) {
    std::uint32_t crc = byte;
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ ((crc & 1U) != 0 ? kReversedPolynomial : 0U);
    }
    table[byte] = crc;
  }
  return table;
}

// 編譯期建表，執行時每個 byte 只需查表一次。
constexpr std::array<std::uint32_t, 256> kTable = BuildTable();

}  // namespace

std::uint32_t Crc32(const std::uint8_t* data, std::size_t size,
                    std::uint32_t previous) {
  std::uint32_t crc = ~previous;
  for (std::size_t i = 0; i < size; ++i) {
    crc = (crc >> 8) ^ kTable[(crc ^ data[i]) & 0xFFU];
  }
  return ~crc;
}

}  // namespace bank
