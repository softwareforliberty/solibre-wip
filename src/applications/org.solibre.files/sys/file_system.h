// The file system for Files' operations (files-app R3 to R13, R15, Q1): every
// call walks its path one folder at a time and follows no symbolic link, at
// any segment, and replaces no entry; only `Resolve` follows links.
#ifndef SOLIBRE_FILES_SYS_FILE_SYSTEM_H_
#define SOLIBRE_FILES_SYS_FILE_SYSTEM_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include "core/system_ports.h"

namespace solibre::files {

class SysFileSystem final : public FileSystem {
 public:
  /// The entry at `path`: what `fstatat` tells of it with
  /// `AT_SYMLINK_NOFOLLOW`, and its device and inode number.
  [[nodiscard]] std::expected<Described, int> Describe(
      const std::string &path) override;

  [[nodiscard]] bool Exists(const std::string &path) override;

  /// The names of the entries of the folder at `path` that `readdir` gives,
  /// `.` and `..` left out, at most `limit`.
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

  /// `realpath`: the one call that follows links.
  [[nodiscard]] std::expected<std::string, int> Resolve(
      const std::string &path) override;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_SYS_FILE_SYSTEM_H_
