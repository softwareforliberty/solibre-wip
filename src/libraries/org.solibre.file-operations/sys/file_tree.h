// What Files' file system edge does to a whole tree (files-app R10, R11, Q1):
// lists a folder, removes, surveys and copies an entry and what is in it, each
// entry by its name in the folder that holds it, through no link.
#ifndef SOLIBRE_FILE_OPERATIONS_SYS_FILE_TREE_H_
#define SOLIBRE_FILE_OPERATIONS_SYS_FILE_TREE_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include <solibre/file-operations/ports.h>

namespace solibre::fileoperations {

/// The deepest a tree is walked, which no real folder reaches.
inline constexpr int kMostDepth = 256;

/// The names in the folder open as `folder`, `.` and `..` left out, at most
/// `limit` of them, in the order `readdir` gives them.
[[nodiscard]] std::expected<std::vector<std::string>, int> ListNames(
    int folder, std::size_t limit);

/// Removes the entry `name` of the folder open as `folder`, and what is in it.
[[nodiscard]] std::expected<void, int> RemoveEntry(int folder,
                                                   const std::string &name);

/// The limits of a survey.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the walk reads.
struct SurveyLimits {
  std::uint64_t most_bytes = 0;
  std::size_t most_entries = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Counts the entry `name` of the folder open as `folder` and what is in it
/// into `found`, until `found.over` or `found.special`.
[[nodiscard]] std::expected<void, int> SurveyEntry(int folder,
                                                   const std::string &name,
                                                   const SurveyLimits &limits,
                                                   Surveyed &found);

/// Copies the entry `name` of the folder open as `from` to `to_name` of the
/// folder open as `to`, which holds no such entry. Sets `created` once the
/// copy's own entry is made, which a failure leaves for the caller to remove.
[[nodiscard]] std::expected<void, int> CopyEntry(int from,
                                                 const std::string &name,
                                                 int to,
                                                 const std::string &to_name,
                                                 bool &created);

}  // namespace solibre::fileoperations

#endif  // SOLIBRE_FILE_OPERATIONS_SYS_FILE_TREE_H_
