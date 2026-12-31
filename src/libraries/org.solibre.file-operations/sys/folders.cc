#include <solibre/file-operations/system.h>

#include <dirent.h>
#include <fcntl.h>
#include <stdlib.h>  // NOLINT(modernize-deprecated-headers): realpath
#include <sys/stat.h>
#include <unistd.h>

#include <solibre/paths.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <expected>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <solibre/file-operations/ports.h>
#include "descriptors.h"
#include "kit/unique_fd.h"

namespace solibre::fileoperations {

namespace {

Kind KindOf(mode_t mode) {
  if (S_ISDIR(mode)) {
    return Kind::kFolder;
  }
  if (S_ISREG(mode)) {
    return Kind::kDocument;
  }
  return S_ISLNK(mode) ? Kind::kLink : Kind::kOther;
}

// The permission bits of a mode: the access bits, setuid, setgid and sticky.
constexpr mode_t kPermissionBits = 07777;

// The entry named `name` of the folder open as `folder`, its kind, size,
// modified time and mode from the entry itself, never from what a link points
// to. One that can't be read (it went away since the listing) stays as read:
// no kind, no size and no time.
Entry EntryOf(int folder, const std::string &name) {
  struct stat info {};
  // A failure leaves `info` blank, which is `Kind::kOther` and no size.
  if (::fstatat(folder, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0) {
    return {.name = name};
  }
  // jscpd:ignore-start (the stat fields of an entry, as a described entry takes
  // them)
  return {.name = name,
          .kind = KindOf(info.st_mode),
          .size = static_cast<std::uint64_t>(info.st_size),
          .modified = static_cast<std::int64_t>(info.st_mtim.tv_sec),
          .mode = static_cast<std::uint32_t>(info.st_mode & kPermissionBits)};
  // jscpd:ignore-end
}

// Opens the folder at `path` as a stream, never through a link.
std::expected<UniqueDir, int> OpenStream(const std::string &path) {
  constexpr int kFlags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  kit::UniqueFd folder(::open(path.c_str(), kFlags));
  if (!folder.Valid()) {
    return std::unexpected(errno);
  }
  return StreamOf(std::move(folder));
}

// Calls `visit(folder, name)` with the descriptor of the folder at `path` and
// each name in it but "." and "..", for as long as it returns true. Gives the
// errno of what failed.
template <typename Visit>
std::expected<void, int> EachName(const std::string &path, Visit visit) {
  const auto opened = OpenStream(path);
  if (!opened) {
    return std::unexpected(opened.error());
  }
  DIR *const stream = opened->get();
  const int folder = ::dirfd(stream);
  int error = 0;
  bool more = true;
  while (more) {
    errno = 0;
    const dirent *const found = ::readdir(stream);
    if (found == nullptr) {
      error = errno;
      break;
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-array-to-pointer-decay)
    const std::string name(found->d_name);
    if (name != "." && name != "..") {
      more = visit(folder, name);
    }
  }
  if (error != 0) {
    return std::unexpected(error);
  }
  return {};
}

}  // namespace

std::expected<std::vector<Entry>, int> SysFolders::Read(
    const std::string &path) {
  std::vector<Entry> entries;
  const auto read =
      EachName(path, [&entries](int folder, const std::string &name) {
        entries.push_back(EntryOf(folder, name));
        return entries.size() <= kMostEntries;
      });
  if (!read) {
    return std::unexpected(read.error());
  }
  return entries;
}

std::expected<std::size_t, int> SysFolders::Count(const std::string &path,
                                                  bool dot_names,
                                                  std::size_t limit) {
  std::size_t count = 0;
  const auto read = EachName(
      path,
      [&count, dot_names, limit](int /*folder*/, const std::string &name) {
        if (dot_names || !name.starts_with('.')) {
          ++count;
        }
        return count <= limit;
      });
  if (!read) {
    return std::unexpected(read.error());
  }
  return count;
}

// clock_gettime and its clocks are in <time.h>, which <ctime> includes; the
// check wants glibc's bits/ headers.
// NOLINTBEGIN(misc-include-cleaner)
std::uint64_t SysClock::Steady() const {
  constexpr std::uint64_t kMillisecondsPerSecond = 1000;
  constexpr std::uint64_t kNanosecondsPerMillisecond = 1000000;
  timespec now{};
  ::clock_gettime(CLOCK_MONOTONIC, &now);
  return (static_cast<std::uint64_t>(now.tv_sec) * kMillisecondsPerSecond) +
         (static_cast<std::uint64_t>(now.tv_nsec) / kNanosecondsPerMillisecond);
}

std::int64_t SysClock::Utc() const {
  timespec now{};
  ::clock_gettime(CLOCK_REALTIME, &now);
  return static_cast<std::int64_t>(now.tv_sec);
}
// NOLINTEND(misc-include-cleaner)

std::expected<Resolved, int> SysFolders::Resolve(const std::string &path) {
  // The one call that follows links, which Go to Folder asks for. With no
  // buffer given, it allocates one of the size the path needs.
  // flawfinder: ignore
  char *const found = ::realpath(path.c_str(), nullptr);
  const std::unique_ptr<char, decltype(&std::free)> real(found, &std::free);
  if (!real) {
    return std::unexpected(errno);
  }
  struct stat info {};
  if (::stat(real.get(), &info) != 0) {
    return std::unexpected(errno);
  }
  return Resolved{.path = std::string(real.get()),
                  .folder = S_ISDIR(info.st_mode)};
}

bool SysFolders::Writable(const std::string &path) {
  // Making, renaming and removing an entry needs write and search permission
  // on the folder; a path that isn't a folder or doesn't exist fails.
  return ::faccessat(AT_FDCWD, path.c_str(), W_OK | X_OK, 0) == 0;
}

std::string HomeFolder() {
  std::string home = SOLIBRE_PATH_USERS_USER_FMT;
  home.replace(home.find("%s"), 2, SOLIBRE_BUILT_IN_USER);
  return home;
}

std::string TrashFolder() {
  std::string trash = SOLIBRE_PATH_USERS_USER_LIBRARY_TRASH_FMT;
  trash.replace(trash.find("%s"), 2, SOLIBRE_BUILT_IN_USER);
  return trash;
}

}  // namespace solibre::fileoperations
