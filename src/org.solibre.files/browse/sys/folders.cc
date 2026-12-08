#include "folders.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <solibre/paths.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include "core/files_ports.h"

namespace solibre::files {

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

// The entry named `name` of the folder open as `folder`, its kind and size
// from the entry itself, never from what a link points to. One that can't be
// read (it went away since the listing) stays as read: no kind and no size.
Entry EntryOf(int folder, const std::string &name) {
  struct stat info {};
  // The result is the entry's own state; a failure leaves `info` blank, which
  // is `Kind::kOther` and no size.
  static_cast<void>(
      ::fstatat(folder, name.c_str(), &info, AT_SYMLINK_NOFOLLOW));
  return {name, KindOf(info.st_mode), static_cast<std::uint64_t>(info.st_size)};
}

}  // namespace

std::expected<std::vector<Entry>, int> SysFolders::Read(
    const std::string &path) {
  constexpr int kFlags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const int folder = ::open(path.c_str(), kFlags);
  if (folder < 0) {
    return std::unexpected(errno);
  }
  // The stream owns the descriptor from here, and closes it.
  DIR *const stream = ::fdopendir(folder);
  if (stream == nullptr) {
    const int error = errno;
    ::close(folder);
    return std::unexpected(error);
  }
  std::vector<Entry> entries;
  int error = 0;
  while (entries.size() <= kMostEntries) {
    errno = 0;
    const dirent *const found = ::readdir(stream);
    if (found == nullptr) {
      error = errno;
      break;
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-array-to-pointer-decay)
    const std::string name(found->d_name);
    if (name != "." && name != "..") {
      entries.push_back(EntryOf(folder, name));
    }
  }
  ::closedir(stream);
  if (error != 0) {
    return std::unexpected(error);
  }
  return entries;
}

std::string HomeFolder() {
  std::string home = SOLIBRE_PATH_USERS_USER_FMT;
  home.replace(home.find("%s"), 2, SOLIBRE_BUILT_IN_USER);
  return home;
}

std::string FilesBundleFolder() {
  std::string folder =
      SOLIBRE_PATH_SYSTEM_CURRENT_APPLICATIONS_APP_NAME_APP_FMT;
  folder.replace(folder.find("%s"), 2, "files");
  return folder;
}

}  // namespace solibre::files
