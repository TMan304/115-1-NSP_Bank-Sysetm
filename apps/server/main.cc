#include <cstdio>
#include <utility>

#include "common/log.h"
#include "server/master.h"
#include "server/server_config.h"

int main(int argc, char** argv) {
  auto parsed = bank::server::ParseServerConfig(argc, argv);
  if (!parsed.ok()) {
    std::fprintf(stderr, "bank-server: %s\nTry --help.\n",
                 parsed.error().message.c_str());
    return 2;
  }
  if (!parsed.value().help_text.empty()) {
    std::fputs(parsed.value().help_text.c_str(), stdout);
    return 0;
  }
  bank::SetLogLevel(parsed.value().config.log_level);
  return bank::server::Master(std::move(parsed.value().config)).Run();
}
