// Failpoint：測試時在交易的特定步驟讓 process 立即死亡，用來驗證 recovery。
// 正式執行時沒有設定任何 failpoint，HitFailpoint 不會有任何作用。
#ifndef BANK_LEDGER_FAILPOINT_H_
#define BANK_LEDGER_FAILPOINT_H_

#include <string>

#include "common/result.h"

namespace bank::ledger {

enum class Failpoint {
  kNone,
  kBeforeWal,   // 寫入 WAL 之前
  kAfterFsync,  // fdatasync 完成、套用 shared memory 之前
  kMidApply,    // 轉帳已扣款、尚未入帳
  kBeforeAck,   // 交易已完成、尚未回應 client
};

Result<Failpoint> ParseFailpoint(const std::string& name);

// 只影響目前的 process。
void ArmFailpoint(Failpoint failpoint);

// 若 failpoint 已設定，以 SIGKILL 結束目前的 process，等同 kill -9。
void HitFailpoint(Failpoint failpoint);

}  // namespace bank::ledger

#endif  // BANK_LEDGER_FAILPOINT_H_
