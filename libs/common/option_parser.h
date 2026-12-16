// 命令列參數與環境變數解析。優先順序：命令列 > 環境變數 > 預設值。
#ifndef BANK_COMMON_OPTION_PARSER_H_
#define BANK_COMMON_OPTION_PARSER_H_

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "common/result.h"

namespace bank {

class OptionParser {
 public:
  explicit OptionParser(std::string usage_line)
      : usage_line_(std::move(usage_line)) {}

  // 註冊時 *target 的值就是預設值；target 必須活得比 parser 久。
  // name 不含開頭的「--」。
  void AddString(const std::string& name, const std::string& env,
                 const std::string& help, std::string* target);
  void AddInteger(const std::string& name, const std::string& env,
                  const std::string& help, std::int64_t min, std::int64_t max,
                  std::int64_t* target);

  // 支援「--name value」與「--name=value」。回傳其餘的位置參數。
  Result<std::vector<std::string>> Parse(int argc, const char* const* argv);

  bool help_requested() const { return help_requested_; }
  std::string Usage() const;

 private:
  struct Option {
    std::string name;
    std::string env;
    std::string help;
    std::string default_text;
    std::function<Status(const std::string&)> assign;
  };

  const Option* Find(const std::string& name) const;

  std::string usage_line_;
  std::vector<Option> options_;
  bool help_requested_ = false;
};

}  // namespace bank

#endif  // BANK_COMMON_OPTION_PARSER_H_
