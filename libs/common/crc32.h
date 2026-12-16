// CRC-32/ISO-HDLC（與 zlib、Ethernet 相同）。用於偵測資料損毀，不是密碼學認證。
#ifndef BANK_COMMON_CRC32_H_
#define BANK_COMMON_CRC32_H_

#include <cstddef>
#include <cstdint>

namespace bank {

// 分段計算時，把前一段的回傳值當成 previous 傳入，結果與一次算完相同。
std::uint32_t Crc32(const std::uint8_t* data, std::size_t size,
                    std::uint32_t previous = 0);

}  // namespace bank

#endif  // BANK_COMMON_CRC32_H_
