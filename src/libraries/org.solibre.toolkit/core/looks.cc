#include "looks.h"

#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <solibre/toolkit/types.h>

#include "node_state.h"
#include "protocol/app.h"
#include "scene/grid_geometry.h"
#include "sides.h"
#include "tick_layout.h"
#include "values.h"

namespace solibre::toolkit::detail {
namespace {

namespace app = display::protocol::app;

// The roles of the accessibility roles the toolkit gives its widgets.
constexpr std::string_view kGroup = "group";

// The height of a field, in units.
constexpr std::int32_t kFieldHeight = 36;
// The space a field and a button keep round their text, in units.
constexpr std::string_view kFieldPadding = "8";
constexpr std::string_view kButtonPaddingAcross = "16";
// The space a list's row keeps either side of its widget, in units.
constexpr std::string_view kRowPadding = "8";
// The border a field draws, in units.
constexpr std::uint8_t kFieldBorderWidth = 1;
// The shares of the progress track that the bar and the rest take: the bar is
// three tenths of it.
constexpr std::uint16_t kBarGrow = 3;
constexpr std::uint16_t kRestGrow = 7;
// The sizes of the stock bars, a separator's line and the search field's
// clear button, in units, and the space the bars keep, as strings.
constexpr std::int32_t kSeparatorWidth = 1;
constexpr std::int32_t kToolbarHeight = 40;
constexpr std::int32_t kSmallStatusBarHeight = 22;
constexpr std::int32_t kLargeStatusBarHeight = 32;
// The curve at the short status bar's one rounded corner, in units.
constexpr std::int32_t kShortBarRadius = 6;
constexpr std::int32_t kSearchFieldWidth = 160;
constexpr std::int32_t kClearSize = 20;
constexpr std::string_view kBarPadding = "8";
constexpr std::string_view kBreadcrumbGap = "4";
// The size of a switch node, in units.
constexpr std::int32_t kSwitchWidth = 40;
constexpr std::int32_t kSwitchHeight = 24;
constexpr std::int32_t kLinkLineHeight = 1;
// A choice's text starts 24 units in: its 16-unit mark and a gap of 8. Its
// padding along keeps the mark and text 4 units from the box's edges, and a
// radio group's options are 8 units apart (toolkit-showcase R22, R23).
constexpr std::string_view kChoiceTextStart = "24";
constexpr std::string_view kChoicePaddingAlong = "4";
constexpr std::string_view kRadioGap = "8";
// A select's padding (0 above and below, 8 at the sides) and the gap between
// its title and its chevron (toolkit-showcase R24).
constexpr std::string_view kSelectPaddingAlong = "0";
constexpr std::string_view kSelectPaddingAcross = "8";
constexpr std::string_view kSelectGap = "8";
// An icon tile's corner radius and padding, in units, as the dock's tiles'.
constexpr std::string_view kTileRadius = "12";
constexpr std::string_view kTilePadding = "4";
// The bits of the left (1), right (2) and middle (4) buttons.
constexpr std::uint8_t kLeftButton = 1;
constexpr std::uint8_t kEveryButton = 7;
// A slider's sizes, in units (canvas-slider R19): its `auto` length and its
// track's thickness. Its own thickness is the tick layout's, and the knob's
// size is the slider model's, which gives it to these looks.
constexpr std::int32_t kSliderLength = 160;
constexpr std::int32_t kSliderTrackThickness = 4;
constexpr std::string_view kSliderTrackRadius = "2";
constexpr std::uint8_t kSliderKnobBorderWidth = 1;

Properties WithRole(std::string_view role) {
  Properties properties;
  properties.item.role = std::string(role);
  return properties;
}

app::Direction DirectionOf(Axis axis) {
  switch (axis) {
    case Axis::kNone:
      return app::Direction::kNone;
    case Axis::kRow:
      return app::Direction::kRow;
    case Axis::kColumn:
      return app::Direction::kColumn;
  }
  return app::Direction::kNone;
}

void PadAll(Properties &properties, std::string_view top_bottom,
            std::string_view left_right) {
  properties.container.padding_top = std::string(top_bottom);
  properties.container.padding_bottom = std::string(top_bottom);
  properties.container.padding_left = std::string(left_right);
  properties.container.padding_right = std::string(left_right);
}

}  // namespace

Properties BoxLook(Axis axis) {
  Properties properties = WithRole(kGroup);
  properties.direction = DirectionOf(axis);
  return properties;
}

Properties PointerAreaLook() {
  Properties properties = BoxLook(Axis::kNone);
  properties.pointer_buttons = kEveryButton;
  properties.keep_drags = app::KeepDrags::kEvery;
  return properties;
}

Properties LabelLook(std::string_view text) {
  Properties properties = WithRole("label");
  properties.item.label = LabelFor(text);
  properties.text = std::string(text);
  properties.font = "font.body";
  properties.colour = "text.body";
  return properties;
}

Properties ButtonLook(std::string_view text) {
  Properties properties = WithRole("button");
  properties.item.label = LabelFor(text);
  properties.container.fill = "button.fill";
  properties.container.radius = "button.radius";
  PadAll(properties, kFieldPadding, kButtonPaddingAcross);
  properties.direction = app::Direction::kRow;
  properties.justify = app::Justify::kCentre;
  properties.align_items = app::Align::kCentre;
  return properties;
}

Properties ButtonTextLook(std::string_view text) {
  Properties properties = LabelLook(text);
  properties.colour = "button.text";
  properties.align = app::TextAlign::kCentre;
  return properties;
}

Properties SelectLook(std::string_view title) {
  Properties properties = ButtonLook(title);
  properties.item.role = "select";
  PadAll(properties, kSelectPaddingAlong, kSelectPaddingAcross);
  properties.gap = std::string(kSelectGap);
  properties.justify = app::Justify::kStart;
  return properties;
}

Properties FieldLook() {
  Properties properties = WithRole("text-field");
  properties.item.height = kFieldHeight;
  properties.container.fill = "field.fill";
  properties.container.border = "field.border";
  properties.container.border_width = kFieldBorderWidth;
  properties.container.radius = "field.radius";
  PadAll(properties, kFieldPadding, kFieldPadding);
  properties.font = "font.body";
  properties.colour = "text.body";
  return properties;
}

Properties CellEditorLook() {
  Properties properties = WithRole("text-field");
  properties.item.focus_ring = false;
  properties.container.fill = "grid.fill";
  properties.container.border_width = 0;
  PadAll(properties, "0",
         std::to_string(static_cast<int>(display::scene::kGridCellPadding)));
  properties.font = "font.body";
  properties.colour = "text.body";
  return properties;
}

Properties TextAreaLook() {
  Properties properties = WithRole("text-area");
  properties.container.fill = "text-area.fill";
  PadAll(properties, kFieldPadding, kFieldPadding);
  properties.font = "font.mono";
  properties.colour = "text.body";
  return properties;
}

Properties GridLook() {
  Properties properties = WithRole("grid");
  properties.item.selection_focus = true;
  properties.rows = 1;
  properties.columns = 1;
  return properties;
}

Properties ScrollLook() { return WithRole(kGroup); }

Properties ListLook() { return WithRole("list"); }

Properties ListRowLook() {
  Properties properties = WithRole("list-item");
  properties.container.fill = "list.row.fill";
  properties.container.padding_left = std::string(kRowPadding);
  properties.container.padding_right = std::string(kRowPadding);
  properties.direction = app::Direction::kRow;
  properties.align_items = app::Align::kCentre;
  return properties;
}

Properties ProgressLook() {
  Properties properties = WithRole("progress");
  properties.direction = app::Direction::kRow;
  properties.align_items = app::Align::kStretch;
  return properties;
}

Properties ProgressTrackLook() {
  Properties properties = WithRole(kGroup);
  properties.container.fill = "progress.track";
  properties.direction = app::Direction::kRow;
  properties.align_items = app::Align::kStretch;
  properties.item.width = 0;
  properties.item.grow = 1;
  return properties;
}

Properties ProgressBarLook() {
  Properties properties = WithRole(kGroup);
  properties.container.fill = "progress.bar";
  properties.item.width = 0;
  properties.item.grow = kBarGrow;
  return properties;
}

Properties ProgressRestLook() {
  Properties properties = WithRole(kGroup);
  properties.item.width = 0;
  properties.item.grow = kRestGrow;
  return properties;
}

Properties ProgressCellLook() {
  Properties properties = BoxLook(Axis::kNone);
  properties.item.shrink = 0;
  return properties;
}

Properties ProgressWidestLook() {
  Properties properties = LabelLook("");
  properties.item.opacity = 0;
  properties.custom_label = true;
  return properties;
}

Properties ProgressPercentageLook() {
  Properties properties = LabelLook("");
  properties.align = app::TextAlign::kEnd;
  properties.item.grow = 1;
  properties.item.align_self = app::AlignSelf::kStretch;
  return properties;
}

Properties SwitchLook() {
  Properties properties = BoxLook(Axis::kRow);
  properties.gap = "card.gap";
  properties.align_items = app::Align::kCentre;
  return properties;
}

Properties SwitchTextLook(std::string_view text) {
  Properties properties = LabelLook(text);
  properties.item.grow = 1;
  return properties;
}

Properties SwitchTrackLook(std::string_view text) {
  Properties properties = WithRole("switch");
  properties.item.label = LabelFor(text);
  properties.item.width = kSwitchWidth;
  properties.item.height = kSwitchHeight;
  return properties;
}

Properties ChoiceLook(std::string_view text, bool radio) {
  Properties properties = WithRole(radio ? "radio" : "checkbox");
  properties.item.label = LabelFor(text);
  properties.choice_shape =
      radio ? app::ChoiceShape::kRadio : app::ChoiceShape::kBox;
  // The mark box is the worker's, in the first 16 units; the text follows it
  // after a gap of 8.
  properties.container.padding_left = kChoiceTextStart;
  properties.container.padding_top = kChoicePaddingAlong;
  properties.container.padding_bottom = kChoicePaddingAlong;
  properties.container.padding_right = "0";
  properties.direction = app::Direction::kRow;
  properties.align_items = app::Align::kCentre;
  return properties;
}

Properties ChoiceTextLook(std::string_view text) {
  Properties properties = LabelLook(text);
  properties.item.grow = 1;
  return properties;
}

Properties RadioGroupLook() {
  Properties properties = WithRole("radio-group");
  properties.direction = app::Direction::kColumn;
  properties.align_items = app::Align::kStart;
  properties.gap = kRadioGap;
  return properties;
}

Properties ImageLook() { return WithRole("image"); }

Properties SeparatorLook(Axis axis) {
  Properties properties = BoxLook(axis);
  (axis == Axis::kRow ? properties.item.height : properties.item.width) =
      kSeparatorWidth;
  properties.align_items = app::Align::kStretch;
  if (axis == Axis::kColumn) {
    // A vertical separator spans the height of the row it is in, whatever the
    // row aligns, as a status bar's row aligns its widgets centered (R29).
    properties.item.align_self = app::AlignSelf::kStretch;
  }
  return properties;
}

Properties SeparatorLineLook(Axis axis) {
  Properties properties = BoxLook(Axis::kNone);
  properties.container.fill = "separator";
  properties.item.grow = 1;
  (axis == Axis::kRow ? properties.item.width : properties.item.height) = 0;
  return properties;
}

Properties SliderLook() {
  Properties properties = BoxLook(Axis::kNone);
  properties.item.role = "slider";
  properties.pointer_buttons = kLeftButton;
  properties.focusable = true;
  return properties;
}

namespace {

// A line of a slider along `axis`, `thickness` units across, which fills the
// slider's box.
Properties FillingLine(Axis axis, std::int32_t thickness) {
  Properties properties = BoxLook(axis);
  const bool across = axis == Axis::kRow;
  properties.item.width = across ? kSliderLength : thickness;
  properties.item.height = across ? thickness : kSliderLength;
  properties.item.grow = 1;
  properties.item.align_self = app::AlignSelf::kStretch;
  return properties;
}

// A number of half units as a padding writes it.
std::string Halves(std::int32_t halves) {
  constexpr double kHalvesAUnit = 2;
  return std::format("{}", halves / kHalvesAUnit);
}

}  // namespace

Properties SliderLineLook(Axis axis, bool knob, std::int32_t knob_size,
                          std::optional<std::int32_t> knob_center) {
  Properties properties = FillingLine(axis, kPlainSliderThickness);
  const bool across = axis == Axis::kRow;
  properties.align_items = app::Align::kCentre;
  if (knob_center) {
    // From the edge to the knob's center, less half of what the line holds.
    properties.align_items = app::Align::kStart;
    std::string &edge = across ? properties.container.padding_top
                               : properties.container.padding_left;
    edge = std::to_string(*knob_center -
                          ((knob ? knob_size : kSliderTrackThickness) / 2));
  }
  if (knob) {
    // Which also centers a knob longer than its slider (R15).
    properties.justify = app::Justify::kCentre;
  } else {
    std::string &start = across ? properties.container.padding_left
                                : properties.container.padding_top;
    std::string &end = across ? properties.container.padding_right
                              : properties.container.padding_bottom;
    // Half the knob at each end, so that its center reaches the track's ends.
    start = std::to_string(knob_size / 2);
    end = start;
  }
  return properties;
}

Properties SliderTickLineLook(Axis axis, const TickLineSizes &sizes) {
  Properties properties = FillingLine(axis, sizes.across);
  const bool row = axis == Axis::kRow;
  properties.align_items =
      sizes.centered ? app::Align::kCentre : app::Align::kStart;
  // Half the knob less half a mark at the start, and half of each at the end,
  // in half units.
  (row ? properties.container.padding_left : properties.container.padding_top) =
      Halves(sizes.knob_size - sizes.mark_thickness);
  (row ? properties.container.padding_right
       : properties.container.padding_bottom) =
      Halves(sizes.knob_size + sizes.mark_thickness);
  return properties;
}

Properties SliderTickCellLook(Axis axis, std::int32_t across) {
  Properties properties = SliderSpaceLook(axis);
  (axis == Axis::kRow ? properties.item.height : properties.item.width) =
      across;
  return properties;
}

Properties SliderTickMarkLook(Axis axis, const TickMarkShape &shape) {
  Properties properties = BoxLook(Axis::kNone);
  const bool row = axis == Axis::kRow;
  (row ? properties.item.y : properties.item.x) = shape.from;
  properties.item.width = row ? shape.thickness : shape.length;
  properties.item.height = row ? shape.length : shape.thickness;
  properties.container.fill = std::string(shape.role);
  return properties;
}

Properties SliderBarLook(Axis axis, std::string_view role) {
  Properties properties = SliderSpaceLook(axis);
  (axis == Axis::kRow ? properties.item.height : properties.item.width) =
      kSliderTrackThickness;
  properties.container.fill = std::string(role);
  properties.container.radius = kSliderTrackRadius;
  return properties;
}

Properties SliderSpaceLook(Axis axis) {
  Properties properties = BoxLook(Axis::kNone);
  (axis == Axis::kRow ? properties.item.width : properties.item.height) = 0;
  return properties;
}

Properties SliderKnobLook(std::int32_t size) {
  Properties properties = BoxLook(Axis::kNone);
  properties.item.width = size;
  properties.item.height = size;
  properties.item.shrink = 0;
  properties.container.fill = "slider.knob";
  properties.container.border = "slider.knob.border";
  properties.container.border_width = kSliderKnobBorderWidth;
  properties.container.radius = std::to_string(size / 2);
  properties.takes_ring = true;
  return properties;
}

Properties DividerLook() {
  Properties properties = WithRole("separator");
  properties.item.width = kSeparatorWidth;
  properties.item.shrink = 0;
  properties.item.align_self = app::AlignSelf::kStretch;
  // Not sent, as `set-divider` has no such field: with it a divider that
  // leaves its window ends its press, and is under no button.
  properties.pointer_buttons = kLeftButton;
  return properties;
}

Properties TabViewLook() {
  Properties properties = BoxLook(Axis::kColumn);
  properties.align_items = app::Align::kStretch;
  return properties;
}

Properties ToolbarLook() {
  Properties properties = BoxLook(Axis::kColumn);
  properties.item.role = "toolbar";
  properties.item.height = kToolbarHeight;
  properties.align_items = app::Align::kStretch;
  return properties;
}

Properties ToolbarRowLook() {
  Properties properties = BoxLook(Axis::kRow);
  properties.item.grow = 1;
  PadAll(properties, "0", kBarPadding);
  properties.gap = std::string(kBarPadding);
  properties.align_items = app::Align::kCentre;
  return properties;
}

Properties StatusBarLook(StatusBarSize size) {
  Properties properties = BoxLook(Axis::kColumn);
  properties.item.height = size == StatusBarSize::kLarge
                               ? kLargeStatusBarHeight
                               : kSmallStatusBarHeight;
  properties.align_items = app::Align::kStretch;
  // Spans its parent's width whatever the parent aligns, and clips a taller
  // bar widget to the bar (R29, R30). No fill: the focus ring of the widget
  // above, which reaches into the bar, draws over it (R52).
  properties.item.align_self = app::AlignSelf::kStretch;
  properties.container.clip = true;
  return properties;
}

Properties StatusBarLaneLook() {
  Properties properties = BoxLook(Axis::kRow);
  properties.item.grow = 1;
  properties.align_items = app::Align::kStretch;
  return properties;
}

Properties ShortStatusBarLook() {
  Properties properties = BoxLook(Axis::kRow);
  properties.item.height = kSmallStatusBarHeight;
  properties.item.overlay = app::Overlay::kBottomStart;
  properties.container.fill = "panel";
  properties.container.border = "line";
  properties.container.border_width = 1;
  properties.container.radius = std::to_string(kShortBarRadius);
  // A border on its top and trailing edges, and a curve at the corner they
  // meet, and nowhere else (R53).
  properties.container.border_edges =
      EdgeBits({.top = true, .right = true, .bottom = false, .left = false});
  properties.container.radius_corners = CornerBits({.top_left = false,
                                                    .top_right = true,
                                                    .bottom_right = false,
                                                    .bottom_left = false});
  properties.container.clip = true;
  PadAll(properties, "0", kBarPadding);
  properties.align_items = app::Align::kCentre;
  return properties;
}

Properties StatusTextLook() {
  Properties properties = LabelLook("");
  properties.colour = "text.secondary";
  properties.overflow = app::Overflow::kEllipsis;
  properties.max_lines = 1;
  properties.item.grow = 1;
  return properties;
}

Properties BreadcrumbLook() {
  Properties properties = BoxLook(Axis::kRow);
  properties.gap = std::string(kBreadcrumbGap);
  properties.align_items = app::Align::kCentre;
  return properties;
}

Properties BreadcrumbTextLook(std::string_view text) {
  Properties properties = LabelLook(text);
  properties.colour = "text.secondary";
  return properties;
}

Properties IconTileLook(std::string_view name, int side) {
  Properties properties = WithRole("button");
  properties.item.label = LabelFor(name);
  properties.item.width = side;
  properties.item.height = side;
  properties.container.fill = "dock.tile";
  properties.container.radius = std::string(kTileRadius);
  PadAll(properties, kTilePadding, kTilePadding);
  properties.direction = app::Direction::kRow;
  properties.justify = app::Justify::kCentre;
  properties.align_items = app::Align::kCentre;
  return properties;
}

Properties LinkLook(std::string_view text) {
  Properties properties = WithRole("link");
  properties.item.label = LabelFor(text);
  properties.direction = app::Direction::kColumn;
  properties.align_items = app::Align::kStretch;
  return properties;
}

Properties LinkTextLook(std::string_view text) {
  Properties properties = LabelLook(text);
  properties.colour = "link.text";
  properties.max_lines = 1;
  properties.overflow = app::Overflow::kEllipsis;
  return properties;
}

Properties LinkLineLook() {
  Properties properties = BoxLook(Axis::kRow);
  properties.item.height = kLinkLineHeight;
  properties.container.fill = "link.text";
  return properties;
}

Properties SearchFieldLook() {
  Properties properties = BoxLook(Axis::kRow);
  properties.item.width = kSearchFieldWidth;
  properties.gap = std::string(kBreadcrumbGap);
  properties.align_items = app::Align::kCentre;
  return properties;
}

Properties ClearBoxLook() {
  Properties properties = BoxLook(Axis::kNone);
  properties.item.width = kClearSize;
  properties.item.height = kClearSize;
  return properties;
}

Properties ClearTextLook() {
  Properties properties = LabelLook("\xC3\x97");
  properties.colour = "text.secondary";
  properties.align = app::TextAlign::kCentre;
  properties.item.width = kClearSize;
  properties.item.height = kClearSize;
  return properties;
}

Properties ClearRegionLook() {
  Properties properties = WithRole("button");
  properties.item.label = "Clear";
  properties.item.width = kClearSize;
  properties.item.height = kClearSize;
  return properties;
}

}  // namespace solibre::toolkit::detail
