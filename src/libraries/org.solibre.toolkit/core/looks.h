// The default look, role and label of each kind of widget (toolkit-demo R27,
// Toolkit API): the record a new widget starts with. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_LOOKS_H_
#define SOLIBRE_TOOLKIT_CORE_LOOKS_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "node_state.h"

namespace solibre::toolkit::detail {

/// The way a box lays its children out.
enum class Axis : std::uint8_t {
  /// By the children's own positions.
  kNone,
  /// Side by side.
  kRow,
  /// One below another.
  kColumn,
};

/// A box, whose role is a group.
[[nodiscard]] Properties BoxLook(Axis axis);
/// A label of `text`, in the body font and text colour, whose accessibility
/// label is the text.
[[nodiscard]] Properties LabelLook(std::string_view text);
/// A button of `text`, in the button fill, with its text's label.
[[nodiscard]] Properties ButtonLook(std::string_view text);
/// The text inside a button: the body font in the button's text colour,
/// centred.
[[nodiscard]] Properties ButtonTextLook(std::string_view text);
/// A field, 36 units high, in the field fill and border.
[[nodiscard]] Properties FieldLook();
/// A text area, in the text area fill with no border, its text in the mono
/// font.
[[nodiscard]] Properties TextAreaLook();
/// A grid: role `grid`, 1 row by 1 column until the app sets its size.
[[nodiscard]] Properties GridLook();
/// A scroll view, whose role is a group.
[[nodiscard]] Properties ScrollLook();
/// A list.
[[nodiscard]] Properties ListLook();
/// The box a list puts each row's widget in.
[[nodiscard]] Properties ListRowLook();
/// A progress bar's track.
[[nodiscard]] Properties ProgressLook();
/// The part of the track that moves.
[[nodiscard]] Properties ProgressBarLook();
/// The rest of the track, which holds the bar's place.
[[nodiscard]] Properties ProgressRestLook();
/// A switch: a row of its text and the switch node, centred across, with the
/// theme's gap.
[[nodiscard]] Properties SwitchLook();
/// The text of a switch, which takes the room the switch node leaves.
[[nodiscard]] Properties SwitchTextLook(std::string_view text);
/// The switch node of a switch, 40 by 24 units, labelled with the text.
[[nodiscard]] Properties SwitchTrackLook(std::string_view text);
/// An image.
[[nodiscard]] Properties ImageLook();

/// A dialog's window: 420 by 160 units, which can't be resized (spreadsheet
/// R51).
inline constexpr int kDialogWidth = 420;
inline constexpr int kDialogHeight = 160;
/// The font of a dialog's text.
inline constexpr std::string_view kDialogFont = "font.body";
/// The theme's roles for a dialog's padding and the gap between its parts.
inline constexpr std::string_view kDialogPadding = "card.padding";
inline constexpr std::string_view kDialogGap = "card.gap";
/// The most buttons a dialog holds, and the bytes of a button's text.
inline constexpr std::size_t kMostDialogButtons = 3;
inline constexpr std::size_t kMostButtonBytes = 64;

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_LOOKS_H_
