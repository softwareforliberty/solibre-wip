// What Files' tests share: a folder source over a map, a clock and a pin store
// that are set by hand.
#ifndef TESTS_ORG_SOLIBRE_FILES_RENDER_FAKES_H_
#define TESTS_ORG_SOLIBRE_FILES_RENDER_FAKES_H_

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/file-operations/ports.h>
#include "../../../../../tests/support/cxx/expect.h"
#include "../core/fakes.h"
#include "browse/core/files_ports.h"

// The fakes keep what the tests read and set.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace solibre::files::testing {

using solibre::testing::Expect;

/// The home folder the tests give Files.
inline const std::string kHome = "/users/user";

/// A folder tree in memory: what reading a path gives, or ENOENT for a path it
/// does not hold. It keeps each path it was asked for.
class FakeFolders : public fileoperations::FolderSource {
 public:
  using Result = std::expected<std::vector<fileoperations::Entry>, int>;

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
    const auto counted = std::ranges::count_if(
        *found->second, [dot_names](const fileoperations::Entry &entry) {
          return entry.name != "." && entry.name != ".." &&
                 (dot_names || !entry.name.starts_with("."));
        });
    return std::min(static_cast<std::size_t>(counted), limit + 1);
  }

  /// A path resolves to itself when it is a folder the fake holds, or an entry
  /// of one that it holds; a document or other entry is no folder.
  [[nodiscard]] std::expected<fileoperations::Resolved, int> Resolve(
      const std::string &path) override {
    if (folders_.contains(path)) {
      return fileoperations::Resolved{.path = path, .folder = true};
    }
    const std::size_t slash = path.rfind('/');
    const auto parent = folders_.find(slash == 0 ? "/" : path.substr(0, slash));
    if (slash == std::string::npos || parent == folders_.end() ||
        !parent->second) {
      return std::unexpected(ENOENT);
    }
    for (const fileoperations::Entry &entry : *parent->second) {
      if (entry.name == path.substr(slash + 1)) {
        return fileoperations::Resolved{
            .path = path,
            .folder = entry.kind == fileoperations::Kind::kFolder};
      }
    }
    return std::unexpected(ENOENT);
  }

  void Set(const std::string &path,
           std::vector<fileoperations::Entry> entries) {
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
class FakeClock final : public fileoperations::Clock {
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

/// The pin store that answers as the service does, which Files' pure layer's
/// tests also use.
using FakePins = fakes::PinStore;

/// A folder entry that is a folder, and one that is a document of `size`.
[[nodiscard]] inline fileoperations::Entry Folder(const std::string &name) {
  return {.name = name, .kind = fileoperations::Kind::kFolder};
}
[[nodiscard]] inline fileoperations::Entry Document(const std::string &name,
                                                    std::uint64_t size) {
  return {.name = name, .kind = fileoperations::Kind::kDocument, .size = size};
}

/// `count` documents of no size, named f0, f1 and on.
[[nodiscard]] inline std::vector<fileoperations::Entry> Numbered(
    std::size_t count) {
  std::vector<fileoperations::Entry> entries;
  entries.reserve(count);
  for (std::size_t each = 0; each < count; ++each) {
    entries.push_back(Document("f" + std::to_string(each), 0));
  }
  return entries;
}

}  // namespace solibre::files::testing
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

#endif  // TESTS_ORG_SOLIBRE_FILES_RENDER_FAKES_H_
