// What Files' render tests share: a folder source over a map, and a clock a
// test sets.
#ifndef TESTS_ORG_SOLIBRE_FILES_RENDER_FAKES_H_
#define TESTS_ORG_SOLIBRE_FILES_RENDER_FAKES_H_

#include <cerrno>
#include <cstdint>
#include <expected>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "core/files_ports.h"

// The fakes keep what the tests read and set.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace solibre::files::testing {

/// The home folder the tests give Files.
inline const std::string kHome = "/users/user";

/// A folder tree in memory: what reading a path gives, or ENOENT for a path it
/// does not hold. It keeps each path it was asked for.
class FakeFolders final : public FolderSource {
 public:
  using Result = std::expected<std::vector<Entry>, int>;

  [[nodiscard]] Result Read(const std::string &path) override {
    reads.push_back(path);
    const auto found = folders_.find(path);
    return found == folders_.end() ? Result(std::unexpected(ENOENT))
                                   : found->second;
  }

  void Set(const std::string &path, std::vector<Entry> entries) {
    folders_[path] = std::move(entries);
  }
  void Fail(const std::string &path, int error) {
    folders_[path] = std::unexpected(error);
  }

  std::vector<std::string> reads;

 private:
  std::map<std::string, Result> folders_;
};

/// A clock that only moves when the test says.
class FakeClock final : public Clock {
 public:
  [[nodiscard]] std::int64_t NowMs() override { return now; }

  std::int64_t now = 0;
};

/// A folder entry that is a folder, and one that is a document of `size`.
[[nodiscard]] inline Entry Folder(const std::string &name) {
  return {name, Kind::kFolder, 0};
}
[[nodiscard]] inline Entry Document(const std::string &name,
                                    std::uint64_t size) {
  return {name, Kind::kDocument, size};
}

}  // namespace solibre::files::testing
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

#endif  // TESTS_ORG_SOLIBRE_FILES_RENDER_FAKES_H_
