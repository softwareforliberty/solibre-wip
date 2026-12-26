// The scene worker: one app's retained scene, drawn into shared buffers for the
// display core (R21 to R33). It agrees a version with the core and takes the
// theme, binds its reconnect socket, enters its sandbox, and only then reads
// its app. It writes no rule of the protocol: `Worker` holds those.
#include <solibre/identities.h>
#include <solibre/paths.h>

#include <string>
#include <string_view>
#include <utility>

#include "core/worker.h"
#include "kit/unique_fd.h"
#include "shared/runtime_layout.h"
#include "sys/buffers.h"
#include "sys/core_channel.h"
#include "sys/driver.h"
#include "sys/loop.h"
#include "sys/output.h"
#include "sys/process.h"
#include "sys/reconnect.h"
#include "sys/sandbox.h"
#include "text/unicode.h"

namespace {

// The descriptors the helper gives a worker (R22): the app's connection and
// the core's channel.
constexpr int kAppFd = 3;
constexpr int kCoreFd = 4;

// Prints `display-worker: <what failed>: <reason>` and gives the exit status.
int Fail(std::string_view what, int error) {
  solibre::display::PrintLine("display-worker: " +
                              solibre::display::FailureText(what, error));
  return 1;
}

}  // namespace

int main() {
  solibre::display::CoreChannel core;
  core.Use(solibre::kit::UniqueFd(kCoreFd));
  solibre::display::Buffers buffers(core);
  solibre::display::Output output(solibre::kit::UniqueFd(kAppFd), core,
                                  buffers);
  // The text port makes its tables before the sandbox, and no analysis.
  solibre::display::Unicode unicode;
  solibre::display::Worker worker(output, unicode);
  solibre::display::Driver driver(worker, output, core,
                                  solibre::display::PrintLine);
  if (!driver.Start()) {
    return driver.ExitStatus();
  }
  const std::string folder = std::string(SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE) +
                             '/' +
                             std::string(solibre::display::kWorkersFolder);
  const auto listener =
      solibre::display::BindReconnect(folder, solibre::display::ProcessId());
  if (!listener) {
    return Fail("bind the reconnect socket", listener.error());
  }
  auto epoll = solibre::display::MakeEpoll();
  if (!epoll) {
    return Fail("epoll", epoll.error());
  }
  solibre::display::Loop loop(*std::move(epoll), core, driver);
  driver.Attach(loop, listener->Get(), SOLIBRE_IDENTITY_DISPLAY_UID);
  if (const auto watched = loop.WatchApp(output.AppFd()); !watched) {
    return Fail("watch the app", watched.error());
  }
  if (const auto watched = loop.WatchCore(); !watched) {
    return Fail("watch the core", watched.error());
  }
  if (const auto watched = loop.WatchListener(listener->Get()); !watched) {
    return Fail("watch the reconnect socket", watched.error());
  }
  if (const auto entered = solibre::display::EnterSandbox(); !entered) {
    return Fail("enter the sandbox", entered.error());
  }
  return loop.Run();
}
