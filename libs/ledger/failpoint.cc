#include "ledger/failpoint.h"

#include <signal.h>
#include <unistd.h>

#include "common/log.h"

namespace bank::ledger {
namespace {

Failpoint g_armed = Failpoint::kNone;

}  // namespace

Result<Failpoint> ParseFailpoint(const std::string& name) {
  if (name == "none") return Failpoint::kNone;
  if (name == "before_wal") return Failpoint::kBeforeWal;
  if (name == "after_fsync") return Failpoint::kAfterFsync;
  if (name == "mid_apply") return Failpoint::kMidApply;
  if (name == "before_ack") return Failpoint::kBeforeAck;
  return Error{ErrorCode::kInvalidArgument,
               "failpoint must be none, before_wal, after_fsync, mid_apply or "
               "before_ack"};
}

void ArmFailpoint(Failpoint failpoint) { g_armed = failpoint; }

void HitFailpoint(Failpoint failpoint) {
  if (failpoint == Failpoint::kNone || failpoint != g_armed) return;
  BANK_LOG_WARN("failpoint reached, killing this process");
  ::kill(::getpid(), SIGKILL);
}

}  // namespace bank::ledger
