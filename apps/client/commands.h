// bank-client 的指令。單次執行與互動模式共用同一套實作。
#ifndef BANK_CLIENT_COMMANDS_H_
#define BANK_CLIENT_COMMANDS_H_

#include <string>
#include <vector>

#include "client/bank_client.h"
#include "common/result.h"

namespace bank::cli {

extern const char kCommandHelp[];

// 執行一個指令，結果輸出到 stdout。arguments[0] 為指令名稱。
Status RunCommand(const std::vector<std::string>& arguments,
                  client::BankClient* client);

// 互動模式：逐行讀取指令，閒置時自動送出心跳。回傳 process 的 exit code。
int RunShell(client::BankClient* client);

}  // namespace bank::cli

#endif  // BANK_CLIENT_COMMANDS_H_
