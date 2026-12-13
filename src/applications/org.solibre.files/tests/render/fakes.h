// What Files' render tests share: a folder source over a map.
#ifndef TESTS_ORG_SOLIBRE_FILES_RENDER_FAKES_H_
#define TESTS_ORG_SOLIBRE_FILES_RENDER_FAKES_H_

#include <cerrno>
#include <cstdint>
#include <expected>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "browse/core/files_ports.h"

// The fakes keep what the tests read and set.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace solibre::files::testing {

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

/// A folder entry that is a folder, and one that is a document of `size`.
[[nodiscard]] inline Entry Folder(const std::string &name) {
  return {name, Kind::kFolder, 0};
}
[[nodiscard]] inline Entry Document(const std::string &name,
                                    std::uint64_t size) {
  return {name, Kind::kDocument, size};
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

}  // namespace solibre::files::testing
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

#endif  // TESTS_ORG_SOLIBRE_FILES_RENDER_FAKES_H_
