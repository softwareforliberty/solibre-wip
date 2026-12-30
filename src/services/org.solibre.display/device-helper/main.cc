// The device helper: opens the screen and input devices for the core and takes
// them back, and makes the runtime folder (R1 to R6). It holds only
// `CAP_CHOWN` while it makes the folder and binds its socket, then no
// capability at all, and enters path rules and a seccomp allow-list before it
// listens.
#include <solibre/identities.h>
#include <solibre/paths.h>

// jscpd:ignore-start (both helpers include alike: check-lines counts
// helper-common in both budgets, 1,999 and 1,997 of 2,000, so no shared code
// can take them)
#include <array>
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
#include "sys/device_ops.h"
#include "sys/runtime_folder.h"
#include "sys/sandbox.h"
#include "sys/sandbox_folders.h"
#include "sys/service.h"
// jscpd:ignore-end

namespace {

using solibre::display::kLines;
using solibre::display::Power;

// jscpd:ignore-start (both helpers report a failure alike, and name the same
// identities: the same budgets)

// The ids of the identities the runtime folder's table names.
constexpr solibre::display::LayoutIds kIds{
    .display = {.uid = SOLIBRE_IDENTITY_DISPLAY_UID,
                .gid = SOLIBRE_IDENTITY_DISPLAY_GID},
    .worker = {.uid = SOLIBRE_IDENTITY_DISPLAY_WORKER_UID,
               .gid = SOLIBRE_IDENTITY_DISPLAY_WORKER_GID},
    .app = {.uid = SOLIBRE_IDENTITY_APP_UID, .gid = SOLIBRE_IDENTITY_APP_GID}};

// Prints a line and gives the exit status of a failure.
int Report(std::string_view line) {
  solibre::display::PrintLine(line);
  return 1;
}

int Fail(std::string_view what, int error) {
  return Report(kLines.Failure(what, solibre::display::ErrorText(error)));
}
// jscpd:ignore-end

// What the helper holds once its folder is made and its socket is bound: the
// stop signal, the machine runtime folder, the listener and its path.
struct Bound {
  solibre::kit::UniqueFd stop;
  solibre::kit::UniqueFd machine;
  solibre::kit::UniqueFd listener;
  std::string socket_path;
};

// In the order of R2 and R5: the stop signal, `CAP_CHOWN` alone, the runtime
// folder and the socket, then `no_new_privs` and no capability; or the exit
// status.
std::expected<Bound, int> MakeFolderAndBind() {
  auto stop = solibre::display::WatchStop();
  if (!stop) {
    return std::unexpected(Fail("signalfd", stop.error()));
  }
  constexpr std::array<Power, 1> kChown{Power::kChown};
  if (const auto error = solibre::display::KeepOnly(kChown)) {
    return std::unexpected(Fail(error->what, error->error));
  }
  auto machine =
      solibre::display::OpenFolder(SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE);
  if (!machine) {
    return std::unexpected(
        Fail(SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE, machine.error()));
  }
  if (const auto error = solibre::display::MakeRuntimeFolder(
          machine->Get(), SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE,
          solibre::display::RuntimeLayout(kIds))) {
    return std::unexpected(Report(error->Message()));
  }
  std::string path =
      solibre::display::JoinPath({SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE,
                                  solibre::display::kDeviceSocketPath});
  auto listener = solibre::display::BindHelperSocket(path);
  if (!listener) {
    return std::unexpected(Report(
        listener.error().kind == solibre::display::SocketError::Kind::kIsAFolder
            ? kLines.IsAFolder(path)
            : kLines.CannotCreate(
                  path, solibre::display::ErrorText(listener.error().error))));
  }
  if (const auto error = solibre::display::SetNoNewPrivs()) {
    return std::unexpected(Fail(error->what, error->error));
  }
  if (const auto error = solibre::display::KeepOnly({})) {
    return std::unexpected(Fail(error->what, error->error));
  }
  return Bound{.stop = *std::move(stop),
               .machine = *std::move(machine),
               .listener = *std::move(listener),
               .socket_path = std::move(path)};
}

}  // namespace

// The helper's order: `MakeFolderAndBind`, the folders of the path rules, the
// sandbox, and only then listening and serving (R5, R6).
int main() {
  const auto bound = MakeFolderAndBind();
  if (!bound) {
    return bound.error();
  }
  const auto root = solibre::display::OpenFolder(SOLIBRE_PATH_ROOT);
  if (!root) {
    return Fail(SOLIBRE_PATH_ROOT, root.error());
  }
  const auto folders = solibre::display::OpenSandboxFolders(
      root->Get(), bound->machine.Get(), SOLIBRE_PATH_VIRTUAL_DEVICES);
  if (!folders) {
    return Fail("path rules", folders.error());
  }
  solibre::display::DeviceTable devices(root->Get(),
                                        SOLIBRE_PATH_VIRTUAL_KERNEL,
                                        SOLIBRE_PATH_VIRTUAL_DEVICES, *folders);
  solibre::display::DeviceService service(devices,
                                          SOLIBRE_PATH_VIRTUAL_DEVICES);
  if (const auto entered = solibre::display::EnterSandbox(*folders); !entered) {
    return Fail("sandbox", entered.error());
  }
  if (const auto listening = solibre::display::Listen(bound->listener.Get());
      !listening) {
    return Fail("listen", listening.error());
  }
  const auto served = solibre::display::Serve(
      bound->listener.Get(), bound->stop.Get(), kIds.display.uid, service,
      solibre::display::PrintLine);
  if (!served) {
    // A fatal reaction's lines are printed already (R35); any other end prints
    // its line now.
    return served.error().kind == solibre::display::ServeEnd::Kind::kFatal
               ? 1
               : Fail("serve", served.error().error);
  }
  const auto removed = solibre::display::RemoveFile(bound->socket_path);
  return removed ? 0 : Fail("remove the socket", removed.error());
}
