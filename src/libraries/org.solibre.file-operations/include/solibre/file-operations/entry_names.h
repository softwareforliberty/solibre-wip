// The entry names the library makes and checks (files-app R3, R5, R7, R11,
// Messages): the rules a name must keep, in Messages' order, the numbered names
// of New Folder, Move to Trash and Duplicate, and the Trash's names. Pure.
#ifndef SOLIBRE_FILE_OPERATIONS_ENTRY_NAMES_H_
#define SOLIBRE_FILE_OPERATIONS_ENTRY_NAMES_H_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace solibre::fileoperations {

/// The most bytes a name has (R5).
inline constexpr std::size_t kMostNameBytes = 255;

/// The most bytes a Trash entry's name has, numbering included, so that its
/// record's name, with `.kdl`, fits in 255 (Trash folder).
inline constexpr std::size_t kMostTrashNameBytes = 251;

/// A rule a name breaks, in the order Messages gives them.
enum class NameRule : std::uint8_t {
  kEmpty,    ///< A name can't be empty
  kSlash,    ///< A name can't contain /
  kDot,      ///< A name can't be . or ..
  kTooLong,  ///< A name can be at most 255 bytes
  kTaken     ///< <name> is already taken
};

/// The first of the rules that depend on the name alone (`kEmpty` to
/// `kTooLong`) that `name` breaks, if it breaks one. Whether the name is taken
/// depends on the folder, and is the operations' to check.
[[nodiscard]] std::optional<NameRule> ShapeRule(std::string_view name);

/// Whether a name is taken in the folder it is made in.
using NameTaken = std::function<bool(const std::string &)>;

/// The numbered name of `name`, for an entry that is a folder or not: with `e`
/// its extension (empty for a folder, or the text from the last `.` of a
/// document's name when that isn't its first byte) and `b` the name less `e`
/// with `added` after it, `b` + `e`, else `b 2e`, `b 3e` and up: the lowest
/// that isn't `taken`. `b` is cut at a character boundary, so that each
/// candidate has at most `most_bytes` bytes. A name taken for ever gives its
/// last candidate rather than ending never. `most_bytes` is at least 32.
[[nodiscard]] std::string NumberedName(const std::string &name, bool folder,
                                       std::string_view added,
                                       std::size_t most_bytes,
                                       const NameTaken &taken);

/// The name of an entry in the Trash: its own, or its numbered name when
/// `taken`, at most `kMostTrashNameBytes` long.
[[nodiscard]] std::string TrashName(const std::string &name, bool folder,
                                    const NameTaken &taken);

}  // namespace solibre::fileoperations

#endif  // SOLIBRE_FILE_OPERATIONS_ENTRY_NAMES_H_
