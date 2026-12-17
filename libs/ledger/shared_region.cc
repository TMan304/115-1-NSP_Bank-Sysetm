#include "ledger/shared_region.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cerrno>
#include <new>
#include <string>

#include "common/log.h"
#include "common/unique_fd.h"

namespace bank::ledger {
namespace {

constexpr int kFailStopExitCode = 70;

Status InitializeMutex(pthread_mutex_t* mutex) {
  pthread_mutexattr_t attributes;
  pthread_mutexattr_init(&attributes);
  // PROCESS_SHARED：不同 process 可以使用同一個 mutex。
  pthread_mutexattr_setpshared(&attributes, PTHREAD_PROCESS_SHARED);
  // ROBUST：持有者死亡時，下一個取得者會收到 EOWNERDEAD，而不是永遠等待。
  pthread_mutexattr_setrobust(&attributes, PTHREAD_MUTEX_ROBUST);
  const int rc = pthread_mutex_init(mutex, &attributes);
  pthread_mutexattr_destroy(&attributes);
  if (rc != 0) {
    errno = rc;
    return ErrnoError("pthread_mutex_init");
  }
  return OkStatus();
}

}  // namespace

Result<SharedRegion> SharedRegion::Create() {
  const std::string name = "/bank_system_" + std::to_string(::getpid());
  const UniqueFd fd(
      ::shm_open(name.c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600));
  if (!fd.valid()) return ErrnoError("shm_open");
  // Worker process 經由 fork 取得 mapping，不需要名稱。立刻移除名稱後，
  // 即使所有 process 都被 kill -9，kernel 也會自動釋放這塊記憶體。
  ::shm_unlink(name.c_str());

  // 先實際配置空間。若只用 ftruncate，/dev/shm 不足時會在存取時收到 SIGBUS。
  const int rc = ::posix_fallocate(fd.get(), 0, sizeof(SharedData));
  if (rc != 0) {
    errno = rc;
    return ErrnoError("allocate shared memory");
  }
  void* address = ::mmap(nullptr, sizeof(SharedData), PROT_READ | PROT_WRITE,
                         MAP_SHARED, fd.get(), 0);
  if (address == MAP_FAILED) return ErrnoError("mmap shared memory");

  // 新配置的 shared memory 內容必為 0；不加 () 可避免再清零一次。
  SharedRegion region(new (address) SharedData);
  if (Status status = InitializeMutex(&region->mutex); !status.ok()) {
    return status.error();
  }
  return region;
}

SharedRegion::~SharedRegion() {
  if (data_ != nullptr) ::munmap(data_, sizeof(SharedData));
}

LedgerLock::LedgerLock(SharedData* data) : mutex_(&data->mutex) {
  const int rc = pthread_mutex_lock(mutex_);
  if (rc == EOWNERDEAD) {
    // 刻意不呼叫 pthread_mutex_consistent()：unlock 後 mutex 永久失效，
    // 其他等待者會收到 ENOTRECOVERABLE，同樣進入 FailStop。
    pthread_mutex_unlock(mutex_);
    FailStop("another server process died inside a transaction");
  }
  if (rc != 0) FailStop("ledger mutex is not usable");
}

LedgerLock::~LedgerLock() { pthread_mutex_unlock(mutex_); }

void FailStop(const std::string& reason) {
  BANK_LOG_ERROR("fail-stop: %s", reason.c_str());
  ::_exit(kFailStopExitCode);
}

}  // namespace bank::ledger
