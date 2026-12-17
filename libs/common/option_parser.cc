#include "common/option_parser.h"

#include <charconv>
#include <cstdlib>

namespace bank {

void OptionParser::AddString(const std::string& name, const std::string& env,
                             const std::string& help, std::string* target) {
  options_.push_back(Option{name, env, help, *target,
                            [target](const std::string& text) -> Status {
                              *target = text;
                              return OkStatus();
                            }});
}

void OptionParser::AddInteger(const std::string& name, const std::string& env,
                              const std::string& help, std::int64_t min,
                              std::int64_t max, std::int64_t* target) {
  const std::string range =
      " [" + std::to_string(min) + ".." + std::to_string(max) + "]";
  options_.push_back(Option{
      name, env, help + range, std::to_string(*target),
      [name, min, max, range, target](const std::string& text) -> Status {
        std::int64_t value = 0;
        const char* end = text.data() + text.size();
        const auto parsed = std::from_chars(text.data(), end, value);
        if (parsed.ec != std::errc() || parsed.ptr != end || value < min ||
            value > max) {
          return Error{
              ErrorCode::kInvalidArgument,
              name + " must be an integer in" + range + ", got '" + text + "'"};
        }
        *target = value;
        return OkStatus();
      }});
}

Result<std::vector<std::string>> OptionParser::Parse(int argc,
                                                     const char* const* argv) {
  // 先套用環境變數，後面的命令列參數會覆蓋它。
  for (const Option& option : options_) {
    if (const char* value = std::getenv(option.env.c_str())) {
      if (Status status = option.assign(value); !status.ok()) {
        return Error{status.error().code,
                     option.env + ": " + status.error().message};
      }
    }
  }

  std::vector<std::string> positional;
  for (int i = 1; i < argc; ++i) {
    const std::string argument = argv[i];
    if (argument == "--help" || argument == "-h") {
      help_requested_ = true;
      return positional;
    }
    if (argument.rfind("--", 0) != 0) {
      positional.push_back(argument);
      continue;
    }

    const std::size_t equals = argument.find('=');
    const std::string name = argument.substr(
        2, equals == std::string::npos ? std::string::npos : equals - 2);
    const Option* option = Find(name);
    if (option == nullptr) {
      return Error{ErrorCode::kInvalidArgument, "unknown option --" + name};
    }

    std::string value;
    if (equals != std::string::npos) {
      value = argument.substr(equals + 1);
    } else if (i + 1 < argc) {
      value = argv[++i];
    } else {
      return Error{ErrorCode::kInvalidArgument, "--" + name + " needs a value"};
    }
    if (Status status = option->assign(value); !status.ok()) {
      return status.error();
    }
  }
  return positional;
}

std::string OptionParser::Usage() const {
  std::string text = "Usage: " + usage_line_ + "\n\nOptions:\n";
  for (const Option& option : options_) {
    text += "  --" + option.name + " (" + option.env + ", default: " +
            (option.default_text.empty() ? "none" : option.default_text) +
            ")\n      " + option.help + "\n";
  }
  return text;
}

const OptionParser::Option* OptionParser::Find(const std::string& name) const {
  for (const Option& option : options_) {
    if (option.name == name) return &option;
  }
  return nullptr;
}

}  // namespace bank
