#include "sys/device_ops.h"

#include <drm/drm.h>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/openat2.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "core/connection.h"
#include "core/policy.h"
#include "helper-common/sys/path_join.h"
#include "kit/unique_fd.h"
#include "shared/devices.h"
#include "sys/sandbox_folders.h"

namespace solibre::display {

namespace {

// The type `ioctl` takes its request as: `int` in musl, `unsigned long` in
// glibc, which the tests are built with. Display-core's `sys/drm.cc` has the
// same lines, as the two programs share only `shared/`; keep them alike.
template <typename Request>
[[maybe_unused]] Request RequestTypeOf(int (*)(int, Request, ...));
using IoctlRequest = decltype(RequestTypeOf(&::ioctl));

}  // namespace

std::uint32_t TakeBackRequest(DeviceKind kind) {
  // The request codes are macros that expand to casts and arithmetic.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-cstyle-cast,hicpp-signed-bitwise)
  return kind == DeviceKind::kInput
             ? static_cast<std::uint32_t>(EVIOCREVOKE)
             : static_cast<std::uint32_t>(DRM_IOCTL_DROP_MASTER);
  // NOLINTEND(cppcoreguidelines-pro-type-cstyle-cast,hicpp-signed-bitwise)
}

DeviceTable::DeviceTable(int root_fd, std::string_view kernel_folder,
                         std::string_view devices_folder,
                         const SandboxFolders &folders)
    : root_fd_(root_fd),
      devices_folder_(devices_folder),
      folders_(&folders),
      lookup_(root_fd, kernel_folder) {}

std::expected<std::optional<std::string>, int> DeviceTable::ReadLink(
    std::string_view path) const {
  return lookup_.ReadLink(path);
}

std::expected<DeviceFacts, int> DeviceTable::Describe(std::string_view path) {
  return lookup_.Describe(path);
}

std::expected<int, OpenRefused> DeviceTable::Open(DeviceHandle handle,
                                                  const DeviceFacts &facts,
                                                  DeviceKind kind,
                                                  std::uint32_t flags) {
  // The kernel keeps the open inside the devices folder, and refuses a link.
  // openat and syscall are variadic in their C declarations.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const kit::UniqueFd folder(
      ::openat(root_fd_, std::string(RelativeToRoot(devices_folder_)).c_str(),
               O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
  open_how how{
      .flags = static_cast<std::uint64_t>(flags) | O_CLOEXEC | O_NOCTTY,
      .mode = 0,
      .resolve = RESOLVE_BENEATH | RESOLVE_NO_SYMLINKS | RESOLVE_NO_MAGICLINKS};
  const std::string below(
      RelativeToRoot(facts.path.substr(devices_folder_.size())));
  kit::UniqueFd fd(static_cast<int>(
      ::syscall(SYS_openat2, folder.Get(), below.c_str(), &how, sizeof(how))));
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (!fd.Valid()) {
    const int error = errno;
    // A rule is bound to its folder's inode: an open the rules refuse in a
    // folder made after the start says so (R35).
    return std::unexpected(OpenRefused{
        .error = error,
        .made_later = error == EACCES ? FolderMadeLater(*folders_, facts.path)
                                      : std::nullopt});
  }
  struct stat info {};
  if (::fstat(fd.Get(), &info) != 0) {
    return std::unexpected(
        OpenRefused{.error = errno, .made_later = std::nullopt});
  }
  if (!S_ISCHR(info.st_mode) || info.st_rdev != facts.rdev) {
    return std::unexpected(
        OpenRefused{.error = ENODEV, .made_later = std::nullopt});
  }
  const int descriptor = fd.Get();
  held_.emplace(handle,
                Held{.fd = std::move(fd), .kind = kind, .path = facts.path});
  return descriptor;
}

std::optional<TakeBackFailure> DeviceTable::TakeBack(DeviceHandle handle) {
  return TakeBackOne(handle);
}

std::optional<TakeBackFailure> DeviceTable::TakeBackOne(DeviceHandle handle) {
  const auto found = held_.find(handle);
  if (found == held_.end()) {
    return std::nullopt;
  }
  std::optional<TakeBackFailure> failure;
  const auto request =
      static_cast<IoctlRequest>(TakeBackRequest(found->second.kind));
  // ioctl is variadic in its C declaration, and both requests take no argument.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (::ioctl(found->second.fd.Get(), request, 0) != 0) {
    failure = TakeBackFailure{.path = found->second.path, .error = errno};
  }
  held_.erase(found);
  return failure;
}

}  // namespace solibre::display
