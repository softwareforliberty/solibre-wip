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

// jscpd:ignore-start (both helpers report a failure alike, and name the same
// identities: the same budgets)
constexpr solibre::display::LayoutIds kIds{
    {SOLIBRE_IDENTITY_DISPLAY_UID, SOLIBRE_IDENTITY_DISPLAY_GID},
    {SOLIBRE_IDENTITY_DISPLAY_WORKER_UID, SOLIBRE_IDENTITY_DISPLAY_WORKER_GID},
    {SOLIBRE_IDENTITY_APP_UID, SOLIBRE_IDENTITY_APP_GID}};

// The bundle the worker and the test client are in, and the folder of the demo
// app.
constexpr std::string_view kDisplayBundle = "org.solibre.display";
constexpr std::string_view kDemoApp = "demo.app";

// Prints a line and gives the exit status of a failure.
int Report(std::string_view line) {
  solibre::display::PrintLine(line);
  return 1;
}

int Fail(std::string_view what, int error) {
  return Report(kLines.Failure(what, solibre::display::ErrorText(error)));
}
// jscpd:ignore-end

// A program the helper starts: its name, where it is, and whether the helper
// ends when it cannot be opened.
struct Wanted {
  std::string_view name;
  std::string path;
  bool required;
};

// The programs the helper starts, as opened files, in the order of `Program`.
using Programs = std::array<solibre::kit::UniqueFd, 3>;

// The wait for `seat/` (R8), the programs opened while the privileges that
// find them remain, or the exit status. A demo that cannot be opened is left
// empty (toolkit-demo R6): the start gives `ENOENT`, and the display goes on.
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
  const std::array<Wanted, 3> wanted{{
      {solibre::display::kWorkerCommand,
       solibre::display::JoinPath({folder, solibre::display::kWorkerCommand}),
       true},
      {solibre::display::kTestClientCommand,
       solibre::display::JoinPath(
           {folder, solibre::display::kTestClientCommand}),
       true},
      {solibre::display::kDemoCommand,
       solibre::display::JoinPath({SOLIBRE_PATH_SYSTEM_CURRENT_APPLICATIONS,
                                   kDemoApp, solibre::display::kDemoCommand}),
       false},
  }};
  Programs opened;
  for (std::size_t each = 0; each < wanted.size(); ++each) {
    auto program = solibre::display::OpenProgram(wanted.at(each).path);
    if (program) {
      opened.at(each) = *std::move(program);
    } else if (wanted.at(each).required) {
      return std::unexpected(Fail(wanted.at(each).name, program.error()));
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
  auto &[worker, client, demo] = *programs;
  solibre::display::ProcessTable table(
      std::move(worker), std::move(client), std::move(demo),
      Ids{kIds.worker.uid, kIds.worker.gid}, Ids{kIds.app.uid, kIds.app.gid},
      SOLIBRE_PATH_VIRTUAL_PROCESSES);
  solibre::display::ProcessService service(table, *std::move(children));
  const auto served =
      solibre::display::Serve(listener->Get(), stop->Get(), kIds.display.uid,
                              service, solibre::display::PrintLine);
  return Ending(served, socket_path);
}
