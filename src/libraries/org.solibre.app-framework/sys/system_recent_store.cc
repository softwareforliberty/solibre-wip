#include "system_recent_store.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <solibre/app-framework/recent_store.h>
#include <solibre/paths.h>
#include <solibre/toolkit/owned_fd.h>

#include "core/recent_file.h"
#include "kit/edition.h"

namespace solibre::appframework::detail {

namespace {

using toolkit::OwnedFd;

constexpr const char *kFileName = "recent.kdl";
constexpr mode_t kFolderMode = 0700;
constexpr mode_t kFileMode = 0600;
constexpr int kFolderFlags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
// The file is opened without blocking, so a FIFO or a device named
// `recent.kdl` can't hold the app (R26); `fstat` then takes regular files
// alone.
constexpr int kReadFlags = O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC;
constexpr int kWriteFlags =
    O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC;
constexpr std::size_t kChunkBytes = 4096;
// The kernel command line is far shorter than this.
constexpr std::size_t kMostCommandLineBytes = 4096;

enum class Make { kNo, kYes };

// `name` inside the folder `parent`, made when `make` says so and it is
// missing. No link is followed. Invalid when it can't be had.
OwnedFd OpenChild(int parent, const std::string &name, Make make) {
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  OwnedFd child(::openat(parent, name.c_str(), kFolderFlags));
  if (child.Valid() || make == Make::kNo || errno != ENOENT) {
    return child;
  }
  if (::mkdirat(parent, name.c_str(), kFolderMode) != 0 && errno != EEXIST) {
    return {};
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return OwnedFd(::openat(parent, name.c_str(), kFolderFlags));
}

// A new file `name` of mode 0600 in the folder `parent`; invalid when it is
// already there or can't be made.
OwnedFd CreateChild(int parent, const std::string &name) {
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return OwnedFd(::openat(parent, name.c_str(), kWriteFlags, kFileMode));
}

// The folder at the absolute `path`, reached from the root one `openat` at a
// time, the missing ones made when `make` says so, the last included. A `.`
// or `..` step, or a link anywhere, gives an invalid descriptor.
OwnedFd OpenFolder(const std::string &path, Make make) {
  if (!path.starts_with('/')) {
    return {};
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  OwnedFd folder(::open(SOLIBRE_PATH_ROOT, kFolderFlags));
  std::string_view rest = std::string_view(path).substr(1);
  while (folder.Valid() && !rest.empty()) {
    const std::size_t end = rest.find('/');
    const std::string name(rest.substr(0, end));
    rest = end == std::string_view::npos ? std::string_view()
                                         : rest.substr(end + 1);
    if (name == "." || name == "..") {
      return {};
    }
    if (!name.empty()) {
      folder = OpenChild(folder.Get(), name, make);
    }
  }
  return folder;
}

// Whether the folder `fd` belongs to `owner`.
bool OwnedBy(int fd, uid_t owner) {
  struct stat info {};
  return ::fstat(fd, &info) == 0 && info.st_uid == owner;
}

// Everything `fd` holds up to one byte more than the most the recent file
// may hold, which `ParseRecent` then refuses.
std::string ReadUpToTheLimit(int fd) {
  std::string text;
  std::array<char, kChunkBytes> chunk{};
  while (text.size() <= kMostRecentFileBytes) {
    const ssize_t got = ::read(fd, chunk.data(), chunk.size());
    if (got < 0 && errno == EINTR) {
      continue;
    }
    if (got <= 0) {
      break;
    }
    text.append(chunk.data(), static_cast<std::size_t>(got));
  }
  return text;
}

// Writes all of `text` to `fd` and has it reach the disk.
bool WriteAll(int fd, std::string_view text) {
  while (!text.empty()) {
    const ssize_t put = ::write(fd, text.data(), text.size());
    if (put < 0 && errno == EINTR) {
      continue;
    }
    if (put <= 0) {
      return false;
    }
    text.remove_prefix(static_cast<std::size_t>(put));
  }
  return ::fsync(fd) == 0;
}

}  // namespace

SystemRecentStore::SystemRecentStore(std::string folder, uid_t owner)
    : folder_(std::move(folder)), owner_(owner) {}

std::vector<std::string> SystemRecentStore::Load() {
  const OwnedFd folder = OpenFolder(folder_, Make::kNo);
  if (!folder.Valid() || !OwnedBy(folder.Get(), owner_)) {
    return {};
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const OwnedFd file(::openat(folder.Get(), kFileName, kReadFlags));
  struct stat info {};
  if (!file.Valid() || ::fstat(file.Get(), &info) != 0 ||
      !S_ISREG(info.st_mode)) {
    return {};
  }
  return ParseRecent(ReadUpToTheLimit(file.Get()));
}

bool SystemRecentStore::Store(const std::vector<std::string> &paths) {
  const std::optional<std::string> text = FormatRecent(paths);
  if (!text) {
    return false;
  }
  const OwnedFd folder = OpenFolder(folder_, Make::kYes);
  if (!folder.Valid() || !OwnedBy(folder.Get(), owner_)) {
    return false;
  }
  const std::string temporary =
      std::string(kFileName) + "." + std::to_string(::getpid()) + ".new";
  // A leftover of a run that was killed; `O_EXCL` below would refuse it.
  ::unlinkat(folder.Get(), temporary.c_str(), 0);
  {
    const OwnedFd file = CreateChild(folder.Get(), temporary);
    if (!file.Valid() || !WriteAll(file.Get(), *text)) {
      ::unlinkat(folder.Get(), temporary.c_str(), 0);
      return false;
    }
  }
  // POSIX declares renameat in <stdio.h>, which <cstdio> brings.
  // NOLINTBEGIN(misc-include-cleaner)
  const int renamed =
      ::renameat(folder.Get(), temporary.c_str(), folder.Get(), kFileName);
  // NOLINTEND(misc-include-cleaner)
  if (renamed != 0) {
    ::unlinkat(folder.Get(), temporary.c_str(), 0);
  }
  return renamed == 0;
}

std::string StateFolder(std::string_view edition, std::string_view app_id) {
  std::string path =
      SOLIBRE_PATH_USERS_USER_LIBRARY_STATE_EDITIONS_EDITION_ID_BUNDLE_FMT;
  for (const std::string_view value :
       {std::string_view(SOLIBRE_BUILT_IN_USER), edition, app_id}) {
    path.replace(path.find("%s"), 2, value);
  }
  return path;
}

std::unique_ptr<RecentStore> MakeStateRecentStore(std::string_view edition,
                                                  std::string_view app_id) {
  return std::make_unique<SystemRecentStore>(StateFolder(edition, app_id),
                                             ::geteuid());
}

std::string EditionInFile(const std::string &path) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const OwnedFd file(::open(path.c_str(), O_RDONLY | O_CLOEXEC));
  if (!file.Valid()) {
    return {};
  }
  std::array<char, kMostCommandLineBytes> text{};
  const ssize_t got = ::read(file.Get(), text.data(), text.size());
  return got > 0 ? kit::EditionOf(std::string_view(
                       text.data(), static_cast<std::size_t>(got)))
                 : std::string();
}

std::string SystemEdition() {
  return EditionInFile(std::string(SOLIBRE_PATH_VIRTUAL_PROCESSES) + '/' +
                       "cmdline");
}

}  // namespace solibre::appframework::detail
