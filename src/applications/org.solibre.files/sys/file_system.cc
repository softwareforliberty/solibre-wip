#include "file_system.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <fcntl.h>
#include <stdlib.h>  // NOLINT(modernize-deprecated-headers): realpath
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <memory>
#include <string>
#include <vector>
// jscpd:ignore-end

#include "browse/core/files_ports.h"
#include "core/system_ports.h"
#include "descriptors.h"
#include "file_tree.h"

namespace solibre::files {

namespace {

// RENAME_NOREPLACE, which musl has no header for.
constexpr unsigned kRenameNoReplace = 1;
constexpr mode_t kPrivateMode = 0700;
// A new folder, less the umask.
constexpr mode_t kSharedMode = 0777;
// The permission bits of a mode: the access bits, setuid, setgid and sticky.
constexpr mode_t kPermissionBits = 07777;

// jscpd:ignore-start (the browse list names the kind of a mode as this does)
Kind KindOf(mode_t mode) {
  if (S_ISDIR(mode)) {
    return Kind::kFolder;
  }
  if (S_ISREG(mode)) {
    return Kind::kDocument;
  }
  return S_ISLNK(mode) ? Kind::kLink : Kind::kOther;
}
// jscpd:ignore-end

std::expected<void, int> Succeeded(int result) {
  if (result != 0) {
    return std::unexpected(errno);
  }
  return {};
}

}  // namespace

std::expected<Described, int> SysFileSystem::Describe(const std::string &path) {
  const auto located = Locate(path);
  if (!located) {
    return std::unexpected(located.error());
  }
  struct stat info {};
  if (::fstatat(located->folder.Get(), located->name.c_str(), &info,
                AT_SYMLINK_NOFOLLOW) != 0) {
    return std::unexpected(errno);
  }
  return Described{
      .entry = {.name = located->name,
                .kind = KindOf(info.st_mode),
                .size = static_cast<std::uint64_t>(info.st_size),
                .modified = static_cast<std::int64_t>(info.st_mtim.tv_sec),
                .mode =
                    static_cast<std::uint32_t>(info.st_mode & kPermissionBits)},
      .identity = {.device = static_cast<std::uint64_t>(info.st_dev),
                   .inode = static_cast<std::uint64_t>(info.st_ino)}};
}

bool SysFileSystem::Exists(const std::string &path) {
  return Describe(path).has_value();
}

std::expected<std::vector<std::string>, int> SysFileSystem::Names(
    const std::string &path, std::size_t limit) {
  const auto folder = OpenFolderPath(path, true);
  if (!folder) {
    return std::unexpected(folder.error());
  }
  return ListNames(folder->Get(), limit);
}

std::expected<void, int> SysFileSystem::MakeFolder(const std::string &path,
                                                   Privacy privacy) {
  const auto located = Locate(path);
  if (!located) {
    return std::unexpected(located.error());
  }
  return Succeeded(
      ::mkdirat(located->folder.Get(), located->name.c_str(),
                privacy == Privacy::kPrivate ? kPrivateMode : kSharedMode));
}

std::expected<void, int> SysFileSystem::Move(const std::string &from,
                                             const std::string &to) {
  // jscpd:ignore-start (a call that takes two paths locates both)
  const auto source = Locate(from);
  const auto target = Locate(to);
  if (!source || !target) {
    return std::unexpected(source ? target.error() : source.error());
  }
  // jscpd:ignore-end
  // syscall is variadic in its C declaration, and musl has no renameat2.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return Succeeded(static_cast<int>(
      ::syscall(SYS_renameat2, source->folder.Get(), source->name.c_str(),
                target->folder.Get(), target->name.c_str(), kRenameNoReplace)));
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
}

std::expected<void, int> SysFileSystem::RemoveEmptyFolder(
    const std::string &path) {
  const auto located = Locate(path);
  if (!located) {
    return std::unexpected(located.error());
  }
  return Succeeded(
      ::unlinkat(located->folder.Get(), located->name.c_str(), AT_REMOVEDIR));
}

std::expected<void, int> SysFileSystem::RemoveTree(const std::string &path) {
  const auto located = Locate(path);
  if (!located) {
    return std::unexpected(located.error());
  }
  return RemoveEntry(located->folder.Get(), located->name);
}

std::expected<Surveyed, int> SysFileSystem::Survey(const std::string &path,
                                                   std::uint64_t most_bytes,
                                                   std::size_t most_entries) {
  const auto located = Locate(path);
  if (!located) {
    return std::unexpected(located.error());
  }
  Surveyed found;
  if (const auto surveyed = SurveyEntry(
          located->folder.Get(), located->name,
          {.most_bytes = most_bytes, .most_entries = most_entries}, found);
      !surveyed) {
    return std::unexpected(surveyed.error());
  }
  return found;
}

std::expected<void, int> SysFileSystem::Copy(const std::string &from,
                                             const std::string &to) {
  const auto source = Locate(from);
  const auto target = Locate(to);
  if (!source || !target) {
    return std::unexpected(source ? target.error() : source.error());
  }
  bool created = false;
  const auto copied = CopyEntry(source->folder.Get(), source->name,
                                target->folder.Get(), target->name, created);
  if (!copied && created) {
    // A failed copy leaves no part of it.
    [[maybe_unused]] const auto removed =
        RemoveEntry(target->folder.Get(), target->name);
  }
  return copied;
}

std::expected<std::string, int> SysFileSystem::Resolve(
    const std::string &path) {
  // The one call that follows links, which Go to Folder asks for. With no
  // buffer given, it allocates one of the size the path needs.
  // flawfinder: ignore
  char *const found = ::realpath(path.c_str(), nullptr);
  const std::unique_ptr<char, decltype(&std::free)> real(found, &std::free);
  if (!real) {
    return std::unexpected(errno);
  }
  return std::string(real.get());
}

}  // namespace solibre::files
