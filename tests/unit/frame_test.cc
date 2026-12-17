#include "protocol/frame.h"

#include <gtest/gtest.h>

#include <cstddef>

namespace bank::protocol {
namespace {

constexpr std::uint8_t kKey = 0x5A;

// 取出一個必定存在的 frame。
Frame TakeFrame(FrameDecoder* decoder) {
  auto next = decoder->Next();
  EXPECT_TRUE(next.ok());
  EXPECT_TRUE(next.ok() && next.value().has_value());
  return next.ok() && next.value().has_value() ? *next.value() : Frame{};
}

bool Accepts(const Bytes& encoded, std::uint8_t key) {
  FrameDecoder decoder(key);
  decoder.Append(encoded.data(), encoded.size());
  auto next = decoder.Next();
  return next.ok() && next.value().has_value();
}

TEST(FrameTest, RoundTripsPlainAndObfuscatedBody) {
  const Bytes body = {1, 2, 3, 4, 5};
  for (const std::uint8_t key : {std::uint8_t{0}, kKey}) {
    const Bytes encoded = EncodeFrame(Opcode::kDepositRequest, body, key);
    ASSERT_EQ(encoded.size(), kHeaderBytes + body.size());
    FrameDecoder decoder(key);
    decoder.Append(encoded.data(), encoded.size());
    const Frame frame = TakeFrame(&decoder);
    EXPECT_EQ(frame.opcode, Opcode::kDepositRequest);
    EXPECT_EQ(frame.body, body);
    EXPECT_EQ(decoder.buffered_bytes(), 0U);
  }
}

TEST(FrameTest, ObfuscationHidesBodyOnTheWire) {
  const Bytes body(64, 'A');
  const Bytes encoded = EncodeFrame(Opcode::kLoginRequest, body, kKey);
  const Bytes wire(encoded.begin() + kHeaderBytes, encoded.end());
  EXPECT_NE(wire, body);
}

// TCP 可能把 frame 切成任意片段；最極端的情況是每次只收到 1 byte。
TEST(FrameTest, ReassemblesByteByByte) {
  const Bytes encoded = EncodeFrame(Opcode::kBalanceRequest, {9, 8, 7}, kKey);
  FrameDecoder decoder(kKey);
  for (std::size_t i = 0; i < encoded.size(); ++i) {
    auto next = decoder.Next();
    ASSERT_TRUE(next.ok());
    EXPECT_FALSE(next.value().has_value()) << "complete after " << i;
    decoder.Append(&encoded[i], 1);
  }
  EXPECT_EQ(TakeFrame(&decoder).body, (Bytes{9, 8, 7}));
}

TEST(FrameTest, SplitsCoalescedFrames) {
  Bytes stream = EncodeFrame(Opcode::kBalanceRequest, {1}, 0);
  const Bytes second = EncodeFrame(Opcode::kAuditRequest, {2, 2}, 0);
  stream.insert(stream.end(), second.begin(), second.end());
  FrameDecoder decoder(0);
  decoder.Append(stream.data(), stream.size());
  EXPECT_EQ(TakeFrame(&decoder).opcode, Opcode::kBalanceRequest);
  EXPECT_EQ(TakeFrame(&decoder).opcode, Opcode::kAuditRequest);
  auto next = decoder.Next();
  ASSERT_TRUE(next.ok());
  EXPECT_FALSE(next.value().has_value());
}

// 竄改任何一個 bit 都不可以得到完整的 frame。
TEST(FrameTest, DetectsEverySingleBitFlip) {
  const Bytes original = EncodeFrame(Opcode::kWithdrawRequest, {1, 2, 3}, kKey);
  for (std::size_t bit = 0; bit < original.size() * 8; ++bit) {
    Bytes tampered = original;
    tampered[bit / 8] =
        static_cast<std::uint8_t>(tampered[bit / 8] ^ (1U << (bit % 8)));
    EXPECT_FALSE(Accepts(tampered, kKey)) << "bit " << bit;
  }
}

TEST(FrameTest, RejectsOversizedLengthFromHeaderAlone) {
  ByteWriter header;
  header.U32(kMagic);
  header.U32(0xFFFFFFFF);
  header.U16(static_cast<std::uint16_t>(Opcode::kBalanceRequest));
  header.U16(0);
  header.U32(0);
  FrameDecoder decoder(0);
  decoder.Append(header.bytes().data(), header.bytes().size());
  EXPECT_FALSE(decoder.Next().ok());
}

TEST(FrameTest, AcceptsLargestBody) {
  EXPECT_TRUE(Accepts(
      EncodeFrame(Opcode::kAuditResponse, Bytes(kMaxBodyBytes, 1), 0), 0));
}

TEST(FrameTest, RejectsObfuscatedFrameWithoutKey) {
  EXPECT_FALSE(Accepts(EncodeFrame(Opcode::kBalanceRequest, {1}, kKey), 0));
}

}  // namespace
}  // namespace bank::protocol
