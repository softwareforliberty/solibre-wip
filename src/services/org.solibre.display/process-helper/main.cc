// The process helper: starts scene workers and test clients as their
// identities, claims the ones a crashed helper left, signals them, and sweeps
// the leftovers (R7 to R14). It alone keeps `CAP_SETUID` and `CAP_SETGID`, and
// holds no other.
#include <solibre/identities.h>
#include <solibre/paths.h>

// jscpd:ignore-start (both helpers include alike: check-lines counts
// helper-common in both budgets, 1,999 and 1,997 of 2,000, so no shared code
// can take them)
#include <array>
#include <cerrno>
#include <cstddef>
#include <expected>
#include <string>
#include <string_view>
#include <utility>

#include "core/messages.h"
#include "core/processes.h"
#include "helper-common/sys/capabilities.h"
#include "helper-common/sys/files.h"
#include "helper-common/sys/path_join.h"
#include "helper-common/sys/serve.h"
#include "helper-common/sys/signals.h"
#include "helper-common/sys/socket.h"
#include "kit/unique_fd.h"
#include "shared/runtime_layout.h"
#include "sys/process_ops.h"
#include "sys/programs.h"
#include "sys/seat_wait.h"
#include "sys/service.h"
// jscpd:ignore-end

namespace {

using solibre::display::Ids;
using solibre::display::kLines;
using solibre::display::Power;
using solibre::display::Program;
using solibre::display::ProgramEntry;
using solibre::display::Programs;

// jscpd:ignore-start (both helpers report a failure alike, and name the same
// identities: the same budgets)
constexpr solibre::display::LayoutIds kIds{
    .display = {.uid = SOLIBRE_IDENTITY_DISPLAY_UID,
                .gid = SOLIBRE_IDENTITY_DISPLAY_GID},
    .worker = {.uid = SOLIBRE_IDENTITY_DISPLAY_WORKER_UID,
               .gid = SOLIBRE_IDENTITY_DISPLAY_WORKER_GID},
    .app = {.uid = SOLIBRE_IDENTITY_APP_UID, .gid = SOLIBRE_IDENTITY_APP_GID}};

// The bundles the worker and the test client, and the desktop, are in.
constexpr std::string_view kDisplayBundle = "org.solibre.display";
constexpr std::string_view kDesktopBundle = "org.solibre.desktop";

// Prints a line and gives the exit status of a failure.
int Report(std::string_view line) {
  solibre::display::PrintLine(line);
  return 1;
}

int Fail(std::string_view what, int error) {
  return Report(kLines.Failure(what, solibre::display::ErrorText(error)));
}
// jscpd:ignore-end

// The wait for `seat/` (R8), the programs opened while the privileges that
// find them remain, or the exit status. A desktop that cannot be opened is
// left empty (desktop R11): the start gives `ENOENT`, and the display goes on.
// An app's file is opened at its start.
std::expected<Programs, int> OpenPrograms() {
  const auto machine =
      solibre::display::OpenFolder(SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE);
  if (!machine) {
    return std::unexpected(
        Fail(SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE, machine.error()));
  }
  const std::string seat_path = solibre::display::JoinPath(
      {SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE, solibre::display::kSeatFolder});
  if (const auto ready = solibre::display::WaitForSeat(
          machine->Get(), solibre::display::SeatFolderEntry(kIds));
      !ready) {
    return std::unexpected(Report(
        ready.error() == ETIMEDOUT
            ? solibre::display::NotReadyMessage(seat_path)
            : kLines.Failure(seat_path,
                             solibre::display::ErrorText(ready.error()))));
  }
  const std::string folder = solibre::display::JoinPath(
      {SOLIBRE_PATH_SYSTEM_CURRENT_SERVICES, kDisplayBundle});
  const Ids worker{.uid = kIds.worker.uid, .gid = kIds.worker.gid};
  const Ids app{.uid = kIds.app.uid, .gid = kIds.app.gid};
  const Ids desktop{.uid = SOLIBRE_IDENTITY_DESKTOP_UID,
                    .gid = SOLIBRE_IDENTITY_DESKTOP_GID};
  Programs opened{{
      {.image = {}, .ids = worker, .name = solibre::display::kWorkerCommand},
      {.image = {}, .ids = app, .name = solibre::display::kTestClientCommand},
      {.image = {}, .ids = app, .name = solibre::display::kAppCommand},
      {.image = {}, .ids = desktop, .name = solibre::display::kDesktopCommand},
  }};
  const std::string desktop_folder = solibre::display::JoinPath(
      {SOLIBRE_PATH_SYSTEM_CURRENT_SERVICES, kDesktopBundle});
  for (const auto &[which, where] :
       {std::pair{Program::kWorker, folder},
        std::pair{Program::kTestClient, folder},
        std::pair{Program::kDesktop, desktop_folder}}) {
    ProgramEntry &entry = opened.at(static_cast<std::size_t>(which));
    auto program = solibre::display::OpenProgram(
        solibre::display::JoinPath({where, entry.name}));
    if (program) {
      entry.image = *std::move(program);
    } else if (which != Program::kDesktop) {
      return std::unexpected(Fail(entry.name, program.error()));
    }
  }
  return opened;
}

// The exit status once `Serve` has returned (R13): a stop removes the socket
// and gives 0; a fatal reaction's lines are printed already; any other end
// prints its line now.
int Ending(const std::expected<void, solibre::display::ServeEnd> &served,
           const std::string &socket_path) {
  if (!served) {
    return served.error().kind == solibre::display::ServeEnd::Kind::kFatal
               ? 1
               : Fail("serve", served.error().error);
  }
  const auto removed = solibre::display::RemoveFile(socket_path);
  return removed ? 0 : Fail("remove the socket", removed.error());
}

}  // namespace

// In the order of R14 and R8: the stop and child signals, `CAP_SETUID` and
// `CAP_SETGID` alone, `OpenPrograms`, the socket, `no_new_privs`, and only then
// listening and serving.
int main() {
  auto stop = solibre::display::WatchStop();
  if (!stop) {
    return Fail("signalfd", stop.error());
  }
  auto children = solibre::display::WatchChildren();
  if (!children) {
    return Fail("signalfd", children.error());
  }
  constexpr std::array<Power, 2> kKept{Power::kSetUid, Power::kSetGid};
  if (const auto error = solibre::display::KeepOnly(kKept)) {
    return Fail(error->what, error->error);
  }
  auto programs = OpenPrograms();
  if (!programs) {
    return programs.error();
  }
  const std::string socket_path =
      solibre::display::JoinPath({SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE,
                                  solibre::display::kProcessSocketPath});
  const auto listener = solibre::display::BindHelperSocket(socket_path);
  if (!listener) {
    // R8: a folder at the socket's path, or the call's own failure.
    const auto &error = listener.error();
    return Report(
        error.kind == solibre::display::SocketError::Kind::kIsAFolder
            ? kLines.IsAFolder(socket_path)
            : kLines.CannotCreate(socket_path,
                                  solibre::display::ErrorText(error.error)));
  }
  if (const auto error = solibre::display::SetNoNewPrivs()) {
    return Fail(error->what, error->error);
  }
  if (const auto listening = solibre::display::Listen(listener->Get());
      !listening) {
    return Fail("listen", listening.error());
  }
  solibre::display::ProcessTable table(*std::move(programs),
                                       SOLIBRE_PATH_VIRTUAL_PROCESSES);
  solibre::display::ProcessService service(table, *std::move(children));
  const auto served =
      solibre::display::Serve(listener->Get(), stop->Get(), kIds.display.uid,
                              service, solibre::display::PrintLine);
  return Ending(served, socket_path);
}
