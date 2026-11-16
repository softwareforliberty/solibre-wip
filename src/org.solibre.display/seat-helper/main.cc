// The seat helper: the root powers the display needs, and nothing else (R1 to
// R8, R15). It makes the runtime folder, binds its socket, opens the two
// programs it starts, gives up every privilege but the two it signals and
// starts with, listens, serves the core, and on SIGTERM ends the display's
// processes and takes every device back, removes its socket and exits 0.
#include <solibre/identities.h>
#include <solibre/paths.h>

#include <cerrno>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/messages.h"
#include "shared/runtime_layout.h"
#include "shared/unique_fd.h"
#include "sys/device_ops.h"
#include "sys/files.h"
#include "sys/listener.h"
#include "sys/path_join.h"
#include "sys/privileges.h"
#include "sys/process_ops.h"
#include "sys/runtime_folder.h"
#include "sys/server.h"
#include "sys/stop.h"

namespace {

using solibre::display::DeviceTable;
using solibre::display::DisplayIds;
using solibre::display::LayoutEntry;

constexpr DisplayIds kDisplay{SOLIBRE_IDENTITY_DISPLAY_UID,
                              SOLIBRE_IDENTITY_DISPLAY_GID};
constexpr DisplayIds kWorker{SOLIBRE_IDENTITY_DISPLAY_WORKER_UID,
                             SOLIBRE_IDENTITY_DISPLAY_WORKER_GID};
constexpr DisplayIds kApp{SOLIBRE_IDENTITY_APP_UID, SOLIBRE_IDENTITY_APP_GID};

// The bundle the two programs are in.
constexpr std::string_view kDisplayBundle = "org.solibre.display";

// Prints the helper's line for a failed step and gives the exit status.
int Fail(std::string_view what, int error) {
  solibre::display::PrintLine(solibre::display::FailureMessage(
      what, solibre::display::ErrorText(error)));
  return 1;
}

}  // namespace

int main() {
  const auto stop = solibre::display::WatchSignals();
  if (!stop) {
    return Fail("signalfd", stop.error());
  }
  const auto machine =
      solibre::display::OpenFolder(SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE);
  if (!machine) {
    return Fail(SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE, machine.error());
  }
  const std::vector<LayoutEntry> layout =
      solibre::display::RuntimeLayout({kDisplay, kWorker, kApp});
  if (const auto error = solibre::display::MakeRuntimeFolder(
          machine->Get(), SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE, layout)) {
    solibre::display::PrintLine(error->Message());
    return 1;
  }
  const std::string socket_path = solibre::display::JoinPath(
      {SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE, solibre::display::kSocketPath});
  // Binding changes the socket's group, which needs CAP_CHOWN: it comes before
  // the privileges go, and listening, which needs nothing, after.
  const auto listener = solibre::display::Bind(
      socket_path, solibre::display::kSocketMode, kDisplay.gid);
  if (!listener) {
    return Fail("bind", listener.error());
  }
  // The programs are opened while the privileges that find them remain.
  const std::string programs = solibre::display::JoinPath(
      {SOLIBRE_PATH_SYSTEM_CURRENT_SERVICES, kDisplayBundle});
  auto worker_program = solibre::display::OpenProgram(
      solibre::display::JoinPath({programs, solibre::display::kWorkerCommand}));
  if (!worker_program) {
    return Fail(solibre::display::kWorkerCommand, worker_program.error());
  }
  auto client_program =
      solibre::display::OpenProgram(solibre::display::JoinPath(
          {programs, solibre::display::kTestClientCommand}));
  if (!client_program) {
    return Fail(solibre::display::kTestClientCommand, client_program.error());
  }
  if (const auto error = solibre::display::DropPrivileges()) {
    return Fail(error->what, error->error);
  }
  if (const auto listening = solibre::display::Listen(listener->Get());
      !listening) {
    return Fail("listen", listening.error());
  }
  const auto root = solibre::display::OpenFolder(SOLIBRE_PATH_ROOT);
  if (!root) {
    return Fail(SOLIBRE_PATH_ROOT, root.error());
  }
  DeviceTable devices(root->Get(), SOLIBRE_PATH_VIRTUAL_KERNEL,
                      SOLIBRE_PATH_VIRTUAL_DEVICES);
  solibre::display::ProcessTable processes(
      std::move(*worker_program), std::move(*client_program),
      {kWorker.uid, kWorker.gid}, {kApp.uid, kApp.gid},
      SOLIBRE_PATH_VIRTUAL_PROCESSES);
  const auto served = solibre::display::Serve(
      listener->Get(), stop->Get(), kDisplay.uid, devices, processes,
      SOLIBRE_PATH_VIRTUAL_DEVICES, solibre::display::PrintLine);
  if (!served) {
    return Fail("serve", served.error());
  }
  const auto removed = solibre::display::RemoveFile(socket_path);
  return removed ? 0 : Fail("remove the socket", removed.error());
}
