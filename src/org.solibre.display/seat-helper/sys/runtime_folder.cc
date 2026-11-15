#include "sys/runtime_folder.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/messages.h"
#include "shared/runtime_layout.h"
#include "shared/unique_fd.h"
#include "sys/path_join.h"

namespace solibre::display {

namespace {

// A folder made first is readable by its owner alone until its table mode is
// set.
constexpr mode_t kPrivateMode = 0700;

constexpr std::size_t kMaxEmptyDepth = 16;

// The names inside a folder, other than "." and "..", or the errno.
// Descriptors are closed on every path: the duplicate by `again` until
// `fdopendir` owns it.
int NamesIn(int folder, std::vector<std::string> &names) {
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  UniqueFd again(::openat(folder, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
  if (!again.Valid()) {
    return errno;
  }
  DIR *dir = ::fdopendir(again.Get());
  if (dir == nullptr) {
    return errno;
  }
  static_cast<void>(again.Release());
  int error = 0;
  while (true) {
    errno = 0;
    const dirent *entry = ::readdir(dir);
    if (entry == nullptr) {
      error = errno;
      break;
    }
    const std::string name(std::data(entry->d_name));
    if (name != "." && name != "..") {
      names.push_back(name);
    }
  }
  ::closedir(dir);
  return error;
}

// A folder being emptied: its descriptor (owned unless it is the first), its
// name in the folder above, and the names still to remove.
// Removes everything inside `folder`, folders and their contents included,
// never following a link. Gives the errno of the first failure, or 0. The
// depth it will go to is bounded by `levels`, which is what makes the
// recursion safe on a tree somebody else controls.
// NOLINTNEXTLINE(misc-no-recursion)
int EmptyFolder(int folder, std::size_t levels) {
  std::vector<std::string> names;
  if (const int error = NamesIn(folder, names); error != 0) {
    return error;
  }
  for (const std::string &name : names) {
    if (::unlinkat(folder, name.c_str(), 0) == 0) {
      continue;
    }
    if (errno != EISDIR) {
      return errno;
    }
    if (levels == 0) {
      return ELOOP;
    }
    // openat is variadic in its C declaration.
    const UniqueFd inner(
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
        ::openat(folder, name.c_str(),
                 O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    if (!inner.Valid()) {
      return errno;
    }
    if (const int error = EmptyFolder(inner.Get(), levels - 1); error != 0) {
      return error;
    }
    if (::unlinkat(folder, name.c_str(), AT_REMOVEDIR) != 0) {
      return errno;
    }
  }
  return 0;
}

class Maker {
 public:
  Maker(int root_fd, std::string_view root_path)
      : root_fd_(root_fd), root_path_(root_path) {}

  std::optional<RuntimeFolderError> Make(const LayoutEntry &entry);

 private:
  [[nodiscard]] std::string FullPath(std::string_view relative) const {
    return JoinPath({root_path_, relative});
  }
  [[nodiscard]] RuntimeFolderError Failure(RuntimeFolderError::Kind kind,
                                           std::string_view relative,
                                           int error) const {
    return RuntimeFolderError{kind, FullPath(relative), error};
  }
  // The descriptor of a folder made earlier, or -1.
  [[nodiscard]] int FolderFd(std::string_view relative) const {
    if (relative.empty()) {
      return root_fd_;
    }
    const auto found = folders_.find(std::string(relative));
    return found == folders_.end() ? -1 : found->second.Get();
  }
  std::optional<RuntimeFolderError> MakeFolder(const LayoutEntry &entry,
                                               int parent);
  std::optional<RuntimeFolderError> ClearSocket(const LayoutEntry &entry,
                                                int parent);

  int root_fd_;
  std::string root_path_;
  std::map<std::string, UniqueFd> folders_;
};

std::optional<RuntimeFolderError> Maker::Make(const LayoutEntry &entry) {
  if (entry.kind == EntryKind::kFile) {
    return std::nullopt;
  }
  const int parent =
      FolderFd(std::filesystem::path(entry.path).parent_path().string());
  if (parent == -1) {
    return Failure(RuntimeFolderError::Kind::kCannotCreate, entry.path, ENOENT);
  }
  return entry.kind == EntryKind::kFolder ? MakeFolder(entry, parent)
                                          : ClearSocket(entry, parent);
}

// Creates the folder if it is missing, opens it without following a link, and
// sets its owner and mode through the descriptor.
std::optional<RuntimeFolderError> Maker::MakeFolder(const LayoutEntry &entry,
                                                    int parent) {
  const std::string name =
      std::filesystem::path(entry.path).filename().string();
  if (::mkdirat(parent, name.c_str(), kPrivateMode) != 0 && errno != EEXIST) {
    return Failure(RuntimeFolderError::Kind::kCannotCreate, entry.path, errno);
  }
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  UniqueFd folder(::openat(parent, name.c_str(),
                           O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
  if (!folder.Valid()) {
    const int error = errno;
    // O_DIRECTORY with O_NOFOLLOW gives ENOTDIR for a link, and not ELOOP.
    const bool in_the_way = error == ENOTDIR;
    return Failure(in_the_way ? RuntimeFolderError::Kind::kNotAFolder
                              : RuntimeFolderError::Kind::kCannotCreate,
                   entry.path, error);
  }
  if (::fchown(folder.Get(), entry.uid, entry.gid) != 0 ||
      ::fchmod(folder.Get(), entry.mode) != 0) {
    return Failure(RuntimeFolderError::Kind::kCannotCreate, entry.path, errno);
  }
  if (entry.emptied) {
    if (const int error = EmptyFolder(folder.Get(), kMaxEmptyDepth);
        error != 0) {
      return Failure(RuntimeFolderError::Kind::kCannotCreate, entry.path,
                     error);
    }
  }
  folders_[std::string(entry.path)] = std::move(folder);
  return std::nullopt;
}

// Removes whatever is at the socket's path, a link itself and not its target,
// unless it is a folder.
std::optional<RuntimeFolderError> Maker::ClearSocket(const LayoutEntry &entry,
                                                     int parent) {
  const std::string name =
      std::filesystem::path(entry.path).filename().string();
  struct stat info {};
  if (::fstatat(parent, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0) {
    return errno == ENOENT
               ? std::nullopt
               : std::optional(Failure(RuntimeFolderError::Kind::kCannotCreate,
                                       entry.path, errno));
  }
  if (S_ISDIR(info.st_mode)) {
    return Failure(RuntimeFolderError::Kind::kIsAFolder, entry.path, 0);
  }
  if (::unlinkat(parent, name.c_str(), 0) != 0) {
    return Failure(RuntimeFolderError::Kind::kCannotCreate, entry.path, errno);
  }
  return std::nullopt;
}

}  // namespace

std::string RuntimeFolderError::Message() const {
  switch (kind) {
    case Kind::kNotAFolder:
      return NotAFolderMessage(path);
    case Kind::kIsAFolder:
      return IsAFolderMessage(path);
    case Kind::kCannotCreate:
      break;
  }
  // The helper has one thread, so strerror's buffer is not shared.
  // NOLINTNEXTLINE(concurrency-mt-unsafe)
  return CannotCreateMessage(path, std::strerror(error));
}

std::optional<RuntimeFolderError> MakeRuntimeFolder(
    int root_fd, std::string_view root_path,
    const std::vector<LayoutEntry> &layout) {
  Maker maker(root_fd, root_path);
  for (const LayoutEntry &entry : layout) {
    if (std::optional<RuntimeFolderError> error = maker.Make(entry)) {
      return error;
    }
  }
  return std::nullopt;
}

}  // namespace solibre::display
