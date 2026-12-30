#include "sys/lookup.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

#include "core/policy.h"
#include "helper-common/sys/path_join.h"

namespace solibre::display {

namespace {

// The longest link target read.
constexpr std::size_t kMaxTarget = 4096;

// The name after the last slash of a link's target.
std::string_view LastComponent(std::string_view target) {
  while (target.ends_with('/')) {
    target.remove_suffix(1);
  }
  return target.substr(target.rfind('/') + 1);
}

// The last component of a link's target, or nothing when there is no link.
std::optional<std::string> LinkName(
    const std::expected<std::optional<std::string>, int> &link) {
  if (!link) {
    return std::nullopt;
  }
  const std::optional<std::string> &target = *link;
  return target ? std::optional(std::string(LastComponent(*target)))
                : std::nullopt;
}

}  // namespace

Lookup::Lookup(int root_fd, std::string_view kernel_folder)
    : root_fd_(root_fd), kernel_folder_(kernel_folder) {}

std::expected<std::optional<std::string>, int> Lookup::ReadLink(
    std::string_view path) const {
  const std::string relative(RelativeToRoot(path));
  std::array<char, kMaxTarget> target{};
  const ssize_t length =
      ::readlinkat(root_fd_, relative.c_str(), target.data(), target.size());
  if (length == -1) {
    const int error = errno;
    if (error == EINVAL) {
      return std::nullopt;
    }
    return std::unexpected(error);
  }
  if (static_cast<std::size_t>(length) == target.size()) {
    return std::unexpected(ENAMETOOLONG);
  }
  return std::string(target.data(), static_cast<std::size_t>(length));
}

std::expected<DeviceFacts, int> Lookup::Describe(std::string_view path) const {
  const std::string relative(RelativeToRoot(path));
  struct stat info {};
  if (::fstatat(root_fd_, relative.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0) {
    return std::unexpected(errno);
  }
  DeviceFacts facts;
  facts.path = std::string(path);
  facts.character_device = S_ISCHR(info.st_mode);
  facts.rdev = info.st_rdev;
  if (!facts.character_device) {
    return facts;
  }
  const std::string device_number = std::to_string(major(info.st_rdev)) + ":" +
                                    std::to_string(minor(info.st_rdev));
  const std::string char_link =
      JoinPath({kernel_folder_, "dev", "char", device_number});
  const std::optional<std::string> sysname = LinkName(ReadLink(char_link));
  const std::optional<std::string> subsystem =
      LinkName(ReadLink(JoinPath({char_link, "subsystem"})));
  if (sysname && subsystem) {
    facts.link = DeviceLink{.subsystem = *subsystem, .sysname = *sysname};
  }
  return facts;
}

}  // namespace solibre::display
