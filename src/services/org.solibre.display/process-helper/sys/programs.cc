#include "sys/programs.h"

#include <fcntl.h>
#include <linux/openat2.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <expected>
#include <string>
#include <utility>

#include "kit/unique_fd.h"

namespace solibre::display {

std::expected<kit::UniqueFd, int> OpenProgram(const std::string &path,
                                              std::uint64_t resolve) {
  const open_how how{
      .flags = O_PATH | O_CLOEXEC, .mode = 0, .resolve = resolve};
  // syscall is variadic in its C declaration.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg,google-runtime-int)
  kit::UniqueFd file(static_cast<int>(
      ::syscall(SYS_openat2, AT_FDCWD, path.c_str(), &how, sizeof how)));
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg,google-runtime-int)
  if (!file.Valid()) {
    return std::unexpected(errno);
  }
  struct stat info {};
  return ::fstat(file.Get(), &info) == 0 && S_ISREG(info.st_mode)
             ? std::expected<kit::UniqueFd, int>(std::move(file))
             : std::unexpected(EACCES);
}

}  // namespace solibre::display
