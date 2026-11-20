#include "sys/runtime_folder.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/messages.h"
#include "helper-common/sys/path_join.h"
#include "shared/runtime_layout.h"
#include "shared/unique_fd.h"

namespace solibre::display {

namespace {

// A folder made first is readable by its owner alone until its table mode is
// set.
constexpr mode_t kPrivateMode = 0700;
constexpr mode_t kModeBits = 07777;

std::string_view ParentOf(std::string_view path) {
  const std::size_t slash = path.rfind('/');
  return slash == std::string_view::npos ? std::string_view()
                                         : path.substr(0, slash);
}

std::string_view NameOf(std::string_view path) {
  return path.substr(path.rfind('/') + 1);
}

class Maker {
 public:
  Maker(int machine_fd, std::string_view machine_path)
      : machine_fd_(machine_fd), machine_path_(machine_path) {}

  std::optional<RuntimeFolderError> Make(const LayoutEntry &entry);

 private:
  [[nodiscard]] RuntimeFolderError Failure(RuntimeFolderError::Kind kind,
                                           std::string_view relative,
                                           int error) const {
    return RuntimeFolderError{kind, JoinPath({machine_path_, relative}), error};
  }
  [[nodiscard]] int ParentFd(std::string_view relative) const {
    if (relative.empty()) {
      return machine_fd_;
    }
    const auto found = folders_.find(std::string(relative));
    return found == folders_.end() ? -1 : found->second.Get();
  }

  int machine_fd_;
  std::string machine_path_;
  // An `O_PATH` descriptor of each folder made, which names it for its
  // children without any access to it.
  std::map<std::string, UniqueFd> folders_;
};

std::optional<RuntimeFolderError> Maker::Make(const LayoutEntry &entry) {
  if (entry.kind != EntryKind::kFolder) {
    return std::nullopt;
  }
  const int parent = ParentFd(ParentOf(entry.path));
  if (parent == -1) {
    return Failure(RuntimeFolderError::Kind::kCannotCreate, entry.path, ENOENT);
  }
  const std::string name(NameOf(entry.path));
  if (::mkdirat(parent, name.c_str(), kPrivateMode) != 0 && errno != EEXIST) {
    return Failure(RuntimeFolderError::Kind::kCannotCreate, entry.path, errno);
  }
  struct stat info {};
  if (::fstatat(parent, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0) {
    return Failure(RuntimeFolderError::Kind::kCannotCreate, entry.path, errno);
  }
  if (!S_ISDIR(info.st_mode)) {
    return Failure(RuntimeFolderError::Kind::kNotAFolder, entry.path, 0);
  }
  const bool right = info.st_uid == entry.uid && info.st_gid == entry.gid &&
                     (info.st_mode & kModeBits) == entry.mode;
  if (!right) {
    // Root first, so that the mode can be set with no CAP_FOWNER and the
    // set-group-id bit kept with no CAP_FSETID; the folder's own ids last.
    // Linux keeps a folder's set-group-id bit across `chown`.
    if (::fchownat(parent, name.c_str(), 0, 0, AT_SYMLINK_NOFOLLOW) != 0 ||
        ::fchmodat(parent, name.c_str(), entry.mode, 0) != 0 ||
        ::fchownat(parent, name.c_str(), entry.uid, entry.gid,
                   AT_SYMLINK_NOFOLLOW) != 0) {
      return Failure(RuntimeFolderError::Kind::kCannotCreate, entry.path,
                     errno);
    }
  }
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  UniqueFd folder(::openat(parent, name.c_str(),
                           O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
  if (!folder.Valid()) {
    return Failure(RuntimeFolderError::Kind::kCannotCreate, entry.path, errno);
  }
  folders_[std::string(entry.path)] = std::move(folder);
  return std::nullopt;
}

}  // namespace

std::string RuntimeFolderError::Message() const {
  if (kind == Kind::kNotAFolder) {
    return NotAFolderMessage(path);
  }
  // The helper has one thread, so strerror's buffer is not shared.
  // NOLINTNEXTLINE(concurrency-mt-unsafe)
  return kLines.CannotCreate(path, std::strerror(error));
}

std::optional<RuntimeFolderError> MakeRuntimeFolder(
    int machine_fd, std::string_view machine_path,
    const std::vector<LayoutEntry> &layout) {
  Maker maker(machine_fd, machine_path);
  for (const LayoutEntry &entry : layout) {
    if (std::optional<RuntimeFolderError> error = maker.Make(entry)) {
      return error;
    }
  }
  return std::nullopt;
}

}  // namespace solibre::display
