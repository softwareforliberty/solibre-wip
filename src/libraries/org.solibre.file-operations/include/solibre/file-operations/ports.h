// What the file-operations library needs of the world (file-libraries R1;
// files-app R23, R27, R33): the entries of a folder, the folders' counts and
// the lookup of a path, the time, the file system and the Trash's records.
// The system edge implements them; the cores and their tests do not touch the
// system. Pure.
#ifndef SOLIBRE_FILE_OPERATIONS_PORTS_H_
#define SOLIBRE_FILE_OPERATIONS_PORTS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

namespace solibre::fileoperations {

/// What an entry of a folder is, as the file system tells it.
enum class Kind : std::uint8_t { kFolder, kDocument, kLink, kOther };

/// An entry of a folder, as the file system gives it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the port gives and the listing reads.
struct Entry {
  /// The entry's own name.
  std::string name;
  /// What the entry is.
  Kind kind = Kind::kOther;
  /// The entry's size in bytes.
  std::uint64_t size = 0;
  /// Its own modified time (a link's, not its target's), in seconds since the
  /// epoch, or none when it can't be read.
  std::optional<std::int64_t> modified = std::nullopt;
  /// Its permission bits.
  std::uint32_t mode = 0;
};

/// What a path is after every link in it is followed (Go to Folder's lookup).
struct Resolved {
  /// The real path.
  std::string path;
  /// Whether the entry there is a folder.
  bool folder = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The most entries a folder shows. A source reads one more, which is how a
/// caller knows there are more.
inline constexpr std::size_t kMostEntries = 10000;

// jscpd:ignore-start (a port class's deleted copies and virtual destructor)
/// What reads a folder.
class FolderSource {
 public:
  FolderSource() = default;
  FolderSource(const FolderSource &) = delete;
  FolderSource &operator=(const FolderSource &) = delete;
  FolderSource(FolderSource &&) = delete;
  FolderSource &operator=(FolderSource &&) = delete;
  virtual ~FolderSource() = default;

  /// The entries of the folder at `path`, in the file system's order, names
  /// starting with a dot among them, and at most `kMostEntries + 1` of them;
  /// or the errno of a folder that can't be read.
  [[nodiscard]] virtual std::expected<std::vector<Entry>, int> Read(
      const std::string &path) = 0;

  /// How many entries the folder at `path` holds, dot names counted only when
  /// `dot_names` is true, and never the dot entries, up to `limit + 1`; or the
  /// errno of a folder that can't be read. It reads no entry's state.
  [[nodiscard]] virtual std::expected<std::size_t, int> Count(
      const std::string &path, bool dot_names, std::size_t limit) = 0;

  /// The real path of `path`, every link followed, and whether it is a folder;
  /// or the errno of a path that doesn't resolve.
  [[nodiscard]] virtual std::expected<Resolved, int> Resolve(
      const std::string &path) = 0;

  /// Whether the app may make, rename and remove entries in the folder at
  /// `path` (files-whole-filesystem R11); false on any error, such as a path
  /// that doesn't exist or isn't a folder.
  [[nodiscard]] virtual bool Writable(const std::string &path) = 0;
};

/// What tells the time.
class Clock {
 public:
  Clock() = default;
  Clock(const Clock &) = delete;
  Clock &operator=(const Clock &) = delete;
  Clock(Clock &&) = delete;
  Clock &operator=(Clock &&) = delete;
  virtual ~Clock() = default;

  /// A steady time in milliseconds, of which only differences mean anything.
  [[nodiscard]] virtual std::uint64_t Steady() const = 0;
  /// The time of day in seconds since the epoch, UTC.
  [[nodiscard]] virtual std::int64_t Utc() const = 0;
};
// jscpd:ignore-end

/// What an entry is, as the file system tells it: the same device and inode
/// number of an entry that was only renamed.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the port gives and the core compares.
struct Identity {
  /// The device number.
  std::uint64_t device = 0;
  /// The inode number.
  std::uint64_t inode = 0;

  /// Whether both name the same entry.
  bool operator==(const Identity &other) const = default;
};

/// An entry as `Describe` gives it: what the folder list reads of it, and who
/// it is.
struct Described {
  /// What the folder list reads of the entry.
  Entry entry;
  /// Who the entry is.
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

/// The mode of a folder that the operations make.
enum class Privacy : std::uint8_t {
  kShared,  ///< 0777 less the umask, as New Folder makes.
  kPrivate  ///< 0700, as the Trash's folders.
};

// jscpd:ignore-start (a port class's deleted copies and virtual destructor)
/// What the operations do to the file system. A path is absolute, and no call
/// follows a symbolic link; none replaces an entry.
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
  /// The names of the entries of the folder at `path`, the dot entries left
  /// out, at most `limit` of them, in the file system's order; or the errno.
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
// jscpd:ignore-end

}  // namespace solibre::fileoperations

#endif  // SOLIBRE_FILE_OPERATIONS_PORTS_H_
