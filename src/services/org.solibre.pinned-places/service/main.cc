// The pinned-places service (R19 to R21): the steps in order, and nothing
// else.
#include <solibre/identities.h>

#include <csignal>
#include <cstddef>
#include <span>
#include <string>
#include <system_error>

#include "kit/event_loop.h"
#include "service/config/config_list.h"
#include "service/core/hub.h"
#include "service/core/keeper.h"
#include "service/core/messages.h"
#include "service/sys/log.h"
#include "service/sys/sandbox.h"
#include "service/sys/service.h"
#include "service/sys/socket.h"

namespace {

namespace pp = solibre::pinned_places;
namespace service = solibre::pinned_places::service;
namespace kit = solibre::kit;

// Logs a fatal error and gives the exit status.
int Fatal(service::StderrLog &log, const std::string &what, int error) {
  log.Line(
      service::messages::Fatal(what, std::generic_category().message(error)));
  return 1;
}

}  // namespace

int main(int argc, char **argv) {
  service::StderrLog log;
  // 1. SIGTERM waits for the loop, and SIGHUP, which console-shell sends
  // straight after it, is ignored (R21).
  if (auto blocked = kit::BlockTermination(); !blocked.has_value()) {
    return Fatal(log, "block SIGTERM", blocked.error());
  }
  // SIGHUP comes with <csignal>, which the include check doesn't know.
  // NOLINTNEXTLINE(misc-include-cleaner)
  std::signal(SIGHUP, SIG_IGN);
  // 2. No argument is taken (R19).
  const std::span<char *> args(argv, static_cast<std::size_t>(argc));
  if (args.size() != 1) {
    log.Line(service::messages::Usage());
    return 1;
  }
  // 3. The config, the list and the connections.
  service::ConfigList config(service::messages::kCannotKeepLead, {});
  service::Keeper keeper(config, log);
  service::Hub hub(keeper, log, SOLIBRE_IDENTITY_APP_UID);
  auto loop = kit::EventLoop::Create();
  if (!loop.has_value()) {
    return Fatal(log, "event loop", loop.error());
  }
  // 4. Serve until SIGTERM: once the config is synced the socket is made, the
  // sandbox entered (R20) and the clients accepted.
  service::Service served(**loop, hub, keeper, config, log,
                          service::OwnSocketPath(), pp::EnterSandbox);
  return served.Run();
}
