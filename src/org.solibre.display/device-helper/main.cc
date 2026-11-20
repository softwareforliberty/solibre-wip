// The device helper: opens the screen and input devices for the core and takes
// them back, and makes the runtime folder (R1 to R6). It holds only
// `CAP_CHOWN` while it makes the folder and binds its socket, then no
// capability at all, and enters path rules and a seccomp allow-list before it
// listens.
#include <solibre/identities.h>
#include <solibre/paths.h>

#include <array>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

#include "core/messages.h"
#include "helper-common/sys/capabilities.h"
#include "helper-common/sys/files.h"
#include "helper-common/sys/path_join.h"
#include "helper-common/sys/serve.h"
#include "helper-common/sys/signals.h"
#include "helper-common/sys/socket.h"
#include "shared/runtime_layout.h"
#include "shared/unique_fd.h"
#include "sys/device_ops.h"
#include "sys/runtime_folder.h"
#include "sys/sandbox.h"
#include "sys/sandbox_folders.h"
#include "sys/service.h"

namespace {

using solibre::display::kLines;
using solibre::display::Power;

// The ids of the identities the runtime folder's table names.
constexpr solibre::display::LayoutIds kIds{
    {SOLIBRE_IDENTITY_DISPLAY_UID, SOLIBRE_IDENTITY_DISPLAY_GID},
    {SOLIBRE_IDENTITY_DISPLAY_WORKER_UID, SOLIBRE_IDENTITY_DISPLAY_WORKER_GID},
    {SOLIBRE_IDENTITY_APP_UID, SOLIBRE_IDENTITY_APP_GID}};

// Prints a line and gives the exit status of a failure.
int Report(std::string_view line) {
  solibre::display::PrintLine(line);
  return 1;
}

int Fail(std::string_view what, int error) {
  return Report(kLines.Failure(what, solibre::display::ErrorText(error)));
}

int Fail(const solibre::display::PrivilegeError &error) {
  return Fail(error.what, error.error);
}

// The line for a socket that cannot be bound (R2): a folder at its path, or
// the call's own failure.
int FailBind(std::string_view path,
             const solibre::display::SocketError &error) {
  return Report(error.kind == solibre::display::SocketError::Kind::kIsAFolder
                    ? kLines.IsAFolder(path)
                    : kLines.CannotCreate(
                          path, solibre::display::ErrorText(error.error)));
}

}  // namespace

// In the order of R2, R5 and R6: the stop signal, `CAP_CHOWN` alone, the
// runtime folder and the socket, `no_new_privs` and no capability, the folders
// of the path rules, the sandbox, and only then listening and serving.
int main() {
  const auto stop = solibre::display::WatchStop();
  if (!stop) {
    return Fail("signalfd", stop.error());
  }
  constexpr std::array<Power, 1> kChown{Power::kChown};
  if (const auto error = solibre::display::KeepOnly(kChown)) {
    return Fail(*error);
  }
  const auto machine =
      solibre::display::OpenFolder(SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE);
  if (!machine) {
    return Fail(SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE, machine.error());
  }
  if (const auto error = solibre::display::MakeRuntimeFolder(
          machine->Get(), SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE,
          solibre::display::RuntimeLayout(kIds))) {
    return Report(error->Message());
  }
  const std::string socket_path =
      solibre::display::JoinPath({SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE,
                                  solibre::display::kDeviceSocketPath});
  const auto listener = solibre::display::BindHelperSocket(socket_path);
  if (!listener) {
    return FailBind(socket_path, listener.error());
  }
  if (const auto error = solibre::display::SetNoNewPrivs()) {
    return Fail(*error);
  }
  if (const auto error = solibre::display::KeepOnly({})) {
    return Fail(*error);
  }
  const auto root = solibre::display::OpenFolder(SOLIBRE_PATH_ROOT);
  if (!root) {
    return Fail(SOLIBRE_PATH_ROOT, root.error());
  }
  const auto folders = solibre::display::OpenSandboxFolders(
      root->Get(), machine->Get(), SOLIBRE_PATH_VIRTUAL_DEVICES);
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
  if (const auto listening = solibre::display::Listen(listener->Get());
      !listening) {
    return Fail("listen", listening.error());
  }
  const auto served =
      solibre::display::Serve(listener->Get(), stop->Get(), kIds.display.uid,
                              service, solibre::display::PrintLine);
  if (!served) {
    // A fatal reaction's lines are printed already (R35); any other end prints
    // its line now.
    return served.error().kind == solibre::display::ServeEnd::Kind::kFatal
               ? 1
               : Fail("serve", served.error().error);
  }
  const auto removed = solibre::display::RemoveFile(socket_path);
  return removed ? 0 : Fail("remove the socket", removed.error());
}
