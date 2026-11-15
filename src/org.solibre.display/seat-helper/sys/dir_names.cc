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

#include "shared/unique_fd.h"

namespace solibre::display {

namespace {

// One read of the kernel's records; a folder of more names takes several.
constexpr std::size_t kReadSize = 4096;

}  // namespace

std::expected<std::vector<std::string>, int> NamesIn(int folder) {
  // openat is variadic in its C declaration.
  const UniqueFd again(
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
    const ssize_t got = ::getdents64(again.Get(), first, records.size());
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
