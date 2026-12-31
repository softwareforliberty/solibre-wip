// The system edge of the file-operations library (file-libraries R1, R2;
// files-app R23, R27, R33): the folders read with no symbolic link followed,
// the clock, the file system and the Trash's records over the system's calls,
// and the built-in user's home and Trash folders. For a program's `main.cc`
// and for tests; no core names it.
#ifndef SOLIBRE_FILE_OPERATIONS_SYSTEM_H_
#define SOLIBRE_FILE_OPERATIONS_SYSTEM_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/file-operations/ports.h>

namespace solibre::fileoperations {

/// Reads folders, and tells what a path resolves to; follows a link only in
/// `Resolve`.
class SysFolders final : public FolderSource {
 public:
  /// Reads the folder at `path`, which is not a symlink: each entry's name,
  /// its kind, size, modified time and permission bits from `fstatat` without
  /// following a link. It stops after `kMostEntries + 1` entries, counted
  /// before any filter, in the file system's order. The errno of a folder that
  /// can't be opened or listed.
  [[nodiscard]] std::expected<std::vector<Entry>, int> Read(
      const std::string &path) override;

  /// Counts the entries of the folder at `path` from its listing alone, with
  /// no `fstatat`, up to `limit + 1`; the errno of a folder that can't be
  /// opened (a symlink is not followed) or listed.
  [[nodiscard]] std::expected<std::size_t, int> Count(
      const std::string &path, bool dot_names, std::size_t limit) override;

  /// `realpath`, the one call that follows links, then `fstatat` of the real
  /// path for whether it is a folder; the errno of a path that doesn't
  /// resolve.
  [[nodiscard]] std::expected<Resolved, int> Resolve(
      const std::string &path) override;

  /// Whether the folder at `path` can be written to and entered, by
  /// `faccessat` with `W_OK | X_OK`; false when it can't, or on any error.
  [[nodiscard]] bool Writable(const std::string &path) override;
};

/// The system's clocks: the monotonic clock in milliseconds and the time of
/// day in seconds.
class SysClock final : public Clock {
 public:
  [[nodiscard]] std::uint64_t Steady() const override;
  [[nodiscard]] std::int64_t Utc() const override;
};

/// The file system for the operations: every call walks its path one folder at
/// a time and follows no symbolic link, at any segment, and replaces no entry.
class SysFileSystem final : public FileSystem {
 public:
  /// The entry at `path`: what `fstatat` tells of it with
  /// `AT_SYMLINK_NOFOLLOW`, and its device and inode number.
  [[nodiscard]] std::expected<Described, int> Describe(
      const std::string &path) override;

  [[nodiscard]] bool Exists(const std::string &path) override;

  /// The names of the entries of the folder at `path` that `readdir` gives,
  /// the dot entries left out, at most `limit`.
  [[nodiscard]] std::expected<std::vector<std::string>, int> Names(
      const std::string &path, std::size_t limit) override;

  /// `mkdirat`, with 0700 or 0777 less the umask.
  [[nodiscard]] std::expected<void, int> MakeFolder(const std::string &path,
                                                    Privacy privacy) override;

  /// `renameat2` with `RENAME_NOREPLACE`, made through `syscall` since musl
  /// declares no `renameat2`: `EEXIST` when anything is at `to`.
  [[nodiscard]] std::expected<void, int> Move(const std::string &from,
                                              const std::string &to) override;

  [[nodiscard]] std::expected<void, int> RemoveEmptyFolder(
      const std::string &path) override;

  /// Removes the entry and what is in it, a link as a link, by `unlinkat`
  /// from the folder that holds each.
  [[nodiscard]] std::expected<void, int> RemoveTree(
      const std::string &path) override;

  /// Walks the entry, counting, until a limit is passed or a special file is
  /// met.
  [[nodiscard]] std::expected<Surveyed, int> Survey(
      const std::string &path, std::uint64_t most_bytes,
      std::size_t most_entries) override;

  /// Copies a document's bytes with `copy_file_range` and its mode, a link as
  /// a link by `readlinkat` and `symlinkat`, a folder with its contents. A
  /// failure removes what was copied; `EEXIST` removes nothing.
  [[nodiscard]] std::expected<void, int> Copy(const std::string &from,
                                              const std::string &to) override;
};

/// The built-in user's home folder, `/users/<name>`.
[[nodiscard]] std::string HomeFolder();

/// The built-in user's Trash folder, `/users/<name>/library/trash`.
[[nodiscard]] std::string TrashFolder();

/// The most bytes a record has.
inline constexpr std::size_t kMostRecordBytes = 4096;

/// The Trash's records on the file system (files-app R7, R9, Trash folder):
/// one KDL v2 file for each entry, `records/<entry name>.kdl`, holding
/// `trashed origin="<absolute path>" date="<RFC 3339 UTC>"`.
class SysTrashRecords final : public TrashRecords {
 public:
  /// Records in the folder at `folder`, which holds nothing but them, and need
  /// not exist until the first is written.
  explicit SysTrashRecords(std::string folder) : folder_(std::move(folder)) {}

  /// The origin of the record of `name`: a regular file of at most 4 KiB, read
  /// with no link followed, of KDL v2 holding one `trashed` node whose
  /// `origin` property is a string. Nothing for any other file.
  [[nodiscard]] std::optional<std::string> Origin(
      const std::string &name) override;

  /// Writes the record with mode 0600 and `O_EXCL`, so that no record is
  /// replaced, `date` being `utc` as RFC 3339 in UTC; removes a record it
  /// can't write whole.
  [[nodiscard]] std::expected<void, int> Write(const std::string &name,
                                               const std::string &origin,
                                               std::int64_t utc) override;

  [[nodiscard]] std::expected<void, int> Remove(
      const std::string &name) override;

  /// Whether a file, of any kind, is at the record's path.
  [[nodiscard]] bool Exists(const std::string &name) override;

 private:
  std::string folder_;
};

}  // namespace solibre::fileoperations

#endif  // SOLIBRE_FILE_OPERATIONS_SYSTEM_H_
