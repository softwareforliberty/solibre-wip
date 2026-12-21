#include "file_tree.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "kit/unique_fd.h"

#include <solibre/file-operations/ports.h>
#include "descriptors.h"

namespace solibre::fileoperations {

namespace {

// The permission bits of a mode: the access bits, setuid, setgid and sticky.
constexpr mode_t kPermissionBits = 07777;
// A new document is private until its bytes are in, and a new folder until its
// contents are, so that a copy of what is read-only can still be filled.
constexpr mode_t kPrivateMode = 0600;
constexpr mode_t kPrivateFolderMode = 0700;
// How much one call of the copy moves.
constexpr std::size_t kChunk = std::size_t{1} << 20;

// The entry `name` of `folder`, itself and not what a link points to.
std::expected<struct stat, int> StatOf(int folder, const std::string &name) {
  struct stat info {};
  if (::fstatat(folder, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0) {
    return std::unexpected(errno);
  }
  return info;
}

std::expected<void, int> Failed() { return std::unexpected(errno); }

// Removing, surveying and copying a folder each call themselves for the folders
// inside it, and stop at `kMostDepth`.
// NOLINTBEGIN(misc-no-recursion)

// ── Removing ────────────────────────────────────────────────────────────────

std::expected<void, int> RemoveAt(int folder, const std::string &name,
                                  int depth) {
  const auto info = StatOf(folder, name);
  if (!info) {
    return std::unexpected(info.error());
  }
  if (!S_ISDIR(info->st_mode)) {
    return ::unlinkat(folder, name.c_str(), 0) == 0 ? std::expected<void, int>()
                                                    : Failed();
  }
  // jscpd:ignore-start (a folder is entered the same way to remove and to
  // survey)
  if (depth > kMostDepth) {
    return std::unexpected(ELOOP);
  }
  {
    const auto inside = OpenFolderAt(folder, name, true);
    if (!inside) {
      return std::unexpected(inside.error());
    }
    const auto names = ListNames(inside->Get(), SIZE_MAX);
    if (!names) {
      return std::unexpected(names.error());
    }
    // jscpd:ignore-end
    for (const std::string &child : *names) {
      if (const auto removed = RemoveAt(inside->Get(), child, depth + 1);
          !removed) {
        return removed;
      }
    }
  }
  return ::unlinkat(folder, name.c_str(), AT_REMOVEDIR) == 0
             ? std::expected<void, int>()
             : Failed();
}

// ── Surveying ───────────────────────────────────────────────────────────────

// Counts the entry with `info` in `found`.
void Count(const struct stat &info, const SurveyLimits &limits,
           Surveyed &found) {
  ++found.entries;
  if (S_ISREG(info.st_mode)) {
    found.bytes += static_cast<std::uint64_t>(info.st_size);
  } else if (!S_ISDIR(info.st_mode) && !S_ISLNK(info.st_mode)) {
    found.special = true;
  }
  found.over =
      found.entries > limits.most_entries || found.bytes > limits.most_bytes;
}

std::expected<void, int> SurveyAt(int folder, const std::string &name,
                                  const SurveyLimits &limits, Surveyed &found,
                                  int depth);

// Surveys each entry of the folder `folder`, until the survey is over.
std::expected<void, int> SurveyChildren(int folder, const SurveyLimits &limits,
                                        Surveyed &found, int depth) {
  const auto names = ListNames(folder, SIZE_MAX);
  if (!names) {
    return std::unexpected(names.error());
  }
  for (const std::string &child : *names) {
    if (const auto surveyed = SurveyAt(folder, child, limits, found, depth + 1);
        !surveyed) {
      return surveyed;
    }
    if (found.over || found.special) {
      break;
    }
  }
  return {};
}

std::expected<void, int> SurveyAt(int folder, const std::string &name,
                                  const SurveyLimits &limits, Surveyed &found,
                                  int depth) {
  const auto info = StatOf(folder, name);
  if (!info) {
    return std::unexpected(info.error());
  }
  Count(*info, limits, found);
  if (found.over || found.special || !S_ISDIR(info->st_mode)) {
    return {};
  }
  if (depth > kMostDepth) {
    return std::unexpected(ELOOP);
  }
  const auto inside = OpenFolderAt(folder, name, true);
  if (!inside) {
    return std::unexpected(inside.error());
  }
  return SurveyChildren(inside->Get(), limits, found, depth);
}

// ── Copying ─────────────────────────────────────────────────────────────────

// Copies what is left of `from` to `to` by `read` and `write`, for a file
// system that can't copy by itself.
std::expected<void, int> ReadAndWrite(int from, int to) {
  std::vector<char> buffer(kChunk);
  while (true) {
    const ssize_t read = ::read(from, buffer.data(), buffer.size());
    if (read < 0 && errno == EINTR) {
      continue;
    }
    if (read < 0) {
      return Failed();
    }
    if (read == 0) {
      return {};
    }
    ssize_t written = 0;
    while (written < read) {
      const std::span<const char> rest = std::span<const char>(buffer).subspan(
          static_cast<std::size_t>(written),
          static_cast<std::size_t>(read - written));
      const ssize_t more = ::write(to, rest.data(), rest.size());
      if (more < 0 && errno == EINTR) {
        continue;
      }
      if (more < 0) {
        return Failed();
      }
      written += more;
    }
  }
}

// Whether an errno of `copy_file_range` says it can't copy these two files,
// as opposed to that the copy failed.
bool CannotCopyByRange(int error) {
  return error == EXDEV || error == EINVAL || error == ENOSYS ||
         error == EOPNOTSUPP || error == EBADF;
}

std::expected<void, int> CopyBytes(int from, int to) {
  while (true) {
    const ssize_t copied =
        ::copy_file_range(from, nullptr, to, nullptr, kChunk, 0);
    if (copied > 0 || (copied < 0 && errno == EINTR)) {
      continue;
    }
    if (copied == 0) {
      return {};
    }
    return CannotCopyByRange(errno) ? ReadAndWrite(from, to) : Failed();
  }
}

std::expected<void, int> CopyDocument(int from, const std::string &name, int to,
                                      const std::string &to_name, mode_t mode,
                                      bool *created) {
  // openat is variadic in its C declaration.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  // O_NONBLOCK: an entry swapped for a FIFO since it was looked at is refused,
  // not waited on.
  const kit::UniqueFd source(::openat(
      from, name.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK));
  if (source.Get() < 0) {
    return Failed();
  }
  struct stat opened {};
  if (::fstat(source.Get(), &opened) != 0) {
    return Failed();
  }
  if (!S_ISREG(opened.st_mode)) {
    return std::unexpected(EOPNOTSUPP);
  }
  const kit::UniqueFd target(::openat(
      to, to_name.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC,
      kPrivateMode));
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (target.Get() < 0) {
    return Failed();
  }
  if (created != nullptr) {
    *created = true;
  }
  if (const auto copied = CopyBytes(source.Get(), target.Get()); !copied) {
    return copied;
  }
  return ::fchmod(target.Get(), mode & kPermissionBits) == 0
             ? std::expected<void, int>()
             : Failed();
}

std::expected<void, int> CopyLink(int from, const std::string &name, int to,
                                  const std::string &to_name, off_t size,
                                  bool *created) {
  std::vector<char> target(static_cast<std::size_t>(size) + 1);
  const ssize_t length =
      ::readlinkat(from, name.c_str(), target.data(), target.size());
  if (length < 0) {
    return Failed();
  }
  target.at(static_cast<std::size_t>(length)) = '\0';
  if (::symlinkat(target.data(), to, to_name.c_str()) != 0) {
    return Failed();
  }
  if (created != nullptr) {
    *created = true;
  }
  return {};
}

std::expected<void, int> CopyAt(int from, const std::string &name, int to,
                                const std::string &to_name, bool *created,
                                int depth);

// Copies each entry of the folder `from` to the folder `to`.
std::expected<void, int> CopyChildren(int from, int to, int depth) {
  const auto names = ListNames(from, SIZE_MAX);
  if (!names) {
    return std::unexpected(names.error());
  }
  for (const std::string &child : *names) {
    if (const auto copied = CopyAt(from, child, to, child, nullptr, depth + 1);
        !copied) {
      return copied;
    }
  }
  return {};
}

std::expected<void, int> CopyFolder(int from, const std::string &name, int to,
                                    const std::string &to_name, mode_t mode,
                                    bool *created, int depth) {
  if (depth > kMostDepth) {
    return std::unexpected(ELOOP);
  }
  if (::mkdirat(to, to_name.c_str(), kPrivateFolderMode) != 0) {
    return Failed();
  }
  if (created != nullptr) {
    *created = true;
  }
  const auto source = OpenFolderAt(from, name, true);
  // Opened to read, not as a path, so that its mode is set on the folder that
  // was made, whatever the name has become.
  const auto target = OpenFolderAt(to, to_name, true);
  if (!source || !target) {
    return std::unexpected(source ? target.error() : source.error());
  }
  if (const auto copied = CopyChildren(source->Get(), target->Get(), depth);
      !copied) {
    return copied;
  }
  return ::fchmod(target->Get(), mode & kPermissionBits) == 0
             ? std::expected<void, int>()
             : Failed();
}

std::expected<void, int> CopyAt(int from, const std::string &name, int to,
                                const std::string &to_name, bool *created,
                                int depth) {
  const auto info = StatOf(from, name);
  if (!info) {
    return std::unexpected(info.error());
  }
  if (S_ISDIR(info->st_mode)) {
    return CopyFolder(from, name, to, to_name, info->st_mode, created, depth);
  }
  if (S_ISREG(info->st_mode)) {
    return CopyDocument(from, name, to, to_name, info->st_mode, created);
  }
  if (S_ISLNK(info->st_mode)) {
    return CopyLink(from, name, to, to_name, info->st_size, created);
  }
  return std::unexpected(EOPNOTSUPP);
}

// NOLINTEND(misc-no-recursion)

}  // namespace

std::expected<std::vector<std::string>, int> ListNames(int folder,
                                                       std::size_t limit) {
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const int listed = ::openat(folder, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (listed < 0) {
    return std::unexpected(errno);
  }
  // The stream owns the descriptor from here, and closes it.
  DIR *const stream = ::fdopendir(listed);
  if (stream == nullptr) {
    const int error = errno;
    ::close(listed);
    return std::unexpected(error);
  }
  std::vector<std::string> names;
  int error = 0;
  while (names.size() < limit) {
    errno = 0;
    const dirent *const found = ::readdir(stream);
    if (found == nullptr) {
      error = errno;
      break;
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-array-to-pointer-decay)
    std::string name(found->d_name);
    if (name != "." && name != "..") {
      names.push_back(std::move(name));
    }
  }
  ::closedir(stream);
  if (error != 0) {
    return std::unexpected(error);
  }
  return names;
}

std::expected<void, int> RemoveEntry(int folder, const std::string &name) {
  return RemoveAt(folder, name, 0);
}

std::expected<void, int> SurveyEntry(int folder, const std::string &name,
                                     const SurveyLimits &limits,
                                     Surveyed &found) {
  return SurveyAt(folder, name, limits, found, 0);
}

std::expected<void, int> CopyEntry(int from, const std::string &name, int to,
                                   const std::string &to_name, bool &created) {
  return CopyAt(from, name, to, to_name, &created, 0);
}

}  // namespace solibre::fileoperations
