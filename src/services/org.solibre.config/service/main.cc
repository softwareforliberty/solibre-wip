// The config service (R49 to R52): the steps in order, and nothing else.
#include <solibre/identities.h>

#include <algorithm>
#include <csignal>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "kit/event_loop.h"
#include "service/core/access.h"
#include "service/core/configs.h"
#include "service/core/hub.h"
#include "service/core/layout.h"
#include "service/core/messages.h"
#include "service/sys/config_files.h"
#include "service/sys/locations.h"
#include "service/sys/log.h"
#include "service/sys/sandbox.h"
#include "service/sys/service.h"
#include "service/sys/socket.h"
#include "service/sys/tree.h"
#include "service/sys/watcher.h"

namespace {

namespace config = solibre::config;
namespace kit = solibre::kit;

using config::StderrLog;

// Logs a fatal error and gives the exit status.
int Fatal(StderrLog &log, const std::string &what, int error) {
  log.Line(config::messages::Fatal(what, error));
  return 1;
}

// What `app`, the display and the pinned-places service may use, and which ids
// are reserved (R42, R76; pinned-folders R40).
config::AccessPolicy Policy() {
  config::AccessPolicy policy;
  policy.app_uid = SOLIBRE_IDENTITY_APP_UID;
  policy.systems = {
      {.uid = SOLIBRE_IDENTITY_DISPLAY_UID, .bundle = SOLIBRE_DISPLAY_BUNDLE},
      {.uid = SOLIBRE_IDENTITY_PINNED_PLACES_UID,
       .bundle = SOLIBRE_PINNED_PLACES_BUNDLE}};
  policy.reserved = {SOLIBRE_DISPLAY_BUNDLE, SOLIBRE_ACCOUNTS_BUNDLE,
                     SOLIBRE_PINNED_PLACES_BUNDLE};
  return policy;
}

}  // namespace

int main(int argc, char **argv) {
  StderrLog log;
  // 1. SIGTERM waits for the loop, and SIGHUP, which console-shell sends
  // straight after it, is ignored (R52).
  if (auto blocked = kit::BlockTermination(); !blocked.has_value()) {
    return Fatal(log, "block SIGTERM", blocked.error());
  }
  // SIGHUP comes with <csignal>, which the include check doesn't know.
  // NOLINTNEXTLINE(misc-include-cleaner)
  std::signal(SIGHUP, SIG_IGN);
  // 2. The one argument is the edition id (R49).
  const std::span<char *> args(argv, static_cast<std::size_t>(argc));
  if (args.size() != 2 || !config::IsEditionId(args[1])) {
    log.Line(config::messages::Usage());
    return 1;
  }
  // 3. The layout, the access rules and the owner of what the service makes.
  const config::Layout layout(config::SettingsRoots(args[1]));
  const config::AccessPolicy policy = Policy();
  const config::Tree tree(
      layout, config::ProcessOwner(),
      [&policy](std::string_view app) {
        return std::ranges::find(policy.reserved, app) != policy.reserved.end();
      },
      log);
  config::ConfigFiles files(layout, tree);
  // 4. The loop and the watcher.
  auto watcher = config::Watcher::Create(layout);
  if (!watcher.has_value()) {
    return Fatal(log, "inotify", watcher.error());
  }
  auto loop = kit::EventLoop::Create();
  if (!loop.has_value()) {
    return Fatal(log, "event loop", loop.error());
  }
  config::Configs configs(files, **watcher, log, layout);
  config::Hub hub(configs, policy, log);
  // 5. Bind and listen (R50), which logs its own failure.
  const std::string socket = config::SocketPath(SOLIBRE_CONFIG_BUNDLE);
  auto listener = config::OpenSocket(socket, log);
  if (!listener.has_value()) {
    return 1;
  }
  // 6. The sandbox (R51).
  if (auto entered = config::EnterSandbox(); !entered.has_value()) {
    return Fatal(log, "sandbox", entered.error());
  }
  // 7. Serve until SIGTERM.
  config::Service service(**loop, std::move(*listener), hub, configs, **watcher,
                          log, socket);
  return service.Run();
}
