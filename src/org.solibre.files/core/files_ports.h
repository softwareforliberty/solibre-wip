// What Files' core needs of the world (desktop R54, R55): the entries of a
// folder and the time. The edges implement them; the core and its tests do
// not touch the system.
#ifndef SOLIBRE_FILES_CORE_FILES_PORTS_H_
#define SOLIBRE_FILES_CORE_FILES_PORTS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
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

  /// Milliseconds on a clock that only moves forward.
  [[nodiscard]] virtual std::int64_t NowMs() = 0;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_FILES_PORTS_H_
