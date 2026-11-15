#include "sys/dir_names.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/types.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "kit/unique_fd.h"

namespace solibre::display {

namespace {

// One read of the kernel's records; a folder of more names takes several.
constexpr std::size_t kReadSize = 4096;

// The kernel's records for the folder, as many as fit `size` bytes, or -1.
// musl calls the system call getdents, and glibc, which the gate's tests
// link, getdents64; the records are the same.
ssize_t ReadRecords(int folder, dirent *first, std::size_t size) {
#ifdef __GLIBC__
  return ::getdents64(folder, first, size);
#else
  return ::getdents(folder, first, size);
#endif
}

}  // namespace

std::expected<std::vector<std::string>, int> NamesIn(int folder) {
  // openat is variadic in its C declaration.
  const kit::UniqueFd again(
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
      ::openat(folder, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
  if (!again.Valid()) {
    return std::unexpected(errno);
  }
  alignas(dirent) std::array<char, kReadSize> records{};
  std::vector<std::string> names;
  while (true) {
    // The records are the kernel's, laid one after another.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    auto *first = reinterpret_cast<dirent *>(records.data());
    const ssize_t got = ReadRecords(again.Get(), first, records.size());
    if (got < 0) {
      return std::unexpected(errno);
    }
    if (got == 0) {
      return names;
    }
    for (std::size_t at = 0; at < static_cast<std::size_t>(got);) {
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
      const auto *entry = reinterpret_cast<const dirent *>(&records.at(at));
      const std::string_view name(std::data(entry->d_name));
      if (name != "." && name != "..") {
        names.emplace_back(name);
      }
      at += entry->d_reclen;
    }
  }
}

}  // namespace solibre::display
