// What the worker and the toolkit's grid editor both name of a grid: the keys
// it acts on, the two fields an edit lives in, and the pending and commit text
// as drawn. Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_GRID_KEYS_H_
#define SOLIBRE_DISPLAY_SCENE_GRID_KEYS_H_

#include <cstdint>
#include <optional>
#include <string_view>

namespace solibre::display {

/// The keys a grid acts on, as `Interaction` maps them (R16, R19, R20, R22).
enum class GridKey : std::uint8_t {
  kLeft,
  kRight,
  kUp,
  kDown,
  kTab,
  kShiftTab,
  kEnter,
  kShiftEnter,
  kEscape,
  kBackSpace,
  kDelete,
  kF2,
  /// Printable text, given beside the key.
  kText,
  /// Any other key: it changes nothing.
  kOther,
};

/// The grid key a key is, on a focused grid, from its keysym and its text:
/// arrows without Shift, Tab and Enter with or without it, Escape, BackSpace,
/// Delete, F2 and printable text; none for any key with Control, Super or Alt
/// held (`command`). The worker uses it to leave such keys to the app, and the
/// toolkit's grid acts on them, so the two never disagree.
[[nodiscard]] std::optional<GridKey> GridKeyFor(std::uint32_t keysym,
                                                std::string_view text,
                                                bool shift, bool command);

/// The grid key of a key in an open edit's field (R20): Tab and Enter with or
/// without Shift, Escape without it, and Up and Down.
[[nodiscard]] std::optional<GridKey> EditKeyFor(std::uint32_t keysym,
                                                bool shift, bool command);

/// The fields an edit lives in.
enum class GridField : std::uint8_t { kCellEditor, kLinkedField };

/// The pending edit, as drawn.
struct PendingView {
  std::string_view text;
  /// Started by typing: the text is drawn in place of the shown text, not
  /// after it.
  bool by_typing = false;
  bool in_linked_field = false;
};

/// The text a commit draws until the app sets its cell.
struct CommitView {
  std::string_view text;
  bool after_input = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SCENE_GRID_KEYS_H_
