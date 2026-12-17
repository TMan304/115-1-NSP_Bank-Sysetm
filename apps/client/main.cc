#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "client/bank_client.h"
#include "commands.h"
#include "common/option_parser.h"

int main(int argc, char** argv) {
  bank::client::ConnectionFlags flags;
  std::int64_t account = 1;
  bank::OptionParser parser("bank-client [options] <command> [arguments]");
  flags.Register(&parser);
  parser.AddInteger("account", "BANK_ACCOUNT", "Account to log in to", 1,
                    std::numeric_limits<bank::AccountId>::max(), &account);

  const auto arguments = parser.Parse(argc, argv);
  if (!arguments.ok()) {
    std::fprintf(stderr, "bank-client: %s\nTry --help.\n",
                 arguments.error().message.c_str());
    return 2;
  }
  if (parser.help_requested() || arguments.value().empty()) {
    std::printf("%s\n%s", parser.Usage().c_str(), bank::cli::kCommandHelp);
    return parser.help_requested() ? 0 : 2;
  }

  bank::client::ClientOptions options = flags.Build();
  options.account_id = static_cast<bank::AccountId>(account);
  bank::client::BankClient client(options);

  if (arguments.value().front() == "shell") return bank::cli::RunShell(&client);
  const bank::Status status = bank::cli::RunCommand(arguments.value(), &client);
  if (!status.ok()) {
    std::fprintf(stderr, "error: %s: %s\n",
                 bank::ErrorCodeName(status.error().code),
                 status.error().message.c_str());
    return 1;
  }
  return 0;
}
