// The Text keys and Area keys tables (text-editor R42, R43): which key, with
// which modifiers, moves or edits the text of a focused field or text area.
// Fields and areas both read it. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TEXT_KEYS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TEXT_KEYS_H_

#include <cstdint>
#include <optional>

namespace solibre::display {

/// What a key of the tables does. A move extends the selection when Shift is
/// held; the others ignore it.
enum class TextCommand : std::uint8_t {
  kLeft,
  kRight,
  kWordLeft,
  kWordRight,
  /// To the start and end of the visual line.
  kLineStart,
  kLineEnd,
  /// To the start and end of the text.
  kTextStart,
  kTextEnd,
  kBackspace,
  kDelete,
  kWordBackspace,
  kWordDelete,
  kSelectAll,
  kUndo,
  kRedo,
  /// The Area keys: a visual line up or down, a page up or down.
  kUp,
  kDown,
  kPageUp,
  kPageDown,
};

/// The modifiers held with a key. Each is true when either key of its kind is
/// held: Super either Super key, Alt either Alt key (AltGr and Meta are
/// neither), Control either Control key.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that one call reads.
struct Modifiers {
  bool shift = false;
  bool control = false;
  bool super = false;
  bool alt = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Whose keys: a field takes the Text keys, an area the Area keys as well.
enum class TextTarget : std::uint8_t { kField, kArea };

/// The command a key with its modifiers is, if it is one. A Control
/// combination is none, and so is a key with a modifier its row doesn't take.
[[nodiscard]] std::optional<TextCommand> TextCommandOf(std::uint32_t keysym,
                                                       const Modifiers &held,
                                                       TextTarget target);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TEXT_KEYS_H_
