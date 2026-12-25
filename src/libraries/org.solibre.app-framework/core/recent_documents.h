// The app's recent documents (file-tracking R20 to R22, R24, R25): at most
// 10 paths, newest first, and the titles of their menu items. Pure.
#ifndef SOLIBRE_APP_FRAMEWORK_CORE_RECENT_DOCUMENTS_H_
#define SOLIBRE_APP_FRAMEWORK_CORE_RECENT_DOCUMENTS_H_

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace solibre::appframework::detail {

/// The most entries kept (R20).
inline constexpr std::size_t kMostRecent = 10;

/// The most bytes of an item's text before it is cut, and the most it keeps
/// of them when it is, before its `…` (R22).
inline constexpr std::size_t kMostItemBytes = 64;
inline constexpr std::size_t kCutItemBytes = 61;

class RecentDocuments {
 public:
  /// Puts `path` first and drops an older entry of it and the 11th entry
  /// (R20). A path that isn't valid UTF-8, or that is empty, never enters.
  /// Whether the list changed.
  bool Add(const std::string &path);
  /// A moved document's entry takes the new path, in place, and any other
  /// entry of it drops; a new path that isn't valid UTF-8 drops the entry
  /// (R21). Whether the list changed.
  bool Move(const std::string &from, const std::string &to);
  /// Drops the entry of `path` (R21, R23). Whether it was there.
  bool Drop(const std::string &path);
  /// Empties the list (R25). Whether it held anything.
  bool Clear();
  /// Drops every entry whose path `exists` says names nothing (R24). Whether
  /// any dropped.
  bool KeepExisting(const std::function<bool(const std::string &)> &exists);

  /// The paths, newest first.
  [[nodiscard]] const std::vector<std::string> &Paths() const { return paths_; }
  /// The text of each entry's menu item, in the same order (R22).
  [[nodiscard]] std::vector<std::string> Titles() const;

 private:
  std::vector<std::string> paths_;
};

}  // namespace solibre::appframework::detail

#endif  // SOLIBRE_APP_FRAMEWORK_CORE_RECENT_DOCUMENTS_H_
