// WAL 與 snapshot 共用的檔案操作。
#ifndef BANK_LEDGER_FILE_UTIL_H_
#define BANK_LEDGER_FILE_UTIL_H_

#include <sys/types.h>

#include <string>

#include "common/bytes.h"
#include "common/result.h"

namespace bank::ledger {

// 從 offset 開始寫入全部資料，處理 partial write 與 EINTR。不保證已持久化。
Status WriteFully(int fd, const Bytes& data, off_t offset);

// 從檔案開頭讀到結尾。
Result<Bytes> ReadWholeFile(int fd);

// 持久化目錄項目。建立檔案或 rename 後必須執行，否則斷電後檔名可能消失。
Status SyncDirectory(const std::string& directory);

}  // namespace bank::ledger

#endif  // BANK_LEDGER_FILE_UTIL_H_
