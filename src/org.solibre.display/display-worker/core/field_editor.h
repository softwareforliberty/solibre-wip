// A field's editing state (R28 to R33, R35): the caret and the end of the
// selection that stays put, the sideways scroll that keeps the caret in the
// box, and the last press for a double press. It edits by graphemes in logical
// order, and by words, over the field's text and its `TextLayout`, whose caret
// stops are the grapheme boundaries and whose segments are the words. Caret
// and anchor are always grapheme boundaries of the text it was last given.
// Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FIELD_EDITOR_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FIELD_EDITOR_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "text_layout.h"

namespace solibre::display {

/// The keys of the spec's Field keys table that edit or move (Ctrl is either
/// Control key).
enum class FieldKey : std::uint8_t {
  kLeft,
  kRight,
  kWordLeft,
  kWordRight,
  kHome,
  kEnd,
  kBackspace,
  kDelete,
  kWordBackspace,
  kWordDelete,
  kSelectAll,
};

/// What an editor reads of its field: the text, its layout, and the device
/// pixels in a logical unit. The layout is that of the text, and outlives the
/// call.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain triple that one call reads.
struct FieldView {
  std::string_view text;
  const TextLayout *layout = nullptr;
  double scale = 1;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The most bytes a field holds (Limits).
inline constexpr std::size_t kFieldMaxBytes = 1024;
/// R32's double press: within this many microseconds and units.
inline constexpr std::int64_t kDoublePressMicroseconds = 500'000;
inline constexpr double kDoublePressUnits = 4.0;
/// R28's caret: shown for 500 ms and hidden for 500 ms in turn, and shown for
/// good this long after the last event.
inline constexpr std::int64_t kCaretHalfPeriod = 500'000;
inline constexpr std::int64_t kCaretSettles = 10'000'000;

/// Whether `text` is printable (display-core R23's rule): well-formed UTF-8
/// with no code point below U+0020 and none from U+007F to U+009F, and not
/// empty.
[[nodiscard]] bool IsPrintable(std::string_view text);

/// How many code points `text` holds (well-formed UTF-8).
[[nodiscard]] std::size_t CodePoints(std::string_view text);

class FieldEditor {
 public:
  /// An editor of a field whose text ends at byte `end`: the caret there and
  /// no selection.
  explicit FieldEditor(std::size_t end = 0) : caret_(end), anchor_(end) {}

  /// A key of the Field keys table (R31). `shift` extends the selection from
  /// where it began, or without one starts it at the caret; a move without
  /// it clears the selection. Gives the new text of a key that changed it (a
  /// deletion).
  [[nodiscard]] std::optional<std::string> Key(FieldKey key, bool shift,
                                               const FieldView &view);

  /// Typed text (R30, R29): it replaces the selection and the caret goes
  /// after it. Gives the new text, unless the typed text is not printable or
  /// the field would then hold more than `max_length` code points or 1,024
  /// bytes, when nothing changes.
  [[nodiscard]] std::optional<std::string> Insert(std::string_view typed,
                                                  std::uint16_t max_length,
                                                  const FieldView &view);

  /// A left press at `x` device pixels in the layout (R32): the caret to the
  /// nearest boundary; with `shift`, the selection extends to it; a second
  /// press within 500 ms and 4 units of the first selects the segment under
  /// it, a word or not. `now` is in microseconds.
  void PressAt(double x, bool shift, std::int64_t now, const FieldView &view);

  /// The pointer moves with the button held, to `x` in the layout: the
  /// selection runs from where the press began to the nearest boundary.
  void DragTo(double x, const FieldView &view);

  /// The text changed under the editor, as an edit of the editor's own
  /// does: caret and anchor stay where they were when the text has a boundary
  /// there, else go to the nearest one before.
  void Settle(const FieldView &view);

  /// The text was set by the app (R35): the caret to its end, nothing
  /// selected.
  void TextChanged(const FieldView &view);

  /// The field took the focus at `now` (microseconds), or its window took
  /// keyboard focus: the caret starts shown (R28).
  void TakeFocus(std::int64_t now);

  /// A key or pointer event of the window at `now` (R28).
  void Touch(std::int64_t now);

  /// Whether the caret is shown at `now`: 500 ms shown and 500 ms hidden in
  /// turn from the focus while the window has keyboard focus (`focused`),
  /// and shown for good 10 seconds after the later of the last event and the
  /// focus (R28).
  [[nodiscard]] bool CaretShown(std::int64_t now, bool focused) const;

  /// When the caret next changes, after `now`, while it blinks; nothing when
  /// it does not (R46).
  [[nodiscard]] std::optional<std::int64_t> NextBlink(std::int64_t now,
                                                      bool focused) const;

  /// The caret, and the end of the selection that does not move, as bytes.
  [[nodiscard]] std::size_t Caret() const { return caret_; }
  [[nodiscard]] std::size_t Anchor() const { return anchor_; }

  /// The selected bytes, `[first, last)`, or nothing when none is.
  [[nodiscard]] std::optional<std::pair<std::size_t, std::size_t>> Selection()
      const;

  /// The sideways scroll, in device pixels, after moving it the least that
  /// keeps the caret inside `inner_width` device pixels (R33).
  [[nodiscard]] double Scroll(const FieldView &view, double inner_width);

 private:
  [[nodiscard]] std::optional<std::string> Delete(FieldKey key,
                                                  const FieldView &view);
  /// The editor's own caret and anchor on the boundaries of the view's text.
  void Snap(const FieldView &view);

  std::size_t caret_ = 0;
  std::size_t anchor_ = 0;
  double scroll_ = 0;
  /// The last press, for a double press.
  std::optional<std::int64_t> press_time_;
  double press_x_ = 0;
  /// When the field took the focus, and the later of that and the last key or
  /// pointer event, in microseconds.
  std::int64_t focus_time_ = 0;
  std::int64_t event_time_ = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FIELD_EDITOR_H_
