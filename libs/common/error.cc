#include "common/error.h"

#include <cerrno>
#include <system_error>

namespace bank {

const char* ErrorCodeName(ErrorCode code) {
  switch (code) {
    case ErrorCode::kOk: return "OK";
    case ErrorCode::kInvalidFrame: return "INVALID_FRAME";
    case ErrorCode::kUnknownOpcode: return "UNKNOWN_OPCODE";
    case ErrorCode::kMalformedBody: return "MALFORMED_BODY";
    case ErrorCode::kNotLoggedIn: return "NOT_LOGGED_IN";
    case ErrorCode::kAlreadyLoggedIn: return "ALREADY_LOGGED_IN";
    case ErrorCode::kAuthFailed: return "AUTH_FAILED";
    case ErrorCode::kAccountNotFound: return "ACCOUNT_NOT_FOUND";
    case ErrorCode::kInvalidAmount: return "INVALID_AMOUNT";
    case ErrorCode::kInsufficientFunds: return "INSUFFICIENT_FUNDS";
    case ErrorCode::kBalanceLimitExceeded: return "BALANCE_LIMIT_EXCEEDED";
    case ErrorCode::kSameAccount: return "SAME_ACCOUNT";
    case ErrorCode::kInvalidFundSource: return "INVALID_FUND_SOURCE";
    case ErrorCode::kStaleRequest: return "STALE_REQUEST";
    case ErrorCode::kRequestConflict: return "REQUEST_CONFLICT";
    case ErrorCode::kStorageFailure: return "STORAGE_FAILURE";
    case ErrorCode::kIo: return "IO";
    case ErrorCode::kTimeout: return "TIMEOUT";
    case ErrorCode::kConnectionClosed: return "CONNECTION_CLOSED";
    case ErrorCode::kCorruptData: return "CORRUPT_DATA";
    case ErrorCode::kInvalidArgument: return "INVALID_ARGUMENT";
  }
  return "UNKNOWN_ERROR";
}

Error ErrnoError(const std::string& what) {
  const int saved_errno = errno;
  // generic_category().message() 是 thread-safe，strerror() 則不保證。
  return Error{ErrorCode::kIo,
               what + ": " + std::generic_category().message(saved_errno)};
}

}  // namespace bank
