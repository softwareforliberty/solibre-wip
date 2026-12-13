// A LinkReader over a table, for the tests of the layers above sys/.
#ifndef SOLIBRE_UDEV_TESTS_FAKE_LINKS_H_
#define SOLIBRE_UDEV_TESTS_FAKE_LINKS_H_

#include <cerrno>
#include <expected>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>

#include "core/ports.h"

namespace solibre::udev {

/// Links by path, entries that are not links, and paths that fail to read.
/// A path in none of them is missing.
class FakeLinks : public LinkReader {
 public:
  /// Adds links, by their path relative to the root and their target.
  void AddLinks(
      std::initializer_list<std::pair<const std::string, std::string>> added) {
    links_.insert(added.begin(), added.end());
  }

  /// Adds paths that exist and are not links.
  void AddEntries(std::initializer_list<std::string> added) {
    entries_.insert(added.begin(), added.end());
  }

  /// Makes reading a path fail with an errno.
  void AddFailure(const std::string &path, int error) {
    failures_[path] = error;
  }

  [[nodiscard]] std::expected<std::optional<std::string>, int> ReadLink(
      std::string_view relative) const override {
    if (const auto failure = failures_.find(relative);
        failure != failures_.end()) {
      return std::unexpected(failure->second);
    }
    if (const auto link = links_.find(relative); link != links_.end()) {
      return link->second;
    }
    if (entries_.contains(relative)) {
      return std::optional<std::string>();
    }
    return std::unexpected(ENOENT);
  }

 private:
  std::map<std::string, std::string, std::less<>> links_;
  std::set<std::string, std::less<>> entries_;
  std::map<std::string, int, std::less<>> failures_;
};

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_TESTS_FAKE_LINKS_H_
