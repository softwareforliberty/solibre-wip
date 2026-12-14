// Every line of text Files' cores give (files-app R5, R10, R26, R28,
// Messages): the name rules' and failures' lines, the status bar, the
// Properties window's title and rows, and the Empty Trash window's text. Pure.
#ifndef SOLIBRE_FILES_CORE_TEXTS_H_
#define SOLIBRE_FILES_CORE_TEXTS_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "browse/core/files_ports.h"
#include "entry_names.h"
#include "failure.h"

namespace solibre::files {

/// The line of a rule a name breaks; `name` is the display name that
/// `kTaken` names.
[[nodiscard]] std::string RuleLine(NameRule rule, const std::string &name);

/// The line of a failure, with `<strerror>` as the system words the `errno`.
[[nodiscard]] std::string FailureLine(const Failure &failure);

/// `<n> items`, `1 item`.
[[nodiscard]] std::string ItemsText(std::size_t count);

/// The selected entry the status bar names.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the view gives.
struct StatusSelection {
  std::string name;
  std::string size_text;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The status bar's text (R26): `<n> items, <size>` of the shown rows and the
/// documents' total bytes, then ` — <name>, <size>` of the selected entry.
[[nodiscard]] std::string StatusText(
    std::size_t count, std::uint64_t bytes,
    const std::optional<StatusSelection> &selected);

/// A row of the Properties window.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the view draws.
struct PropertyRow {
  std::string label;
  std::string value;

  bool operator==(const PropertyRow &other) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// `rwxr-x--- (750)`.
[[nodiscard]] std::string PermissionsText(std::uint32_t mode);

/// The Properties window's title, `<name> Properties`.
[[nodiscard]] std::string PropertiesTitle(const std::string &path);

/// The Properties window's rows (R28) for the entry at `path`: `Path`,
/// `Kind` (as `kind_text`), `Size`, `Modified` and `Permissions`.
/// `count_text` is a folder's count, as the folder list gives it.
[[nodiscard]] std::vector<PropertyRow> PropertiesRows(
    const std::string &path, const Entry &entry, const std::string &kind_text,
    const std::string &count_text);

/// The Empty Trash window's text (R10).
[[nodiscard]] std::string EmptyTrashText(std::size_t count);

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_TEXTS_H_
