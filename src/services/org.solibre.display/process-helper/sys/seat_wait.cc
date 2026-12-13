#include "sys/seat_wait.h"

#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>

#include <cerrno>
#include <chrono>
#include <expected>
#include <string>

#include "shared/runtime_layout.h"

namespace solibre::display {

namespace {

constexpr int kEveryMillis = 100;
// The permission bits and the set-id and sticky bits of a mode.
constexpr mode_t kModeBits = 07777;

}  // namespace

std::expected<void, int> WaitForSeat(int machine_fd, const LayoutEntry &seat,
                                     std::chrono::milliseconds total) {
  const std::string path(seat.path);
  const auto deadline = std::chrono::steady_clock::now() + total;
  while (true) {
    struct stat info {};
    if (::fstatat(machine_fd, path.c_str(), &info, AT_SYMLINK_NOFOLLOW) == 0) {
      if (S_ISDIR(info.st_mode) && info.st_uid == seat.uid &&
          info.st_gid == seat.gid && (info.st_mode & kModeBits) == seat.mode) {
        return {};
      }
    } else if (errno != ENOENT) {
      return std::unexpected(errno);
    }
    if (std::chrono::steady_clock::now() >= deadline) {
      return std::unexpected(ETIMEDOUT);
    }
    // The kernel's header gives the function; include-cleaner cannot see it.
    ::poll(nullptr, 0, kEveryMillis);  // NOLINT(misc-include-cleaner)
  }
}

}  // namespace solibre::display
