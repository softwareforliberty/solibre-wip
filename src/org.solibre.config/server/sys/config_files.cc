#include "server/sys/config_files.h"

#include <fcntl.h>
#include <stdio.h>  // NOLINT(modernize-deprecated-headers)
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <expected>
#include <functional>
#include <optional>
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

std::expected<void, int> Sync(int fd) {
  if (::fsync(fd) != 0) {
    return std::unexpected(errno);
  }
  return {};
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
  // R20: the new file beside the old one, then a rename over it. What a
  // crash or a hand left at the staging name goes first.
  RemoveTree(folder->Get(), staging);
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const kit::UniqueFd file(::openat(
      folder->Get(), staging.c_str(),
      O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, kFileMode));
  if (!file.Valid()) {
    return std::unexpected(FileFailure{errno});
  }
  auto written = WriteAll(file.Get(), text);
  if (written.has_value() && ::fchmod(file.Get(), kFileMode) != 0) {
    written = std::unexpected(errno);
  }
  if (written.has_value()) {
    written = Sync(file.Get());
  }
  if (written.has_value() && ::renameat(folder->Get(), staging.c_str(),
                                        folder->Get(), name.c_str()) != 0) {
    written = std::unexpected(errno);
  }
  if (!written.has_value()) {
    ::unlinkat(folder->Get(), staging.c_str(), 0);
    return std::unexpected(FileFailure{written.error()});
  }
  // The stamp is taken as soon as the file is in place, before the folder's
  // slow `fsync`: a hand edit made after it must differ from it, or the
  // server would take the edit for its own write (R30).
  struct stat info {};
  if (::fstat(file.Get(), &info) != 0) {
    return std::unexpected(FileFailure{errno});
  }
  // The rename is only durable once the folder is, so a failed `fsync` of
  // the folder is a failed write.
  if (auto synced = Sync(folder->Get()); !synced.has_value()) {
    return std::unexpected(FileFailure{synced.error()});
  }
  return ToStamp(info);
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
