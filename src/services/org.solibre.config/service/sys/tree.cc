#include "service/sys/tree.h"

#include <dirent.h>
#include <errno.h>  // NOLINT(modernize-deprecated-headers)
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <expected>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "kit/unique_fd.h"
#include "service/core/aside.h"
#include "service/core/layout.h"
#include "service/core/messages.h"
#include "service/core/ports.h"
#include "service/core/repair.h"
#include "service/sys/copy.h"

namespace solibre::config {

namespace {

constexpr std::uint32_t kFolderMode = 0755;
constexpr std::uint32_t kFileMode = 0644;
constexpr mode_t kPrivateMode = 0700;
constexpr std::uint32_t kModeBits = 07777;
// RENAME_NOREPLACE, which musl has no header for.
constexpr unsigned kRenameNoReplace = 1;
constexpr std::int64_t kNanosecondsPerSecond = 1'000'000'000;
constexpr std::size_t kChunk = std::size_t{16} * 1024;

EntryFacts FactsOf(int folder, const std::string &name) {
  EntryFacts facts;
  struct stat info {};
  if (::fstatat(folder, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0) {
    return facts;
  }
  if (S_ISDIR(info.st_mode)) {
    facts.kind = EntryKind::kFolder;
  } else if (S_ISREG(info.st_mode)) {
    facts.kind = EntryKind::kFile;
  } else {
    facts.kind = EntryKind::kOther;
  }
  facts.uid = info.st_uid;
  facts.gid = info.st_gid;
  facts.mode = info.st_mode & kModeBits;
  return facts;
}

std::expected<void, int> Rename(int folder, const std::string &from,
                                const std::string &to, unsigned flags) {
  // syscall is variadic in its C declaration, and musl has no renameat2.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (::syscall(SYS_renameat2, folder, from.c_str(), folder, to.c_str(),
                flags) != 0) {
    return std::unexpected(errno);
  }
  return {};
}

// A failed step of a replacement: its errno, and whether the copy itself
// failed, which R24 answers by moving the entry aside, rather than a step
// after it, which fails the walk.
struct ReplaceError {
  int error = 0;
  bool copy = false;
};

// Puts the staging copy in place of the entry `name`, which is moved
// aside, and gives where it went. A step that fails removes the staging copy.
std::expected<std::string, int> PutInPlace(int folder, const std::string &name,
                                           const std::string &staging) {
  auto moved = MoveAsideEntry(folder, name);
  const std::expected<void, int> placed = moved.has_value()
                                              ? Rename(folder, staging, name, 0)
                                              : std::unexpected(moved.error());
  if (!placed.has_value()) {
    RemoveTree(folder, staging);
    return std::unexpected(placed.error());
  }
  return moved;
}

// R24: replaces an entry another owner has by a copy this process owns.
std::expected<std::string, ReplaceError> ReplaceByCopy(
    int folder, const std::string &name, const std::string &staging,
    bool is_folder) {
  const auto copied = is_folder ? CopyFolder(folder, name, folder, staging)
                                : CopyFile(folder, name, folder, staging);
  if (!copied.has_value()) {
    // A staging name still taken fails the walk, as any failed step does; a
    // file that can't be copied is moved aside by the caller.
    return std::unexpected(
        ReplaceError{.error = copied.error(),
                     .copy = !is_folder && copied.error() != EEXIST});
  }
  auto placed = PutInPlace(folder, name, staging);
  if (!placed.has_value()) {
    return std::unexpected(
        ReplaceError{.error = placed.error(), .copy = false});
  }
  return std::move(*placed);
}

}  // namespace

Owner ProcessOwner() { return Owner{.uid = ::geteuid(), .gid = ::getegid()}; }

Stamp ToStamp(const struct stat &info) {
  Stamp stamp;
  stamp.dev = static_cast<std::uint64_t>(info.st_dev);
  stamp.ino = static_cast<std::uint64_t>(info.st_ino);
  stamp.size = static_cast<std::uint64_t>(info.st_size);
  stamp.mtime_ns =
      static_cast<std::int64_t>(info.st_mtim.tv_sec) * kNanosecondsPerSecond +
      info.st_mtim.tv_nsec;
  stamp.ctime_ns =
      static_cast<std::int64_t>(info.st_ctim.tv_sec) * kNanosecondsPerSecond +
      info.st_ctim.tv_nsec;
  return stamp;
}

