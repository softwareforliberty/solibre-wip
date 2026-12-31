// The default look, role and label of each kind of widget (toolkit-demo R27,
// Toolkit API): the record a new widget starts with. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_LOOKS_H_
#define SOLIBRE_TOOLKIT_CORE_LOOKS_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include <solibre/toolkit/types.h>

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
/// A pointer area: a box that lays its content out by position, draws nothing
/// of its own and takes every button, keeping every drag (canvas-slider R4,
/// R5, R10).
[[nodiscard]] Properties PointerAreaLook();
/// A label of `text`, in the body font and text colour, whose accessibility
/// label is the text.
[[nodiscard]] Properties LabelLook(std::string_view text);
/// A button of `text`, in the button fill, with its text's label.
[[nodiscard]] Properties ButtonLook(std::string_view text);
/// The text inside a button: the body font in the button's text colour,
/// centred.
[[nodiscard]] Properties ButtonTextLook(std::string_view text);
/// A select (toolkit-showcase R24): a button in the `select` role, padded 0
/// by 8 with 8 between its title and its chevron.
[[nodiscard]] Properties SelectLook(std::string_view title);
/// A field, 36 units high, in the field fill and border.
[[nodiscard]] Properties FieldLook();
/// A text area, in the text area fill with no border, its text in the mono
/// font.
[[nodiscard]] Properties TextAreaLook();
/// A grid's cell editor: a field in the grid's fill over its cell, with no
/// border, radius or focus ring, padded at its sides to the cell's text.
[[nodiscard]] Properties CellEditorLook();
/// A grid: role `grid`, 1 row by 1 column until the app sets its size.
[[nodiscard]] Properties GridLook();
/// A scroll view, whose role is a group.
[[nodiscard]] Properties ScrollLook();
/// A list.
[[nodiscard]] Properties ListLook();
/// The box a list puts each row's widget in.
[[nodiscard]] Properties ListRowLook();
/// A progress bar: a row of role `progress` that holds its track.
[[nodiscard]] Properties ProgressLook();
/// A progress bar's track, which takes the bar's width.
[[nodiscard]] Properties ProgressTrackLook();
/// The part of the track that moves.
[[nodiscard]] Properties ProgressBarLook();
/// The rest of the track, which holds the bar's place.
[[nodiscard]] Properties ProgressRestLook();
/// The cell of a progress bar's percentage, as wide and high as the widest
/// text in it, which never shrinks.
[[nodiscard]] Properties ProgressCellLook();
/// The unseen and unnamed text that sizes the cell.
[[nodiscard]] Properties ProgressWidestLook();
/// The percentage, over the cell, at its trailing end.
[[nodiscard]] Properties ProgressPercentageLook();
/// A switch: a row of its text and the switch node, centred across, with the
/// theme's gap.
[[nodiscard]] Properties SwitchLook();
/// The text of a switch, which takes the room the switch node leaves.
[[nodiscard]] Properties SwitchTextLook(std::string_view text);
/// The switch node of a switch, 40 by 24 units, labelled with the text.
[[nodiscard]] Properties SwitchTrackLook(std::string_view text);
/// An image.
[[nodiscard]] Properties ImageLook();
/// A choice node, a checkbox or, with `radio`, a radio option: its text starts
/// 24 units in, after the mark the worker draws (toolkit-showcase R22, R23).
[[nodiscard]] Properties ChoiceLook(std::string_view text, bool radio);
/// The text of a choice, which takes the room left.
[[nodiscard]] Properties ChoiceTextLook(std::string_view text);
/// The column that holds a radio group's options, 8 units apart.
[[nodiscard]] Properties RadioGroupLook();

/// A separator's box (toolkit-parts R28): 1 unit across, as long as its
/// parent gives it, along `axis`, its line stretched to fill it between the
/// insets the app sets.
[[nodiscard]] Properties SeparatorLook(Axis axis);
/// The line inside a separator, in the `separator` color.
[[nodiscard]] Properties SeparatorLineLook(Axis axis);
/// A slider's box (canvas-slider R17, R19): the role `slider`, which takes the
/// left button and keeps only its newest drag, and is a control. It places its
/// lines by position, one over the other.
[[nodiscard]] Properties SliderLook();
/// A line of a slider along `axis`, 160 units long and 24 across, which fills
/// the slider's box: the track's, inset at each end by half a knob of
/// `knob_size`, or with `knob` the knob's, which centers what it holds. With a
/// `knob_center`, for a bar that isn't in the middle, what it holds is that far
/// from the top or left edge, and not in the middle across.
[[nodiscard]] Properties SliderLineLook(
    Axis axis, bool knob, std::int32_t knob_size,
    std::optional<std::int32_t> knob_center = std::nullopt);
