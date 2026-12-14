// The default look, role and label of each kind of widget (toolkit-demo R27,
// Toolkit API): the record a new widget starts with. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_LOOKS_H_
#define SOLIBRE_TOOLKIT_CORE_LOOKS_H_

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
/// A slider node, 160 by 24 units (image-editor R4).
[[nodiscard]] Properties SliderLook(int min, int max, int value);
/// A pointer area: a region that tracks drags (image-editor R2).
[[nodiscard]] Properties PointerAreaLook();
/// A color well, 32 by 32 units, whose label is its color's hex text.
[[nodiscard]] Properties ColorWellLook(std::string_view hex);
/// The box inside a color well, which shows the color.
[[nodiscard]] Properties ColorWellInnerLook(std::string_view hex);
/// The border width of a color well, active or not.
[[nodiscard]] int ColorWellBorderWidth(bool active);
/// The border color role of a color well, active or not.
[[nodiscard]] std::string_view ColorWellBorder(bool active);
/// A palette: a box of absolutely placed swatches.
[[nodiscard]] Properties PaletteLook();
/// A swatch of a palette, 16 by 16 units in the color's hex text.
[[nodiscard]] Properties SwatchLook(std::string_view hex);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_LOOKS_H_