std::expected<kit::UniqueFd, int> OpenFolder(int parent,
                                             const std::string &name) {
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  kit::UniqueFd folder(::openat(
      parent, name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
  if (!folder.Valid()) {
    return std::unexpected(errno);
  }
  return folder;
}

std::expected<RegularFile, int> OpenRegular(
    int folder, const std::string &name, const std::optional<Stamp> &walked) {
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  kit::UniqueFd fd(::openat(folder, name.c_str(),
                            O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
  if (!fd.Valid()) {
    return std::unexpected(errno);
  }
  RegularFile file;
  if (::fstat(fd.Get(), &file.info) != 0) {
    return std::unexpected(errno);
  }
  if (!S_ISREG(file.info.st_mode)) {
    return std::unexpected(EINVAL);
  }
  if (walked.has_value() &&
      (walked->dev != static_cast<std::uint64_t>(file.info.st_dev) ||
       walked->ino != static_cast<std::uint64_t>(file.info.st_ino))) {
    return std::unexpected(ENOENT);
  }
  file.fd = std::move(fd);
  return file;
}

std::expected<std::string, int> ReadAtMost(int fd, std::size_t limit) {
  std::string text;
  std::array<char, kChunk> buffer{};
  while (text.size() <= limit) {
    const ssize_t got = ::read(fd, buffer.data(), buffer.size());
    if (got < 0) {
      if (errno == EINTR) {
        continue;
      }
      return std::unexpected(errno);
    }
    if (got == 0) {
      break;
    }
    text.append(buffer.data(), static_cast<std::size_t>(got));
  }
  // One byte over the limit tells a file that is too large.
  if (text.size() > limit + 1) {
    text.resize(limit + 1);
  }
  return text;
}

std::expected<void, int> ChangeMode(int dir, const std::string &name,
                                    std::uint32_t mode) {
  // musl 1.2.6's wrapper calls `fchmodat2` first, which a 7.3 kernel has, so
  // it needs no /proc.
  if (::fchmodat(dir, name.c_str(), mode, AT_SYMLINK_NOFOLLOW) != 0) {
    return std::unexpected(errno);
  }
  return {};
}

void ForEachEntry(int folder,
                  const std::function<bool(const std::string &)> &visit) {
  const int copy = ::dup(folder);
  if (copy < 0) {
    return;
  }
  DIR *stream = ::fdopendir(copy);
  if (stream == nullptr) {
    ::close(copy);
    return;
  }
  // The duplicate shares the folder's offset, which another walk may have
  // moved.
  ::rewinddir(stream);
  while (const dirent *entry = ::readdir(stream)) {
    const std::string name(std::data(entry->d_name));
    if (name != "." && name != ".." && !visit(name)) {
      break;
    }
  }
  ::closedir(stream);
}

std::expected<std::string, int> MoveAsideEntry(int folder,
                                               const std::string &name) {
  // Only what is named after the entry matters to its copies.
  const std::string prefix = name + ".broken-";
  std::vector<std::string> copies;
  ForEachEntry(folder, [&](const std::string &entry) {
    if (entry.starts_with(prefix)) {
      copies.push_back(entry);
    }
    return true;
  });
  const std::set<std::string> taken(copies.begin(), copies.end());
  std::string aside =
      AsideName(name, static_cast<std::int64_t>(std::time(nullptr)), taken);
  if (auto renamed = Rename(folder, name, aside, kRenameNoReplace);
      !renamed.has_value()) {
    return std::unexpected(renamed.error());
  }
  copies.push_back(aside);
  for (const std::string &old : Prune(name, copies)) {
    RemoveTree(folder, old);
  }
  return aside;
}

namespace {

// The log line for a file moved aside: unreadable when its copy failed, else
// not a file.
std::string MovedAsideNotice(const std::string &path,
                             std::optional<int> copy_error,
                             const std::string &moved) {
  return copy_error.has_value()
             ? messages::CannotReadOrReplace(path, *copy_error, moved)
             : messages::NotA(path, "file", moved);
}

// An errno as the failure of a step.
FileFailure ToFailure(int error) { return FileFailure{error}; }

}  // namespace

std::expected<bool, FileFailure> Tree::RepairFolder(int parent,
                                                    const std::string &name,
                                                    const std::string &path,
                                                    const EntryFacts &facts,
                                                    Repair repair) const {
  switch (repair) {
    case Repair::kNone:
    case Repair::kLeave:
      return true;
    case Repair::kCreate:
      if (::mkdirat(parent, name.c_str(), kPrivateMode) != 0 &&
          errno != EEXIST) {
        return std::unexpected(FileFailure{errno});
      }
      [[fallthrough]];
    case Repair::kChmod:
      return ChangeMode(parent, name, kFolderMode)
          .transform([] { return false; })
          .transform_error(ToFailure);
    case Repair::kMoveAsideThenCreate:
      return MoveAsideEntry(parent, name)
          .transform([&](const std::string &moved) {
            log_.Line(messages::NotA(path, "folder", moved));
            return false;
          })
          .transform_error(ToFailure);
    case Repair::kReplaceByCopy:
      return ReplaceByCopy(parent, name, Layout::StagingFolder(name), true)
          .transform([&](const std::string &replaced) {
            log_.Line(
                messages::WrongOwner(path, facts.uid, facts.gid, replaced));
            return false;
          })
          .transform_error([](const ReplaceError &failed) {
            return ToFailure(failed.error);
          });
  }
  return false;
}

std::expected<kit::UniqueFd, FileFailure> Tree::EnsureFolder(
    int parent, const std::string &name, const std::string &path,
    bool reserved) const {
  // R24: a leftover staging copy of any kind is removed first.
  RemoveTree(parent, Layout::StagingFolder(name));
  for (int round = 0; round < kRepairRounds; ++round) {
    const EntryFacts facts = FactsOf(parent, name);
    const Repair repair = Decide(
        facts, EntryRule{.kind = EntryKind::kFolder, .mode = kFolderMode},
        owner_, reserved);
    const auto repaired = RepairFolder(parent, name, path, facts, repair);
    if (!repaired.has_value()) {
      return std::unexpected(repaired.error());
    }
    if (*repaired) {
      auto opened = OpenFolder(parent, name);
      if (!opened.has_value()) {
        return std::unexpected(FileFailure{opened.error()});
      }
      return std::move(*opened);
    }
  }
  return std::unexpected(FileFailure{EIO});
}

std::expected<kit::UniqueFd, FileFailure> Tree::EnsureFolders(
    int root, const Address &address) const {
  auto app = EnsureFolder(root, address.app, layout_.AppPath(address),
                          is_reserved_ && is_reserved_(address.app));
  if (!app.has_value()) {
    return std::unexpected(app.error());
  }
  return EnsureFolder(app->Get(), Layout::VersionFolder(address.version),
                      layout_.VersionPath(address), false);
}

std::expected<std::optional<Prepared>, FileFailure> Tree::FinishFile(
    int folder, const std::string &name, const std::string &path, Repair repair,
    std::optional<int> copy_error) const {
  switch (repair) {
    case Repair::kCreate:
    case Repair::kLeave:
    case Repair::kReplaceByCopy:
      return Prepared{Missing{}};
    case Repair::kNone: {
      struct stat info {};
      if (::fstatat(folder, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0) {
        return std::unexpected(FileFailure{errno});
      }
      return Prepared{ToStamp(info)};
    }
    case Repair::kChmod:
      return ChangeMode(folder, name, kFileMode)
          .transform([] { return std::optional<Prepared>(); })
          .transform_error(ToFailure);
    case Repair::kMoveAsideThenCreate:
      return MoveAsideEntry(folder, name)
          .transform([&](const std::string &moved) {
            log_.Line(MovedAsideNotice(path, copy_error, moved));
            return std::optional<Prepared>(Prepared{MovedAside{}});
          })
          .transform_error(ToFailure);
  }
  return std::nullopt;
}

std::expected<Prepared, FileFailure> Tree::EnsureFile(
    int folder, const Address &address) const {
  const std::string name = Layout::FileName(address.name);
  const std::string path = layout_.FilePath(address);
  // R20: a leftover from a crash, of any kind.
  RemoveTree(folder, Layout::StagingFile(address.name));
  for (int round = 0; round < kRepairRounds; ++round) {
    const EntryFacts facts = FactsOf(folder, name);
    Repair repair =
        Decide(facts, EntryRule{.kind = EntryKind::kFile, .mode = kFileMode},
               owner_, false);
    std::optional<int> copy_error;
    if (repair == Repair::kReplaceByCopy) {
      const auto replaced =
          ReplaceByCopy(folder, name, Layout::StagingFile(address.name), false);
      if (replaced.has_value()) {
        log_.Line(messages::WrongOwner(path, facts.uid, facts.gid, *replaced));
        continue;
      }
      if (!replaced.error().copy) {
        return std::unexpected(FileFailure{replaced.error().error});
      }
      repair = AfterFailedCopy(repair);
      copy_error = replaced.error().error;
    }
    auto done = FinishFile(folder, name, path, repair, copy_error);
    if (!done.has_value()) {
      return std::unexpected(done.error());
    }
    if (const std::optional<Prepared> &prepared = *done; prepared.has_value()) {
      return *prepared;
    }
  }
  return std::unexpected(FileFailure{EIO});
}

}  // namespace solibre::config
