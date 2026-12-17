#include "common/log.h"

#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace bank {
namespace {

// 小於 Linux 的 PIPE_BUF（4096），輸出到 pipe 時不同 process 的行不會交錯。
constexpr std::size_t kMaxLineBytes = 1024;

std::atomic<LogLevel> g_level{LogLevel::kInfo};

const char* LevelName(LogLevel level) {
  switch (level) {
    case LogLevel::kDebug: return "DEBUG";
    case LogLevel::kInfo: return "INFO";
    case LogLevel::kWarn: return "WARN";
    case LogLevel::kError: return "ERROR";
  }
  return "?";
}

const char* BaseName(const char* path) {
  const char* slash = std::strrchr(path, '/');
  return slash != nullptr ? slash + 1 : path;
}

}  // namespace

void SetLogLevel(LogLevel level) { g_level.store(level); }

Result<LogLevel> ParseLogLevel(const std::string& name) {
  if (name == "debug") return LogLevel::kDebug;
  if (name == "info") return LogLevel::kInfo;
  if (name == "warn") return LogLevel::kWarn;
  if (name == "error") return LogLevel::kError;
  return Error{ErrorCode::kInvalidArgument,
               "log level must be debug, info, warn or error"};
}

void WriteLog(LogLevel level, const char* file, int line, const char* format,
              ...) {
  if (level < g_level.load(std::memory_order_relaxed)) return;

  timespec now{};
  clock_gettime(CLOCK_REALTIME, &now);
  tm local{};
  localtime_r(&now.tv_sec, &local);
  char timestamp[32];
  strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S", &local);

  // 最後保留 1 byte 給換行；過長的訊息會被截斷。
  char buffer[kMaxLineBytes];
  constexpr std::size_t kCapacity = kMaxLineBytes - 1;
  const int prefix = std::snprintf(
      buffer, kCapacity, "[%s.%03ld][%d][%-5s][%s:%d] ", timestamp,
      now.tv_nsec / 1000000, static_cast<int>(getpid()), LevelName(level),
      BaseName(file), line);
  if (prefix < 0) return;
  std::size_t length =
      std::min(static_cast<std::size_t>(prefix), kCapacity - 1);

  va_list args;
  va_start(args, format);
  const int body =
      std::vsnprintf(buffer + length, kCapacity - length, format, args);
  va_end(args);
  if (body > 0) {
    length = std::min(length + static_cast<std::size_t>(body), kCapacity - 1);
  }
  buffer[length++] = '\n';

  // 日誌寫入失敗時沒有其他回報管道，只能忽略。
  [[maybe_unused]] const ssize_t written =
      ::write(STDERR_FILENO, buffer, length);
}

}  // namespace bank
