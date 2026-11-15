#include "sys/runtime_folder.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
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

// The folder that holds an entry: the path before its last slash, or nothing
// for an entry in the root.
std::string_view ParentOf(std::string_view path) {
  const std::size_t slash = path.rfind('/');
  return slash == std::string_view::npos ? std::string_view()
                                         : path.substr(0, slash);
}

std::string_view NameOf(std::string_view path) {
  return path.substr(path.rfind('/') + 1);
}

// The deepest subfolder of an emptied folder the helper follows down; a worker
// makes none, so a deeper tree is not one it left.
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
struct Level {
  UniqueFd owned;
  int fd = -1;
  std::string name;
  std::vector<std::string> names;
};

// Opens a subfolder of a level for emptying, without following a link.
int Descend(const Level &above, const std::string &name,
            std::vector<Level> &stack) {
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  UniqueFd inner(::openat(above.fd, name.c_str(),
                          O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
  if (!inner.Valid()) {
    return errno;
  }
  Level level;
  level.fd = inner.Get();
  level.name = name;
  if (const int error = NamesIn(level.fd, level.names); error != 0) {
    return error;
  }
  level.owned = std::move(inner);
  stack.push_back(std::move(level));
  return 0;
}

// Removes every entry of a folder, whatever its name and kind, and what is in
// each subfolder; a link is removed itself and not followed. Gives an errno, or
// 0 (R14). It keeps its place in a list and not on the call stack, so a deep
// tree cannot overflow it.
int EmptyFolder(int folder) {
  std::vector<Level> stack(1);
  stack.back().fd = folder;
  if (const int error = NamesIn(folder, stack.back().names); error != 0) {
    return error;
  }
  while (true) {
    Level &top = stack.back();
    if (top.names.empty()) {
      if (stack.size() == 1) {
        return 0;
      }
      const std::string name = top.name;
      stack.pop_back();
      if (::unlinkat(stack.back().fd, name.c_str(), AT_REMOVEDIR) != 0) {
        return errno;
      }
      continue;
    }
    const std::string name = top.names.back();
    top.names.pop_back();
    if (::unlinkat(top.fd, name.c_str(), 0) == 0) {
      continue;
    }
    if (errno != EISDIR) {
      return errno;
    }
    if (stack.size() > kMaxEmptyDepth) {
      return ELOOP;
    }
    if (const int error = Descend(top, name, stack); error != 0) {
      return error;
    }
  }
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
  const int parent = FolderFd(ParentOf(entry.path));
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
  const std::string name(NameOf(entry.path));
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
    if (const int error = EmptyFolder(folder.Get()); error != 0) {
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
  const std::string name(NameOf(entry.path));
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
