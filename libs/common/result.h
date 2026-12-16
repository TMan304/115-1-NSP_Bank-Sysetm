// Result<T>：回傳值或 Error。I/O 與交易函式用它回報錯誤，不拋 exception。
#ifndef BANK_COMMON_RESULT_H_
#define BANK_COMMON_RESULT_H_

#include <utility>
#include <variant>

#include "common/error.h"

namespace bank {

template <typename T>
class [[nodiscard]] Result {
 public:
  // 刻意允許隱式轉換，讓函式可以直接 return value 或 return Error{...}。
  Result(T value) : storage_(std::in_place_index<0>, std::move(value)) {}
  Result(Error error) : storage_(std::in_place_index<1>, std::move(error)) {}

  bool ok() const { return storage_.index() == 0; }

  // 呼叫前必須確認 ok() 為 true。
  T& value() & { return std::get<0>(storage_); }
  const T& value() const& { return std::get<0>(storage_); }
  T&& value() && { return std::get<0>(std::move(storage_)); }

  // 呼叫前必須確認 ok() 為 false。
  const Error& error() const { return std::get<1>(storage_); }

 private:
  std::variant<T, Error> storage_;
};

// 只有成功或失敗、沒有回傳值的操作。
using Status = Result<std::monostate>;

inline Status OkStatus() { return std::monostate{}; }

}  // namespace bank

#endif  // BANK_COMMON_RESULT_H_
