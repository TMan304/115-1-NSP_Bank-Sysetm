// 所有 server process 共用的 POSIX shared memory，也是本專案的 IPC 機制。
#ifndef BANK_LEDGER_SHARED_REGION_H_
#define BANK_LEDGER_SHARED_REGION_H_

#include <pthread.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "common/result.h"
#include "ledger/ledger.h"

namespace bank::ledger {

constexpr std::size_t kMaxWorkers = 256;

// 統計數字。每個欄位各自獨立，用 atomic 更新即可，不需要取得帳本的 mutex。
struct Metrics {
  std::atomic<std::uint64_t> connections_accepted;
  std::atomic<std::uint64_t> requests_total;
  std::atomic<std::uint64_t> transactions_committed;
  std::atomic<std::uint64_t> duplicate_requests;
  std::atomic<std::uint64_t> worker_requests[kMaxWorkers];
};
static_assert(std::atomic<std::uint64_t>::is_always_lock_free,
              "只有 lock-free 的 atomic 才能跨 process 使用");

struct SharedData {
  // 保護 wal_bytes、records_since_snapshot 與 ledger。
  pthread_mutex_t mutex;
  std::uint64_t wal_bytes;  // 下一筆 WAL record 的寫入位置
  std::uint64_t records_since_snapshot;
  LedgerState ledger;

  Metrics metrics;
};

// 以 RAII 擁有一塊 shared memory。由 master process 建立，fork 後的 worker
// process 直接繼承同一個 mapping。
class SharedRegion {
 public:
  // 內容全部清零，mutex 已完成初始化。
  static Result<SharedRegion> Create();
  ~SharedRegion();

  SharedRegion(const SharedRegion&) = delete;
  SharedRegion& operator=(const SharedRegion&) = delete;
  SharedRegion(SharedRegion&& other) noexcept
      : data_(std::exchange(other.data_, nullptr)) {}
  SharedRegion& operator=(SharedRegion&& other) noexcept {
    std::swap(data_, other.data_);
    return *this;
  }

  SharedData* get() const { return data_; }
  SharedData* operator->() const { return data_; }

 private:
  explicit SharedRegion(SharedData* data) : data_(data) {}

  SharedData* data_;
};

// 在 scope 內持有帳本的 mutex。
//
// 若前一個持有者在持有期間死亡，共用狀態可能只更新了一半。依 ADR-0001，
// 此時不嘗試修復，而是結束目前的 process，由 master process 統一 recovery。
class LedgerLock {
 public:
  explicit LedgerLock(SharedData* data);
  ~LedgerLock();

  LedgerLock(const LedgerLock&) = delete;
  LedgerLock& operator=(const LedgerLock&) = delete;

 private:
  pthread_mutex_t* mutex_;
};

// 共用狀態已不可信時呼叫：記錄原因並立即結束目前的 process，不做任何清理。
[[noreturn]] void FailStop(const std::string& reason);

}  // namespace bank::ledger

#endif  // BANK_LEDGER_SHARED_REGION_H_
