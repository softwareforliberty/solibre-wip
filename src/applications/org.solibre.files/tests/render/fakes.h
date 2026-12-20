// What Files' tests share: a folder source over a map, a clock and a pin store
// that are set by hand.
#ifndef TESTS_ORG_SOLIBRE_FILES_RENDER_FAKES_H_
#define TESTS_ORG_SOLIBRE_FILES_RENDER_FAKES_H_

#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/cxx/expect.h"
#include "browse/core/files_ports.h"

// The fakes keep what the tests read and set.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace solibre::files::testing {

using solibre::testing::Expect;

/// The home folder the tests give Files.
inline const std::string kHome = "/users/user";

/// A folder tree in memory: what reading a path gives, or ENOENT for a path it
/// does not hold. It keeps each path it was asked for.
class FakeFolders : public FolderSource {
 public:
  using Result = std::expected<std::vector<Entry>, int>;

  [[nodiscard]] Result Read(const std::string &path) override {
    reads.push_back(path);
    const auto found = folders_.find(path);
    return found == folders_.end() ? Result(std::unexpected(ENOENT))
                                   : found->second;
  }

  /// As the real one: the entries but `.` and `..`, those starting with a dot
  /// only when asked, up to `limit + 1`. It keeps each path it was asked for.
  [[nodiscard]] std::expected<std::size_t, int> Count(
      const std::string &path, bool dot_names, std::size_t limit) override {
    counts.push_back(path);
    const auto found = folders_.find(path);
    if (found == folders_.end()) {
      return std::unexpected(ENOENT);
    }
    if (!found->second) {
      return std::unexpected(found->second.error());
    }
    const auto counted =
        std::ranges::count_if(*found->second, [dot_names](const Entry &entry) {
          return entry.name != "." && entry.name != ".." &&
                 (dot_names || !entry.name.starts_with("."));
        });
    return std::min(static_cast<std::size_t>(counted), limit + 1);
  }

  void Set(const std::string &path, std::vector<Entry> entries) {
    folders_[path] = std::move(entries);
  }
  void Fail(const std::string &path, int error) {
    folders_[path] = std::unexpected(error);
  }

  std::vector<std::string> reads;
  std::vector<std::string> counts;

 private:
  std::map<std::string, Result> folders_;
};

/// The steady time a fake clock starts at, in milliseconds.
inline constexpr std::uint64_t kFirstSteadyMs = 1000;

/// A clock that is set by hand: the steady time in milliseconds and the time
/// of day in seconds.
class FakeClock final : public Clock {
 public:
  [[nodiscard]] std::uint64_t Steady() const override { return steady; }
  [[nodiscard]] std::int64_t Utc() const override { return utc; }

  std::uint64_t steady = kFirstSteadyMs;
  std::int64_t utc = 0;
};

/// A row selection held in a variable, as a list would hold it.
class FakeRowSelection final : public RowSelection {
 public:
  [[nodiscard]] std::optional<std::size_t> Selected() const override {
    return row;
  }
  void Select(std::optional<std::size_t> selected) override { row = selected; }
  void Reset(std::optional<std::size_t> selected) override {
    row = selected;
    ++resets;
  }

  std::optional<std::size_t> row;
  int resets = 0;
};

/// A pin store in memory, which keeps what it is given.
class FakePins final : public PinStore {
 public:
  [[nodiscard]] std::vector<std::string> Pinned() override { return pinned; }
  void Store(std::vector<std::string> paths) override {
    pinned = std::move(paths);
    ++stores;
  }

  std::vector<std::string> pinned;
  int stores = 0;
};

/// A folder entry that is a folder, and one that is a document of `size`.
[[nodiscard]] inline Entry Folder(const std::string &name) {
  return {.name = name, .kind = Kind::kFolder};
}
[[nodiscard]] inline Entry Document(const std::string &name,
                                    std::uint64_t size) {
  return {.name = name, .kind = Kind::kDocument, .size = size};
}

/// `count` documents of no size, named f0, f1 and on.
[[nodiscard]] inline std::vector<Entry> Numbered(std::size_t count) {
  std::vector<Entry> entries;
  entries.reserve(count);
  for (std::size_t each = 0; each < count; ++each) {
    entries.push_back(Document("f" + std::to_string(each), 0));
  }
  return entries;
}

/// A pipe, which stands for a config's descriptor: its read end is readable
/// while it holds a byte.
class Pipe {
 public:
  Pipe() {
    std::array<int, 2> ends{-1, -1};
    Expect(::pipe(ends.data()) == 0);
    read_ = ends.at(0);
    write_ = ends.at(1);
  }
  ~Pipe() {
    ::close(read_);
    ::close(write_);
  }
  Pipe(const Pipe &) = delete;
  Pipe &operator=(const Pipe &) = delete;
  Pipe(Pipe &&) = delete;
  Pipe &operator=(Pipe &&) = delete;

  /// The read end.
  [[nodiscard]] int Descriptor() const { return read_; }
  /// Makes the read end readable.
  void Put() const { Expect(::write(write_, "x", 1) == 1); }
  /// Empties it again.
  void Take() const {
    char byte = 0;
    Expect(::read(read_, &byte, 1) == 1);
  }

 private:
  int read_ = -1;
  int write_ = -1;
};

}  // namespace solibre::files::testing
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

#endif  // TESTS_ORG_SOLIBRE_FILES_RENDER_FAKES_H_