/// A part of a slider's track along `axis`, 4 units thick with rounded ends,
/// in the color `role`, as long as its grow factor's share.
[[nodiscard]] Properties SliderBarLook(Axis axis, std::string_view role);
/// The space either side of a slider's knob along `axis`, as long as its grow
/// factor's share.
[[nodiscard]] Properties SliderSpaceLook(Axis axis);
/// A slider's knob: round, `size` units across, with a 1-unit border, which
/// draws the slider's focus ring.
[[nodiscard]] Properties SliderKnobLook(std::int32_t size);
// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// What the line of a slider's tick marks is sized by, in units.
struct TickLineSizes {
  /// How thick the line is, across the slider.
  std::int32_t across = 0;
  /// The knob's length along the slider.
  std::int32_t knob_size = 0;
  /// A mark's thickness along the slider.
  std::int32_t mark_thickness = 0;
  /// Whether the line's cells are in the middle of the slider's box across,
  /// and not at its top or left edge.
  bool centered = true;
};

/// A tick mark: where it is from the top or left edge of its cell, and its
/// length across the slider and thickness along it, in units.
struct TickMarkShape {
  std::int32_t from = 0;
  std::int32_t length = 0;
  std::int32_t thickness = 0;
  /// The theme role it is filled with.
  std::string_view role;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The line of a slider's tick marks along `axis`, 160 units long, which fills
/// the slider's box. It is inset at each end so that a mark at the start of a
/// cell has its center where the knob's is (slider-follow-ups R7).
[[nodiscard]] Properties SliderTickLineLook(Axis axis,
                                            const TickLineSizes &sizes);
/// A cell of that line, `across` units thick, as long along `axis` as its grow
/// factor's share, which places its marks by position.
[[nodiscard]] Properties SliderTickCellLook(Axis axis, std::int32_t across);
/// A tick mark in a cell of a line along `axis`.
[[nodiscard]] Properties SliderTickMarkLook(Axis axis,
                                            const TickMarkShape &shape);
/// A split view's divider (toolkit-showcase R9): a 1-unit line the user drags
/// with the left button, stretched across its row.
[[nodiscard]] Properties DividerLook();
/// A toolbar (R21): a column 40 high, its row stretched across it.
[[nodiscard]] Properties ToolbarLook();
/// The row of a toolbar's children: padding 0 8, gap 8, centered across.
[[nodiscard]] Properties ToolbarRowLook();
/// A full-width status bar (R20, R29, R45): a column 22 high, or 32 when
/// `size` is large, its row stretched across it.
[[nodiscard]] Properties StatusBarLook(StatusBarSize size);
/// The lane of a full-width status bar, which holds its widgets' row and its
/// message's row side by side, one hidden: a row taking the bar's height,
/// its rows stretched across it (toolkit-polish-2 R5).
[[nodiscard]] Properties StatusBarLaneLook();
/// A short status bar: a small box overlaid at its parent's bottom leading
/// corner (toolkit-polish R27).
[[nodiscard]] Properties ShortStatusBarLook();
/// A status bar's text: the secondary body text, one line ending in an
/// ellipsis, taking the row's room.
[[nodiscard]] Properties StatusTextLook();
/// A breadcrumb bar (R19): a row, gap 4, centered across.
[[nodiscard]] Properties BreadcrumbLook();
/// The `›` and `…` of a breadcrumb bar: secondary body text.
[[nodiscard]] Properties BreadcrumbTextLook(std::string_view text);
/// A search field (R22): a row 160 wide, gap 4, centered across.
[[nodiscard]] Properties SearchFieldLook();
/// The clear button of a search field: a 20 by 20 box that places its text
/// and its region by position.
[[nodiscard]] Properties ClearBoxLook();
/// The `×` of the clear button, centered in its 20 by 20.
[[nodiscard]] Properties ClearTextLook();
/// The clear button's region: 20 by 20, a button to assistive tools, that
/// takes no keyboard focus.
[[nodiscard]] Properties ClearRegionLook();

/// A tab view (R70): a column of a strip of tabs, a separator and the room
/// for the selected tab's content, stretched across.
[[nodiscard]] Properties TabViewLook();

/// A link (R72): a button node in the `link` role with no fill, border or
/// padding, its text and its line laid out down.
[[nodiscard]] Properties LinkLook(std::string_view text);
/// A link's text: `font.body` in `link.text`, one line ending in an ellipsis.
[[nodiscard]] Properties LinkTextLook(std::string_view text);
/// A link's underline: a box 1 unit high in `link.text`.
[[nodiscard]] Properties LinkLineLook();

/// An icon tile (R30): a button `side` units square in the role `button`
/// labelled `name`, filled `dock.tile`, its corners 12 units round and 4 units
/// of padding, its content, an icon, centered.
[[nodiscard]] Properties IconTileLook(std::string_view name, int side);

/// A dialog's window: 420 by 160 units, which can't be resized (spreadsheet
/// R51).
inline constexpr int kDialogWidth = 420;
inline constexpr int kDialogHeight = 160;
/// The most buttons a dialog holds, and the bytes of a button's text.
inline constexpr std::size_t kMostDialogButtons = 3;
inline constexpr std::size_t kMostButtonBytes = 64;

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_LOOKS_H_
