// Reads sysfs beneath one root descriptor, never leaving it.
#include "sys/sysfs.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/syspath.h"
#include "kit/unique_fd.h"

namespace solibre::udev {
namespace {

// A sysfs attribute is a page; this is generous for any of them.
constexpr std::size_t kMaxAttributeBytes = std::size_t{1} << 16U;

// How much of an attribute one read asks for.
constexpr std::size_t kReadChunkBytes = 4096;

// The longest link target: Linux's PATH_MAX.
constexpr std::size_t kMaxTargetBytes = 4096;

// The flags that open a folder, or a path to one, without following a link.
constexpr int kFolderFlags = O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;

// The flags that open an attribute: not a link, and no wait for a pipe.
constexpr int kFileFlags = O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK;

// openat(2), which is variadic for a mode that no call here gives.
int OpenAt(int folder_fd, const char *name, int flags) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::openat(folder_fd, name, flags);
}

// Splits a relative path, refusing an absolute one and any "..".
std::expected<std::vector<std::string>, int> Components(
    std::string_view relative) {
  if (relative.starts_with('/')) {
    return std::unexpected(EINVAL);
  }
  std::vector<std::string> parts;
  for (const std::string_view part : SplitPath(relative)) {
    if (part == "..") {
      return std::unexpected(EINVAL);
    }
    parts.emplace_back(part);
  }
  return parts;
}

// Duplicates the root descriptor, so that the walk can replace its own.
std::expected<kit::UniqueFd, int> DuplicateRoot(int root_fd) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): fcntl is variadic
  kit::UniqueFd duplicate(::fcntl(root_fd, F_DUPFD_CLOEXEC, 0));
  if (!duplicate.Valid()) {
    return std::unexpected(errno);
  }
  return duplicate;
}

// Opens each of `parts` as a folder, one inside the last, from `start`.
std::expected<kit::UniqueFd, int> WalkFolders(
    kit::UniqueFd start, std::span<const std::string> parts) {
  kit::UniqueFd current = std::move(start);
  for (const std::string &part : parts) {
    kit::UniqueFd next(OpenAt(current.Get(), part.c_str(), kFolderFlags));
    if (!next.Valid()) {
      return std::unexpected(errno);
    }
    current = std::move(next);
  }
  return current;
}

// The folder holding an entry, and the entry's name.
struct Parent {
  kit::UniqueFd folder;
  std::string name;
};

// Opens every component of `relative` but the last, and gives the folder that
// holds the last. A path with no component has no parent.
std::expected<Parent, int> OpenParent(int root_fd, std::string_view relative) {
  auto parts = Components(relative);
  if (!parts) {
    return std::unexpected(parts.error());
  }
  if (parts->empty()) {
    return std::unexpected(EINVAL);
  }
  auto start = DuplicateRoot(root_fd);
  if (!start) {
    return std::unexpected(start.error());
  }
  auto folder = WalkFolders(std::move(*start),
                            std::span(*parts).first(parts->size() - 1));
  if (!folder) {
    return std::unexpected(folder.error());
  }
  return Parent{.folder = std::move(*folder), .name = parts->back()};
}

// Reads up to the attribute limit from `fd`.
std::expected<std::string, int> ReadAll(int fd) {
  std::string content;
  std::array<char, kReadChunkBytes> chunk{};
  while (content.size() < kMaxAttributeBytes) {
    const std::size_t want =
        std::min(chunk.size(), kMaxAttributeBytes - content.size());
    // A regular file's read is not interrupted by a signal.
    const ssize_t got = ::read(fd, chunk.data(), want);
    if (got < 0) {
      return std::unexpected(errno);
    }
    if (got == 0) {
      break;
    }
    content.append(chunk.data(), static_cast<std::size_t>(got));
  }
  return content;
}

// Reads the entries of an open folder's stream.
std::expected<std::vector<DirEntry>, int> ReadEntries(DIR *stream) {
  std::vector<DirEntry> entries;
  while (true) {
    errno = 0;
    const dirent *entry = ::readdir(stream);
    if (entry == nullptr) {
      if (errno != 0) {
        return std::unexpected(errno);
      }
      return entries;
    }
    const std::string_view name(std::data(entry->d_name));
    if (name != "." && name != "..") {
      entries.push_back(
          {.name = std::string(name), .is_directory = entry->d_type == DT_DIR});
    }
  }
}

}  // namespace

std::expected<Sysfs, int> Sysfs::Open(std::string_view root) {
  const std::string path(root);
  // The one open by a full name: the root, which every other path is beneath.
  kit::UniqueFd fd(
      OpenAt(AT_FDCWD, path.c_str(), O_PATH | O_DIRECTORY | O_CLOEXEC));
  if (!fd.Valid()) {
    return std::unexpected(errno);
  }
  return Sysfs(std::move(fd), path);
}

std::expected<std::string, int> Sysfs::ReadAttribute(
    std::string_view relative) const {
  auto parent = OpenParent(root_fd_.Get(), relative);
  if (!parent) {
    return std::unexpected(parent.error());
  }
  const kit::UniqueFd file(
      OpenAt(parent->folder.Get(), parent->name.c_str(), kFileFlags));
  if (!file.Valid()) {
    return std::unexpected(errno);
  }
  struct stat info {};
  if (::fstat(file.Get(), &info) != 0) {
    return std::unexpected(errno);
  }
  if (S_ISDIR(info.st_mode)) {
    return std::unexpected(EISDIR);
  }
  if (!S_ISREG(info.st_mode)) {
    return std::unexpected(EINVAL);
  }
  return ReadAll(file.Get());
}

std::expected<std::optional<std::string>, int> Sysfs::ReadLink(
    std::string_view relative) const {
  auto parent = OpenParent(root_fd_.Get(), relative);
  if (!parent) {
    return std::unexpected(parent.error());
  }
  std::array<char, kMaxTargetBytes> target{};
  const ssize_t length = ::readlinkat(
      parent->folder.Get(), parent->name.c_str(), target.data(), target.size());
  if (length >= 0) {
    return std::string(target.data(), static_cast<std::size_t>(length));
  }
  // EINVAL is the answer for an entry that is not a link.
  if (errno != EINVAL) {
    return std::unexpected(errno);
  }
  return std::optional<std::string>();
}

std::expected<std::vector<DirEntry>, int> Sysfs::ListDirectory(
    std::string_view relative) const {
  auto parts = Components(relative);
  if (!parts) {
    return std::unexpected(parts.error());
  }
  auto start = DuplicateRoot(root_fd_.Get());
  if (!start) {
    return std::unexpected(start.error());
  }
  auto folder = WalkFolders(std::move(*start), *parts);
  if (!folder) {
    return std::unexpected(folder.error());
  }
  // A descriptor that only names a folder can't be read, so open the folder
  // itself through it.
  kit::UniqueFd readable(
      OpenAt(folder->Get(), ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
  if (!readable.Valid()) {
    return std::unexpected(errno);
  }
  DIR *stream = ::fdopendir(readable.Get());
  if (stream == nullptr) {
    return std::unexpected(errno);
  }
  // The stream owns the descriptor now.
  readable.Release();
  const std::unique_ptr<DIR, int (*)(DIR *)> guard(stream, &::closedir);
  return ReadEntries(stream);
}

bool Sysfs::Exists(std::string_view relative) const {
  const auto parent = OpenParent(root_fd_.Get(), relative);
  if (!parent) {
    return false;
  }
  struct stat info {};
  return ::fstatat(parent->folder.Get(), parent->name.c_str(), &info,
                   AT_SYMLINK_NOFOLLOW) == 0;
}

}  // namespace solibre::udev
