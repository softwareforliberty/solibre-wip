#include "file_icons.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/icons.h"
#include "kit/unique_fd.h"

namespace solibre::toolkit::detail {

namespace {

// The file's bytes, or nothing when it is over the limit or can't be read.
std::optional<std::vector<std::uint8_t>> ReadAll(int file) {
  // One byte past the limit is read, so a file that grew since `fstat` is
  // seen to be too big.
  std::vector<std::uint8_t> bytes(kMaxIconBytes + 1);
  std::size_t have = 0;
  while (have < bytes.size()) {
    const std::span<std::uint8_t> rest = std::span(bytes).subspan(have);
    const ssize_t got = ::read(file, rest.data(), rest.size());
    if (got < 0 && errno == EINTR) {
      continue;
    }
    if (got < 0) {
      return std::nullopt;
    }
    if (got == 0) {
      break;
    }
    have += static_cast<std::size_t>(got);
  }
  if (have > kMaxIconBytes) {
    return std::nullopt;
  }
  bytes.resize(have);
  return bytes;
}

}  // namespace

std::optional<std::vector<std::uint8_t>> FileIcons::Read(
    const std::string &path) {
  // open is variadic in its C declaration.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const kit::UniqueFd file(
      ::open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (!file.Valid()) {
    return std::nullopt;
  }
  struct stat info {};
  if (::fstat(file.Get(), &info) != 0 || !S_ISREG(info.st_mode) ||
      static_cast<std::size_t>(info.st_size) > kMaxIconBytes) {
    return std::nullopt;
  }
  return ReadAll(file.Get());
}

}  // namespace solibre::toolkit::detail
