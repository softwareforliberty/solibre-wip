// Walking a config's path from a scope root's descriptor, and making each
// entry match the spec's Owners and modes (R22, R24, R28, R76). Every path is
// walked by descriptor with `openat`, `fstatat` and `mkdirat`, and a link is
// never followed.
#ifndef SOLIBRE_CONFIG_SERVICE_SYS_TREE_H_
#define SOLIBRE_CONFIG_SERVICE_SYS_TREE_H_

#include <sys/stat.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "kit/unique_fd.h"
#include "service/core/layout.h"
#include "service/core/ports.h"
#include "service/core/repair.h"

namespace solibre::config {

/// The owner and group the service's entries have: its own effective ones.
[[nodiscard]] Owner ProcessOwner();

/// The stamp of what `fstat` found.
[[nodiscard]] Stamp ToStamp(const struct stat &info);

/// Opens the folder `name` of `parent` without following a link. The errno on
/// a failure.
[[nodiscard]] std::expected<kit::UniqueFd, int> OpenFolder(
    int parent, const std::string &name);

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// A regular file opened by `OpenRegular`, with what `fstat` found.
struct RegularFile {
  kit::UniqueFd fd;
  struct stat info {};
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The one way the service opens a file it reads: `O_NOFOLLOW` and
/// `O_NONBLOCK`, so a FIFO or a device another uid put there can't stall the
/// loop, then `fstat`. It must be a regular file and, when `walked` is given,
/// the one the walk's `fstatat` chose (the same device and inode). Anything
/// else is a file it can't read: `EINVAL` for another kind, and `ENOENT` for
/// a file swapped after the walk.
[[nodiscard]] std::expected<RegularFile, int> OpenRegular(
    int folder, const std::string &name,
    const std::optional<Stamp> &walked = std::nullopt);

/// Reads what a file holds up to `limit` bytes and one byte more, so a caller
/// can tell a file over the limit. The errno on a failure.
[[nodiscard]] std::expected<std::string, int> ReadAtMost(int fd,
                                                         std::size_t limit);

/// `fchmodat` with `AT_SYMLINK_NOFOLLOW`, which works on a file the caller
/// can't open. The errno on a failure.
[[nodiscard]] std::expected<void, int> ChangeMode(int dir,
                                                  const std::string &name,
                                                  std::uint32_t mode);

/// Calls `visit` with the name of each entry of a folder, one `readdir` at a
/// time, until it gives false or the entries end.
void ForEachEntry(int folder,
                  const std::function<bool(const std::string &)> &visit);

/// Moves the entry `name` of `folder` aside as the spec's Moved aside says,
/// keeps the newest 3 copies, and gives the new name or the errno.
[[nodiscard]] std::expected<std::string, int> MoveAsideEntry(
    int folder, const std::string &name);

/// The walk: who owns what, whose app folder it leaves alone, and where it
/// logs.
class Tree {
 public:
  Tree(const Layout &layout, Owner owner,
       std::function<bool(std::string_view)> is_reserved, Log &log)
      : layout_(layout),
        owner_(owner),
        is_reserved_(std::move(is_reserved)),
        log_(log) {}

  /// Makes the app folder and the version folder of `address` match their
  /// rule, walking from `root`, and gives the version folder.
  [[nodiscard]] std::expected<kit::UniqueFd, FileFailure> EnsureFolders(
      int root, const Address &address) const;

  /// Makes the config file's entry match its rule, and says what is there
  /// afterwards: its stamp, none, or a file it moved aside.
  [[nodiscard]] std::expected<Prepared, FileFailure> EnsureFile(
      int folder, const Address &address) const;

 private:
  [[nodiscard]] std::expected<kit::UniqueFd, FileFailure> EnsureFolder(
      int parent, const std::string &name, const std::string &path,
      bool reserved) const;
  /// One repair of a folder's entry: whether the folder is as it should be,
  /// or the entry was changed and is looked at again.
  [[nodiscard]] std::expected<bool, FileFailure> RepairFolder(
      int parent, const std::string &name, const std::string &path,
      const EntryFacts &facts, Repair repair) const;
  /// The end of one round for the config file: what is there afterwards, or
  /// nothing when the entry was changed and is looked at again.
  [[nodiscard]] std::expected<std::optional<Prepared>, FileFailure> FinishFile(
      int folder, const std::string &name, const std::string &path,
      Repair repair, std::optional<int> copy_error) const;

  // The layout and the log outlive the walk, which `main.cc` makes from them.
  // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
  const Layout &layout_;
  Owner owner_;
  std::function<bool(std::string_view)> is_reserved_;
  Log &log_;
  // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_SYS_TREE_H_
