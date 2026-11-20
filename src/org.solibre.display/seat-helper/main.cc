// The seat helper: the root powers the display needs, and nothing else (R1 to
// R8, R15). It makes the runtime folder, binds its socket, opens the two
// programs it starts, gives up every privilege but the two it signals and
// starts with, listens, serves the core, and on SIGTERM ends the display's
// processes and takes every device back, removes its socket and exits 0.
#include <solibre/identities.h>
#include <solibre/paths.h>

#include <cerrno>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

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

constexpr DisplayIds kDisplay{SOLIBRE_IDENTITY_DISPLAY_UID,
                              SOLIBRE_IDENTITY_DISPLAY_GID};
constexpr DisplayIds kWorker{SOLIBRE_IDENTITY_DISPLAY_WORKER_UID,
                             SOLIBRE_IDENTITY_DISPLAY_WORKER_GID};
constexpr DisplayIds kApp{SOLIBRE_IDENTITY_APP_UID, SOLIBRE_IDENTITY_APP_GID};

// The bundle the two programs are in.
constexpr std::string_view kDisplayBundle = "org.solibre.display";

// The line the helper prints for a failed step.
std::string Line(std::string_view what, int error) {
  return solibre::display::FailureMessage(what,
                                          solibre::display::ErrorText(error));
}

// Prints a line and gives the exit status of a failure.
int Report(std::string_view line) {
  solibre::display::PrintLine(line);
  return 1;
}

int Fail(std::string_view what, int error) { return Report(Line(what, error)); }

// Makes the runtime folder; the line to print when it cannot be made.
std::optional<std::string> MakeRuntime() {
  const auto machine =
      solibre::display::OpenFolder(SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE);
  if (!machine) {
    return Line(SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE, machine.error());
  }
  if (const auto error = solibre::display::MakeRuntimeFolder(
          machine->Get(), SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE,
          solibre::display::SeatHelperLayout({kDisplay, kWorker, kApp}))) {
    return error->Message();
  }
  return std::nullopt;
}

// The two programs the helper starts, opened while the privileges that find
// them remain.
struct Programs {
  solibre::display::UniqueFd worker;
  solibre::display::UniqueFd client;
};

std::expected<Programs, std::string> OpenPrograms() {
  const std::string folder = solibre::display::JoinPath(
      {SOLIBRE_PATH_SYSTEM_CURRENT_SERVICES, kDisplayBundle});
  auto worker = solibre::display::OpenProgram(
      solibre::display::JoinPath({folder, solibre::display::kWorkerCommand}));
  auto client = solibre::display::OpenProgram(solibre::display::JoinPath(
      {folder, solibre::display::kTestClientCommand}));
  if (!worker) {
    return std::unexpected(
        Line(solibre::display::kWorkerCommand, worker.error()));
  }
  if (!client) {
    return std::unexpected(
        Line(solibre::display::kTestClientCommand, client.error()));
  }
  return Programs{*std::move(worker), *std::move(client)};
}

}  // namespace

int main() {
  const auto stop = solibre::display::WatchSignals();
  if (!stop) {
    return Fail("signalfd", stop.error());
  }
  if (const auto line = MakeRuntime()) {
    return Report(*line);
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
  auto programs = OpenPrograms();
  if (!programs) {
    return Report(programs.error());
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
      std::move(programs->worker), std::move(programs->client),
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
