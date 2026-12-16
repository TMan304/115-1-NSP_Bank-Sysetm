#include <gtest/gtest.h>
#include <stdlib.h>

#include <string>

#include "common/bytes.h"
#include "common/crc32.h"
#include "common/option_parser.h"

namespace bank {
namespace {

TEST(Crc32Test, MatchesStandardCheckValue) {
  const std::string text = "123456789";
  const auto* data = reinterpret_cast<const std::uint8_t*>(text.data());
  EXPECT_EQ(Crc32(data, text.size()), 0xCBF43926U);
  // 分段計算的結果必須與一次算完相同。
  EXPECT_EQ(Crc32(data + 4, 5, Crc32(data, 4)), 0xCBF43926U);
}

TEST(BytesTest, RoundTripsEveryType) {
  ByteWriter writer;
  writer.U8(0x12);
  writer.U16(0x3456);
  writer.U32(0x789ABCDE);
  writer.U64(0x0123456789ABCDEF);
  writer.I64(-42);
  writer.String("pin");
  // 確認是 big-endian，而不只是自己寫自己讀得回來。
  EXPECT_EQ(writer.bytes()[1], 0x34);
  EXPECT_EQ(writer.bytes()[2], 0x56);

  ByteReader reader(writer.bytes());
  EXPECT_EQ(reader.U8(), 0x12);
  EXPECT_EQ(reader.U16(), 0x3456);
  EXPECT_EQ(reader.U32(), 0x789ABCDEU);
  EXPECT_EQ(reader.U64(), 0x0123456789ABCDEFULL);
  EXPECT_EQ(reader.I64(), -42);
  EXPECT_EQ(reader.String(), "pin");
  EXPECT_TRUE(reader.Finished());
}

TEST(BytesTest, ReadingPastEndFailsSafely) {
  const Bytes bytes = {0x00, 0x05, 'a'};  // 宣告 5 bytes 的字串，實際只有 1
  ByteReader reader(bytes);
  EXPECT_EQ(reader.String(), "");
  EXPECT_FALSE(reader.ok());
  EXPECT_EQ(reader.U8(), 0);  // 失敗後持續失敗
}

class OptionParserTest : public ::testing::Test {
 protected:
  OptionParserTest() : parser_("test") {
    parser_.AddInteger("count", "BANK_TEST_COUNT", "help", 1, 10, &count_);
    parser_.AddString("name", "BANK_TEST_NAME", "help", &name_);
  }
  ~OptionParserTest() override { ::unsetenv("BANK_TEST_COUNT"); }

  std::int64_t count_ = 3;
  std::string name_ = "default";
  OptionParser parser_;
};

TEST_F(OptionParserTest, CommandLineOverridesEnvironment) {
  ::setenv("BANK_TEST_COUNT", "5", 1);
  const char* argv[] = {"test", "--name=alice", "position"};
  auto positional = parser_.Parse(3, argv);
  ASSERT_TRUE(positional.ok());
  EXPECT_EQ(count_, 5);
  EXPECT_EQ(name_, "alice");
  EXPECT_EQ(positional.value(), std::vector<std::string>{"position"});

  const char* override_argv[] = {"test", "--count", "7"};
  ASSERT_TRUE(parser_.Parse(3, override_argv).ok());
  EXPECT_EQ(count_, 7);
}

TEST_F(OptionParserTest, RejectsInvalidInput) {
  for (const char* bad : {"--count=0", "--count=11", "--count=3x",
                          "--count=", "--count", "--unknown=1"}) {
    const char* argv[] = {"test", bad};
    EXPECT_FALSE(parser_.Parse(2, argv).ok()) << bad;
  }
}

}  // namespace
}  // namespace bank
