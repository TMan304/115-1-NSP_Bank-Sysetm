// 全專案共用的錯誤碼。數值小於 1000 的會經由 ERR_RSP 傳給 client，
// 因此屬於協定的一部分，不可任意更動；1000 以上只在本機使用。
#ifndef BANK_COMMON_ERROR_H_
#define BANK_COMMON_ERROR_H_

#include <cstdint>
#include <string>

namespace bank {

enum class ErrorCode : std::uint16_t {
  kOk = 0,

  // 協定層錯誤
  kInvalidFrame = 1,
  kUnknownOpcode = 2,
  kMalformedBody = 3,

  // 登入狀態錯誤
  kNotLoggedIn = 10,
  kAlreadyLoggedIn = 11,
  kAuthFailed = 12,

  // 交易被拒絕，帳本沒有任何變動
  kAccountNotFound = 20,
  kInvalidAmount = 21,
  kInsufficientFunds = 22,
  kBalanceLimitExceeded = 23,
  kSameAccount = 24,
  kInvalidFundSource = 25,

  // Idempotency 檢查失敗
  kStaleRequest = 30,
  kRequestConflict = 31,

  // Server 無法把交易寫入儲存裝置，交易沒有執行
  kStorageFailure = 40,

  // 只在本機使用
  kIo = 1000,
  kTimeout = 1001,
  kConnectionClosed = 1002,
  kCorruptData = 1003,
  kInvalidArgument = 1004,
};

const char* ErrorCodeName(ErrorCode code);

struct Error {
  ErrorCode code = ErrorCode::kOk;
  std::string message;
};

// 以「<what>: <strerror(errno)>」組成錯誤，必須緊接在失敗的系統呼叫之後使用。
Error ErrnoError(const std::string& what);

}  // namespace bank

#endif  // BANK_COMMON_ERROR_H_
