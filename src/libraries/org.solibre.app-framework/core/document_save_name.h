// The Save window's name field (text-editor R25): what it holds at first and
// when Save is enabled. Pure.
#ifndef SOLIBRE_APP_FRAMEWORK_CORE_DOCUMENT_SAVE_NAME_H_
#define SOLIBRE_APP_FRAMEWORK_CORE_DOCUMENT_SAVE_NAME_H_

#include <string>
#include <string_view>

namespace solibre::appframework::detail {

/// What the field holds at first: the last segment of the document's `path`
/// when it is valid UTF-8, else, for an untitled document (an empty `path`) or
/// a name that isn't, `untitled`.
[[nodiscard]] std::string SuggestedName(std::string_view path,
                                        std::string_view untitled);

/// Whether Save is enabled for `name`: 1 to 255 bytes, not `.` or `..`, with
/// no `/`, and not starting with `.`.
[[nodiscard]] bool SaveEnabled(std::string_view name);

/// The path of the file `name` in `folder`, with one `/` between them.
[[nodiscard]] std::string JoinedPath(const std::string &folder,
                                     const std::string &name);

}  // namespace solibre::appframework::detail

#endif  // SOLIBRE_APP_FRAMEWORK_CORE_DOCUMENT_SAVE_NAME_H_
