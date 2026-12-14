// What Files' operations need of the world (files-app R3 to R13, R15, R29,
// R33): the file system, the Trash's records and the remembered windows. The
// edges implement them; the core and its tests do not touch the system.
#ifndef SOLIBRE_FILES_CORE_SYSTEM_PORTS_H_
#define SOLIBRE_FILES_CORE_SYSTEM_PORTS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

#include "browse/core/files_ports.h"
#include "browse/core/listing.h"

namespace solibre::files {

/// What an entry is, as the file system tells it: the same device and inode
/// number of an entry that was only renamed.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the port gives and the core compares.
struct Identity {
  std::uint64_t device = 0;
  std::uint64_t inode = 0;

  bool operator==(const Identity &other) const = default;
};

/// An entry as `Describe` gives it: what the folder list reads of it, and who
/// it is.
struct Described {
  Entry entry;
  Identity identity;
};

/// What `Survey` found in an entry to copy, up to the limits it was given.
struct Surveyed {
  /// The documents' bytes in all.
  std::uint64_t bytes = 0;
  /// The entries in all, the entry itself and everything in it.
  std::size_t entries = 0;
  /// Whether something that is no folder, document or link was met.
  bool special = false;
  /// Whether it stopped, past a limit, with the rest unread.
  bool over = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The mode of a folder that Files makes.
enum class Privacy : std::uint8_t {
  kShared,  ///< 0777 less the umask, as New Folder makes.
  kPrivate  ///< 0700, as the Trash's folders.
};

// jscpd:ignore-start (a port class's deleted copies and virtual destructor)
/// What Files does to the file system. A path is absolute, and no call
/// follows a symbolic link but `Resolve`; none replaces an entry.
class FileSystem {
 public:
  FileSystem() = default;
  FileSystem(const FileSystem &) = delete;
  FileSystem &operator=(const FileSystem &) = delete;
  FileSystem(FileSystem &&) = delete;
  FileSystem &operator=(FileSystem &&) = delete;
  virtual ~FileSystem() = default;

  /// The entry at `path`, itself and not what a link points to, or the errno.
  [[nodiscard]] virtual std::expected<Described, int> Describe(
      const std::string &path) = 0;
  /// Whether anything is at `path`, a broken link included.
  [[nodiscard]] virtual bool Exists(const std::string &path) = 0;
  /// The names of the entries of the folder at `path`, `.` and `..` left out,
  /// at most `limit` of them, in the file system's order; or the errno.
  [[nodiscard]] virtual std::expected<std::vector<std::string>, int> Names(
      const std::string &path, std::size_t limit) = 0;
  /// Makes the folder at `path`, whose parent exists; `EEXIST` when anything
  /// is there.
  [[nodiscard]] virtual std::expected<void, int> MakeFolder(
      const std::string &path, Privacy privacy) = 0;
  /// Moves the entry at `from` to `to`, replacing nothing: `EEXIST` when
  /// anything is at `to`.
  [[nodiscard]] virtual std::expected<void, int> Move(
      const std::string &from, const std::string &to) = 0;
  /// Removes the folder at `path` while it is empty.
  [[nodiscard]] virtual std::expected<void, int> RemoveEmptyFolder(
      const std::string &path) = 0;
  /// Removes the entry at `path` and everything in it, links as links.
  [[nodiscard]] virtual std::expected<void, int> RemoveTree(
      const std::string &path) = 0;
  /// What the entry at `path` and everything in it holds, stopping once more
  /// than `most_bytes` of documents or `most_entries` entries are counted.
  [[nodiscard]] virtual std::expected<Surveyed, int> Survey(
      const std::string &path, std::uint64_t most_bytes,
      std::size_t most_entries) = 0;
  /// Copies the entry at `from` and everything in it to `to`, which is
  /// nothing yet: documents with their bytes and mode, links as links, folders
  /// with their contents. A failure leaves no part of it.
  [[nodiscard]] virtual std::expected<void, int> Copy(
      const std::string &from, const std::string &to) = 0;
  /// The real path of `path`, every link followed.
  [[nodiscard]] virtual std::expected<std::string, int> Resolve(
      const std::string &path) = 0;
};

/// What keeps a Trash entry's record: the path it was moved from.
class TrashRecords {
 public:
  TrashRecords() = default;
  TrashRecords(const TrashRecords &) = delete;
  TrashRecords &operator=(const TrashRecords &) = delete;
  TrashRecords(TrashRecords &&) = delete;
  TrashRecords &operator=(TrashRecords &&) = delete;
  virtual ~TrashRecords() = default;

  /// The origin of the record of the Trash entry `name`, when it has a record
  /// of the format that can be read.
  [[nodiscard]] virtual std::optional<std::string> Origin(
      const std::string &name) = 0;
  /// Writes the record of `name`, which names `origin` and the time `utc` in
  /// seconds since the epoch; the errno when it can't, or `EEXIST` when there
  /// is one.
  [[nodiscard]] virtual std::expected<void, int> Write(
      const std::string &name, const std::string &origin, std::int64_t utc) = 0;
  /// Removes the record of `name`.
  [[nodiscard]] virtual std::expected<void, int> Remove(
      const std::string &name) = 0;
  /// Whether `name` has a record file, valid or not.
  [[nodiscard]] virtual bool Exists(const std::string &name) = 0;
};

/// A remembered window: the folder it showed and its sort and hidden setting
/// (R29).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the config edge keeps and a window reads.
struct WindowRecord {
  std::string folder;
  Column column = Column::kName;
  bool descending = false;
  bool hidden = false;

  bool operator==(const WindowRecord &other) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What keeps the remembered windows.
class WindowStore {
 public:
  WindowStore() = default;
  WindowStore(const WindowStore &) = delete;
  WindowStore &operator=(const WindowStore &) = delete;
  WindowStore(WindowStore &&) = delete;
  WindowStore &operator=(WindowStore &&) = delete;
  virtual ~WindowStore() = default;

  /// The records last heard or stored, in order: a plain read.
  [[nodiscard]] virtual std::vector<WindowRecord> Load() = 0;
  /// Keeps `records`, at most 8.
  virtual void Store(std::vector<WindowRecord> records) = 0;
};
// jscpd:ignore-end

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_SYSTEM_PORTS_H_
