// What Files' folder list needs of the world (desktop R54, R55; files-app R23,
// R27, R33): the entries of a folder, the folders' counts, the time and the
// pinned folders. The edges implement them; the core and its tests do not
// touch the system.
#ifndef SOLIBRE_FILES_CORE_FILES_PORTS_H_
#define SOLIBRE_FILES_CORE_FILES_PORTS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

namespace solibre::files {

/// What an entry of a folder is, as Files tells it.
enum class Kind : std::uint8_t { kFolder, kDocument, kLink, kOther };

/// An entry of a folder, as the file system gives it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the port gives and the listing reads.
struct Entry {
  std::string name;
  Kind kind = Kind::kOther;
  std::uint64_t size = 0;
  /// Its own modified time (a link's, not its target's), in seconds since the
  /// epoch, or none when it can't be read.
  std::optional<std::int64_t> modified = std::nullopt;
  /// Its permission bits.
  std::uint32_t mode = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The most entries a folder shows. A source reads one more, which is how
/// Files knows there are more.
inline constexpr std::size_t kMostEntries = 10000;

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
  /// `dot_names` is true, `.` and `..` never, up to `limit + 1`; or the errno
  /// of a folder that can't be read. It reads no entry's state.
  [[nodiscard]] virtual std::expected<std::size_t, int> Count(
      const std::string &path, bool dot_names, std::size_t limit) = 0;
};

// jscpd:ignore-start (a port class's deleted copies and virtual destructor)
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

/// What keeps the pinned folders' paths (R19, R20).
class PinStore {
 public:
  PinStore() = default;
  PinStore(const PinStore &) = delete;
  PinStore &operator=(const PinStore &) = delete;
  PinStore(PinStore &&) = delete;
  PinStore &operator=(PinStore &&) = delete;
  virtual ~PinStore() = default;

  /// The paths last heard or stored, in order: a plain read.
  [[nodiscard]] virtual std::vector<std::string> Pinned() = 0;
  /// Keeps `paths` as the pinned folders.
  virtual void Store(std::vector<std::string> paths) = 0;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_FILES_PORTS_H_
