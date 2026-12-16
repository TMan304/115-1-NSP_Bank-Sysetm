// Snapshot：某一時點的完整帳本狀態。與 WAL 搭配即可還原最新狀態。
#ifndef BANK_LEDGER_SNAPSHOT_H_
#define BANK_LEDGER_SNAPSHOT_H_

#include <string>

#include "common/bytes.h"
#include "common/result.h"
#include "ledger/ledger.h"

namespace bank::ledger {

Bytes EncodeSnapshot(const LedgerState& state);
// state 必須已清零。失敗時 state 的內容不可使用。
Status DecodeSnapshot(const Bytes& bytes, LedgerState* state);

// 以「寫入暫存檔 -> fsync -> rename」取代 <directory>/snapshot.bin，
// 因此任何時間點中斷，磁碟上都會有一份完整的舊檔或新檔。
Status SaveSnapshot(const std::string& directory, const LedgerState& state);

// 檔案不存在時回傳 false，載入成功時回傳 true。state 必須已清零。
Result<bool> LoadSnapshot(const std::string& directory, LedgerState* state);

}  // namespace bank::ledger

#endif  // BANK_LEDGER_SNAPSHOT_H_
