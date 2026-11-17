#include "server/sys/config_files.h"

#include <fcntl.h>
#include <stdio.h>  // NOLINT(modernize-deprecated-headers)
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "kit/unique_fd.h"
#include "server/core/document.h"
#include "server/core/layout.h"
#include "server/core/ports.h"
#include "server/sys/copy.h"
#include "server/sys/tree.h"

namespace solibre::config {

namespace {

constexpr mode_t kFileMode = 0644;

std::expected<void, int> WriteAll(int fd, std::string_view text) {
  std::size_t done = 0;
  while (done < text.size()) {
    const ssize_t put = ::write(fd, text.data() + done, text.size() - done);
    if (put < 0) {
      if (errno == EINTR) {
        continue;
      }
      return std::unexpected(errno);
    }
    done += static_cast<std::size_t>(put);
  }
  return {};
}

// R20: the new file beside the old one, written whole and given its mode. What
// a crash or a hand left at the staging name goes first. It gives the file
// open, and leaves no staging file when it fails.
std::expected<kit::UniqueFd, int> Stage(int folder, const std::string &staging,
                                        std::string_view text) {
  RemoveTree(folder, staging);
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  kit::UniqueFd file(::openat(
      folder, staging.c_str(),
      O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, kFileMode));
  if (!file.Valid()) {
    return std::unexpected(errno);
  }
  auto written = WriteAll(file.Get(), text);
  if (written.has_value() && ::fchmod(file.Get(), kFileMode) != 0) {
    written = std::unexpected(errno);
  }
  if (!written.has_value()) {
    ::unlinkat(folder, staging.c_str(), 0);
    return std::unexpected(written.error());
  }
  return file;
}

// The rename of a staged file over the config's, and nothing else.
std::expected<void, int> Replace(int folder, const std::string &staging,
                                 const std::string &name) {
  if (::renameat(folder, staging.c_str(), folder, name.c_str()) != 0) {
    const int error = errno;
    ::unlinkat(folder, staging.c_str(), 0);
    return std::unexpected(error);
  }
  return {};
}

// The stamp of a file just put in place.
std::expected<Stamp, int> StampOfOpen(int file) {
  struct stat info {};
  if (::fstat(file, &info) != 0) {
    return std::unexpected(errno);
  }
  return ToStamp(info);
}

using SyncFn = std::function<int(int)>;

std::expected<void, int> Sync(const SyncFn &sync, int fd) {
  if (sync(fd) != 0) {
    return std::unexpected(errno);
  }
  return {};
}

// What `Flush` knows of one item as it goes.
struct Slot {
  kit::UniqueFd folder;
  kit::UniqueFd file;
  std::string name;
  std::string staging;
};

// The third phase of `Flush`: each distinct folder of the items put in place
// is synced once, told apart by what it is and not by the descriptor opened
// for each item. The rename is only durable once the folder is, so a failed
// sync fails every item of the folder.
void SyncFolders(const SyncFn &sync, std::span<const Slot> slots,
                 std::span<std::expected<Stamp, FileFailure>> results) {
  std::vector<std::pair<dev_t, ino_t>> synced;
  for (std::size_t at = 0; at < slots.size(); ++at) {
    if (!slots[at].file.Valid() || !results[at].has_value()) {
      continue;
    }
    struct stat info {};
    if (::fstat(slots[at].folder.Get(), &info) != 0) {
      results[at] = std::unexpected(FileFailure{errno});
      continue;
    }
    const std::pair<dev_t, ino_t> id{info.st_dev, info.st_ino};
    if (std::ranges::find(synced, id) != synced.end()) {
      continue;
    }
    synced.push_back(id);
    const auto done = Sync(sync, slots[at].folder.Get());
    if (done.has_value()) {
      continue;
    }
    for (std::size_t other = at; other < slots.size(); ++other) {
      struct stat same {};
      if (slots[other].file.Valid() && results[other].has_value() &&
          ::fstat(slots[other].folder.Get(), &same) == 0 &&
          std::pair<dev_t, ino_t>{same.st_dev, same.st_ino} == id) {
        results[other] = std::unexpected(FileFailure{done.error()});
      }
    }
  }
}

// The file `name` of `folder` as `fstatat` finds it, when it is a regular
// file and not a link to one.
std::optional<struct stat> RegularStat(int folder, const std::string &name) {
  struct stat info {};
  if (::fstatat(folder, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0 ||
      !S_ISREG(info.st_mode)) {
    return std::nullopt;
  }
  return info;
}

}  // namespace

std::expected<kit::UniqueFd, int> ConfigFiles::OpenRoot(
    const Address &address) const {
  return OpenFolder(AT_FDCWD, layout_.Root(address.scope));
}

std::expected<kit::UniqueFd, int> ConfigFiles::OpenVersionFolder(
    const Address &address) const {
  auto root = OpenRoot(address);
  if (!root.has_value()) {
    return std::unexpected(root.error());
  }
  auto app = OpenFolder(root->Get(), address.app);
  if (!app.has_value()) {
    return std::unexpected(app.error());
  }
  return OpenFolder(app->Get(), Layout::VersionFolder(address.version));
}

std::expected<Prepared, FileFailure> ConfigFiles::Prepare(
    const Address &address) {
  auto root = OpenRoot(address);
  if (!root.has_value()) {
    return std::unexpected(FileFailure{root.error()});
  }
  auto folder = tree_.EnsureFolders(root->Get(), address);
  if (!folder.has_value()) {
    return std::unexpected(folder.error());
  }
  return tree_.EnsureFile(folder->Get(), address);
}

std::expected<FileText, FileFailure> ConfigFiles::Read(const Address &address) {
  auto folder = OpenVersionFolder(address);
  if (!folder.has_value()) {
    return std::unexpected(FileFailure{folder.error()});
  }
  const std::string name = Layout::FileName(address.name);
  // The walk's own look at the file, which the open must find again.
  struct stat walked {};
  if (::fstatat(folder->Get(), name.c_str(), &walked, AT_SYMLINK_NOFOLLOW) !=
      0) {
    return std::unexpected(FileFailure{errno});
  }
  auto file = OpenRegular(folder->Get(), name, ToStamp(walked));
  if (!file.has_value()) {
    return std::unexpected(FileFailure{file.error()});
  }
  auto text = ReadAtMost(file->fd.Get(), kFileLimit);
  if (!text.has_value()) {
    return std::unexpected(FileFailure{text.error()});
  }
  return FileText{std::move(*text), ToStamp(file->info)};
}

std::expected<std::string, FileFailure> ConfigFiles::MoveAside(
    const Address &address) {
  auto folder = OpenVersionFolder(address);
  if (!folder.has_value()) {
    return std::unexpected(FileFailure{folder.error()});
  }
  auto moved = MoveAsideEntry(folder->Get(), Layout::FileName(address.name));
  if (!moved.has_value()) {
    return std::unexpected(FileFailure{moved.error()});
  }
  return std::move(*moved);
}

std::optional<Source> ConfigFiles::FindSource(const Address &address) {
  auto root = OpenRoot(address);
  if (!root.has_value()) {
    return std::nullopt;
  }
  auto app = OpenFolder(root->Get(), address.app);
  if (!app.has_value()) {
    return std::nullopt;
  }
  std::vector<int> versions;
  ForEachEntry(app->Get(), [&](const std::string &entry) {
    const std::optional<int> version = VersionOfFolder(entry);
    if (version.has_value() && *version < address.version) {
      versions.push_back(*version);
    }
    return true;
  });
  std::ranges::sort(versions, std::greater<>());
  const std::string name = Layout::FileName(address.name);
  for (const int version : versions) {
    auto folder = OpenFolder(app->Get(), Layout::VersionFolder(version));
    if (!folder.has_value()) {
      continue;
    }
    const std::optional<struct stat> found = RegularStat(folder->Get(), name);
    if (!found.has_value()) {
      continue;
    }
    Source source;
    source.version = version;
    auto file = OpenRegular(folder->Get(), name, ToStamp(*found));
    if (!file.has_value()) {
      source.text = std::unexpected(FileFailure{file.error()});
      return source;
    }
    auto text = ReadAtMost(file->fd.Get(), kFileLimit);
    if (text.has_value()) {
      source.text = std::move(*text);
    } else {
      source.text = std::unexpected(FileFailure{text.error()});
    }
    return source;
  }
  return std::nullopt;
}

std::expected<Stamp, FileFailure> ConfigFiles::Write(const Address &address,
                                                     std::string_view text) {
  auto folder = OpenVersionFolder(address);
  if (!folder.has_value()) {
    return std::unexpected(FileFailure{folder.error()});
  }
  const std::string name = Layout::FileName(address.name);
  const std::string staging = Layout::StagingFile(address.name);
  auto file = Stage(folder->Get(), staging, text);
  if (!file.has_value()) {
    return std::unexpected(FileFailure{file.error()});
  }
  if (auto synced = Sync(sync_, file->Get()); !synced.has_value()) {
    ::unlinkat(folder->Get(), staging.c_str(), 0);
    return std::unexpected(FileFailure{synced.error()});
  }
  if (auto replaced = Replace(folder->Get(), staging, name);
      !replaced.has_value()) {
    return std::unexpected(FileFailure{replaced.error()});
  }
  // The stamp is taken as soon as the file is in place, before the folder's
  // slow `fsync`: a hand edit made after it must differ from it, or the
  // server would take the edit for its own write (R30).
  const auto stamp = StampOfOpen(file->Get());
  if (!stamp.has_value()) {
    return std::unexpected(FileFailure{stamp.error()});
  }
  // The rename is only durable once the folder is, so a failed `fsync` of
  // the folder is a failed write.
  if (auto synced = Sync(sync_, folder->Get()); !synced.has_value()) {
    return std::unexpected(FileFailure{synced.error()});
  }
  return *stamp;
}

std::vector<std::expected<Stamp, FileFailure>> ConfigFiles::Flush(
    std::span<const PendingWrite> batch) {
  std::vector<std::expected<Stamp, FileFailure>> results(
      batch.size(), std::unexpected(FileFailure{ENOENT}));
  std::vector<Slot> slots(batch.size());
  // R52, first phase: every staging file is made and written, with no sync.
  for (std::size_t at = 0; at < batch.size(); ++at) {
    auto folder = OpenVersionFolder(batch[at].address);
    if (!folder.has_value()) {
      results[at] = std::unexpected(FileFailure{folder.error()});
      continue;
    }
    Slot &slot = slots[at];
    slot.name = Layout::FileName(batch[at].address.name);
    slot.staging = Layout::StagingFile(batch[at].address.name);
    auto file = Stage(folder->Get(), slot.staging, batch[at].text);
    if (!file.has_value()) {
      results[at] = std::unexpected(FileFailure{file.error()});
      continue;
    }
    slot.folder = std::move(*folder);
    slot.file = std::move(*file);
  }
  // Second phase: each file is synced and renamed, and its stamp taken before
  // any folder's sync, as `Write` does (R30).
  for (std::size_t at = 0; at < batch.size(); ++at) {
    Slot &slot = slots[at];
    if (!slot.file.Valid()) {
      continue;
    }
    auto done = Sync(sync_, slot.file.Get());
    if (!done.has_value()) {
      ::unlinkat(slot.folder.Get(), slot.staging.c_str(), 0);
    } else {
      done = Replace(slot.folder.Get(), slot.staging, slot.name);
    }
    std::expected<Stamp, int> stamp = std::unexpected(0);
    if (done.has_value()) {
      stamp = StampOfOpen(slot.file.Get());
    } else {
      stamp = std::unexpected(done.error());
    }
    if (stamp.has_value()) {
      results[at] = *stamp;
    } else {
      results[at] = std::unexpected(FileFailure{stamp.error()});
      slot.file = kit::UniqueFd();
    }
  }
  SyncFolders(sync_, slots, results);
  return results;
}

std::optional<Stamp> ConfigFiles::StampOf(const Address &address) {
  auto folder = OpenVersionFolder(address);
  if (!folder.has_value()) {
    return std::nullopt;
  }
  const std::optional<struct stat> found =
      RegularStat(folder->Get(), Layout::FileName(address.name));
  if (!found.has_value()) {
    return std::nullopt;
  }
  return ToStamp(*found);
}

std::vector<std::string> ConfigFiles::StoredNames(const Address &address) {
  std::vector<std::string> names;
  auto folder = OpenVersionFolder(address);
  if (!folder.has_value()) {
    return names;
  }
  ForEachEntry(folder->Get(), [&names](const std::string &entry) {
    if (auto name = ConfigNameOfFile(entry); name.has_value()) {
      names.push_back(std::move(*name));
    }
    return true;
  });
  return names;
}

}  // namespace solibre::config
