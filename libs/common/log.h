// 日誌：每行包含時間、PID、等級與來源位置，輸出到 stderr。
//
// 每行以一次 write(2) 輸出且不使用 lock，因此多 thread 可安全共用，
// fork 出來的 worker process 也不會繼承到被鎖住的 mutex。
#ifndef BANK_COMMON_LOG_H_
#define BANK_COMMON_LOG_H_

#include <string>

#include "common/result.h"

namespace bank {

enum class LogLevel { kDebug = 0, kInfo = 1, kWarn = 2, kError = 3 };

void SetLogLevel(LogLevel level);
Result<LogLevel> ParseLogLevel(const std::string& name);

// 請改用下方的 BANK_LOG_* macro，由 macro 填入檔名與行號。
void WriteLog(LogLevel level, const char* file, int line, const char* format,
              ...) __attribute__((format(printf, 4, 5)));

}  // namespace bank

#define BANK_LOG_DEBUG(...) \
  ::bank::WriteLog(::bank::LogLevel::kDebug, __FILE__, __LINE__, __VA_ARGS__)
#define BANK_LOG_INFO(...) \
  ::bank::WriteLog(::bank::LogLevel::kInfo, __FILE__, __LINE__, __VA_ARGS__)
#define BANK_LOG_WARN(...) \
  ::bank::WriteLog(::bank::LogLevel::kWarn, __FILE__, __LINE__, __VA_ARGS__)
#define BANK_LOG_ERROR(...) \
  ::bank::WriteLog(::bank::LogLevel::kError, __FILE__, __LINE__, __VA_ARGS__)

#endif  // BANK_COMMON_LOG_H_
