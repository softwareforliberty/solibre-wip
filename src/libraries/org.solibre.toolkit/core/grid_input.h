// The toolkit's input of one grid (spreadsheet R16, R19, R20, R22, R34, file
// tracking R39): the worker's keys and presses, mapped to the keys a grid acts
// on and given to the grid's `GridEditor`, which keeps the selection, the
// pending edit and the open edit. The outbox has no limit here, so no key or
// press is held back for room. What a call did comes back as `GridEffects`
// for the owner to carry out. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_GRID_INPUT_H_
#define SOLIBRE_TOOLKIT_CORE_GRID_INPUT_H_

#include <cstdint>
#include <optional>
#include <string_view>

#include "grid_editor.h"
#include "protocol/app.h"
#include "scene/grid_geometry.h"

namespace solibre::toolkit::detail {

/// The grid key a worker key is, on a focused grid: arrows without Shift,
/// Tab and Enter with or without it, Escape, BackSpace, Delete, F2, and
/// printable text; none for any key with Control, Super or Alt held.
[[nodiscard]] std::optional<display::GridKey> GridKeyOf(
    const display::protocol::app::Key &key);

/// The grid key of a key in an open edit's field (R20): Tab and Enter with or
/// without Shift, Escape, and Up and Down without Shift.
[[nodiscard]] std::optional<display::GridKey> EditKeyOf(
    const display::protocol::app::Key &key);

class GridInput {
 public:
  /// A grid of `rows` by `columns`, A1 selected.
  GridInput(std::uint32_t rows, std::uint32_t columns)
      : editor_(rows, columns) {}

  /// A key on the focused grid: what it did, or none when the grid takes no
  /// such key.
  [[nodiscard]] std::optional<display::GridEffects> Key(
      const display::protocol::app::Key &key);

  /// A key in the open edit's focused field, whose text is `field_text`.
  [[nodiscard]] std::optional<display::GridEffects> EditKey(
      const display::protocol::app::Key &key, std::string_view field_text);

  /// A press on the grid at `hit`, at `time` milliseconds by the event;
  /// `field_text` is the open edit's text, which a press on another cell
  /// commits. The input counts the presses (ADR 0039): one on the same place
  /// within 500 ms of the last is that press's count plus one, up to 255.
  [[nodiscard]] display::GridEffects Press(const display::scene::GridHit &hit,
                                           std::uint64_t time,
                                           std::string_view field_text);

  /// A press on the linked field with no edit open.
  [[nodiscard]] display::GridEffects LinkedFieldPress();

  /// A press on one of the open edit's fields, which takes the focus.
  [[nodiscard]] display::GridEffects FieldPress(display::GridField field);

  [[nodiscard]] display::GridEditor &Editor() { return editor_; }
  [[nodiscard]] const display::GridEditor &Editor() const { return editor_; }

 private:
  // The last counted press: where it was, when, and its count.
  struct LastPress {
    display::scene::GridHit::Kind kind;
    display::scene::CellPos cell;
    std::uint64_t time;
    int count;
  };

  display::GridEditor editor_;
  std::optional<LastPress> last_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_GRID_INPUT_H_
