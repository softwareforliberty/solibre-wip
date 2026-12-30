#include "service/sys/copy.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <expected>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "kit/unique_fd.h"
#include "service/core/document.h"
#include "service/sys/tree.h"

namespace solibre::config {

namespace {

constexpr mode_t kFileMode = 0644;
constexpr mode_t kFolderMode = 0755;
// A folder is made private, then given its mode through its descriptor.
constexpr mode_t kPrivateMode = 0700;
constexpr std::size_t kChunk = std::size_t{16} * 1024;
// The names a removal reads and takes at a time, so a folder of any size is
// emptied with a bounded list.
constexpr std::size_t kRemoveBatch = 256;

// Copies `from` to `to` to its end, reading at most the file limit and one
// byte: a file that is longer, or grew while it was copied, is `EFBIG`.
std::expected<void, int> Pump(int from, int to) {
  std::array<char, kChunk> buffer{};
  std::size_t total = 0;
  while (true) {
    const ssize_t got = ::read(from, buffer.data(),
                               std::min(buffer.size(), kFileLimit + 1 - total));
    if (got < 0) {
      if (errno == EINTR) {
        continue;
      }
      return std::unexpected(errno);
    }
    if (got == 0) {
      return {};
    }
    total += static_cast<std::size_t>(got);
    if (total > kFileLimit) {
      return std::unexpected(EFBIG);
    }
    std::span<const char> pending(buffer.data(), static_cast<std::size_t>(got));
    while (!pending.empty()) {
      const ssize_t put = ::write(to, pending.data(), pending.size());
      if (put < 0) {
        if (errno == EINTR) {
          continue;
        }
        return std::unexpected(errno);
      }
      pending = pending.subspan(static_cast<std::size_t>(put));
    }
  }
}

// Copies the regular file `in` into a new file `to_name`, and removes the new
// file again when a step fails.
std::expected<void, int> CopyOpened(int in, int to_dir,
                                    const std::string &to_name) {
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const kit::UniqueFd out(::openat(
      to_dir, to_name.c_str(),
      O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, kFileMode));
  if (!out.Valid()) {
    return std::unexpected(errno);
  }
  auto copied = Pump(in, out.Get());
  if (copied.has_value() && ::fchmod(out.Get(), kFileMode) != 0) {
    copied = std::unexpected(errno);
  }
  if (!copied.has_value()) {
    ::unlinkat(to_dir, to_name.c_str(), 0);
  }
  return copied;
}

// Makes the folder `name` of `parent`, private, and opens it with its mode
// fixed through the descriptor.
std::expected<kit::UniqueFd, int> MakeFolder(int parent,
                                             const std::string &name) {
  if (::mkdirat(parent, name.c_str(), kPrivateMode) != 0) {
    return std::unexpected(errno);
  }
  auto folder = OpenFolder(parent, name);
  if (folder.has_value() && ::fchmod(folder->Get(), kFolderMode) != 0) {
    folder = std::unexpected(errno);
  }
  if (!folder.has_value()) {
    ::unlinkat(parent, name.c_str(), AT_REMOVEDIR);
  }
  return folder;
}

void CopyInto(int from, int to, int level, std::size_t &entries);

// Copies the regular file `name` of the folder `from` into `to`.
void CopyFile(int from, int to, const std::string &name,
              const struct stat &info, std::size_t &entries) {
  auto file = OpenRegular(from, name, ToStamp(info));
  if (file.has_value() && CopyOpened(file->fd.Get(), to, name).has_value()) {
    ++entries;
  }
}

// Copies the folder `name` of the folder `from` into `to`.
void CopyFolder(int from, int to, const std::string &name, int level,
                std::size_t &entries) {
  auto source = OpenFolder(from, name);
  auto target = MakeFolder(to, name);
  if (source.has_value() && target.has_value()) {
    ++entries;
    CopyInto(source->Get(), target->Get(), level + 1, entries);
  } else if (target.has_value()) {
    // A folder it can't read is left out, not copied empty.
    ::unlinkat(to, name.c_str(), AT_REMOVEDIR);
  }
}

// Copies one entry of the folder `from` into `to`, when it is a regular file
// or a folder of the right size and depth.
void CopyEntry(int from, int to, const std::string &name, int level,
               std::size_t &entries) {
  struct stat info {};
  if (::fstatat(from, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0) {
    return;
  }
  if (S_ISREG(info.st_mode) && std::cmp_less_equal(info.st_size, kFileLimit)) {
    CopyFile(from, to, name, info, entries);
  } else if (S_ISDIR(info.st_mode) && level < kCopyDepth) {
    CopyFolder(from, to, name, level, entries);
  }
}

// Copies what the folder `from` holds into `to`, a folder this copy made.
// `level` is `from`'s level, the replaced folder being the first. The listing
// is read one entry at a time and stops at the last one a copy may take.
void CopyInto(int from, int to, int level, std::size_t &entries) {
  ForEachEntry(from, [&](const std::string &name) {
    CopyEntry(from, to, name, level, entries);
    return entries < kCopyEntries;
  });
}

// Removes the entry `name` of `dir`, opening a folder only down to
// `kRemoveDepth`. Whether it is gone.
bool RemoveAt(int dir, const std::string &name, int level);

// The recursion is bounded by `kRemoveDepth`.
// NOLINTNEXTLINE(misc-no-recursion)
void EmptyFolder(int folder, int level) {
  while (true) {
    std::vector<std::string> batch;
    ForEachEntry(folder, [&batch](const std::string &name) {
      batch.push_back(name);
      return batch.size() < kRemoveBatch;
    });
    std::size_t removed = 0;
    for (const std::string &name : batch) {
      removed += RemoveAt(folder, name, level) ? 1 : 0;
    }
    // A short batch was the last, and one with nothing removed can't go on.
    if (batch.size() < kRemoveBatch || removed == 0) {
      return;
    }
  }
}

// NOLINTNEXTLINE(misc-no-recursion)
bool RemoveAt(int dir, const std::string &name, int level) {
  struct stat info {};
  if (::fstatat(dir, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0) {
    return errno == ENOENT;
  }
  if (!S_ISDIR(info.st_mode)) {
    return ::unlinkat(dir, name.c_str(), 0) == 0;
  }
  if (level <= kRemoveDepth) {
    if (auto child = OpenFolder(dir, name); child.has_value()) {
      EmptyFolder(child->Get(), level + 1);
    }
  }
  return ::unlinkat(dir, name.c_str(), AT_REMOVEDIR) == 0;
}

}  // namespace

std::expected<void, int> CopyFile(int from_dir, const std::string &name,
                                  int to_dir, const std::string &to_name) {
  auto file = OpenRegular(from_dir, name);
  if (!file.has_value()) {
    return std::unexpected(file.error());
  }
  return CopyOpened(file->fd.Get(), to_dir, to_name);
}

std::expected<void, int> CopyFolder(int from_dir, const std::string &name,
                                    int to_dir, const std::string &to_name) {
  auto target = MakeFolder(to_dir, to_name);
  if (!target.has_value()) {
    return std::unexpected(target.error());
  }
  // A folder that is gone, or the service can't read, is copied empty.
  if (auto source = OpenFolder(from_dir, name); source.has_value()) {
    std::size_t entries = 0;
    CopyInto(source->Get(), target->Get(), 1, entries);
  }
  return {};
}

void RemoveTree(int dir, const std::string &name) { RemoveAt(dir, name, 1); }

}  // namespace solibre::config
