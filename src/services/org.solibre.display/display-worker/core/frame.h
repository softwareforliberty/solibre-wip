// A window as it is shown: every node's final box in device pixels, clip,
// colours and text, worked out from the tree, its layout and the theme
// (R11, R14, R15, opacity). The damage of a frame is the difference between
// the resolved frame and the one last drawn, so every source of change
// damages exactly the nodes it changed. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FRAME_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FRAME_H_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "drawing/colour.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "grid_view.h"
#include "layout.h"
#include "motion.h"
#include "protocol/app.h"
#include "scene/area_layout.h"
#include "scene/area_lines.h"
#include "scene/grid_keys.h"
#include "scene/text_layout.h"
#include "scene_tree.h"
#include "tokens.h"

namespace solibre::display {

// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the drawing and the hit tests read.
/// One visual line of a text area as it is shown: its layout and which line of
/// it, and the device pixels of its top-left, from which its runs are placed.
struct AreaLineShown {
  std::shared_ptr<const TextLayout> layout;
  std::size_t index = 0;
  PointF origin;

  friend bool operator==(const AreaLineShown &,
                         const AreaLineShown &) = default;
};

/// One part of a grid as it is drawn: a filled rectangle, or a text laid out
/// from `origin` in `colour`, each cut to `clip` (R14).
struct GridPart {
  PixelRect rect;
  Colour fill;
  std::shared_ptr<const TextLayout> text;
  PointF origin;
  Colour colour;
  PixelRect clip;

  friend bool operator==(const GridPart &, const GridPart &) = default;
};

/// Which way a scroll place goes: `kX` across, `kY` down.
enum class ScrollAxis : std::uint8_t { kX, kY };

/// What a node's scroll in one axis shows: the indicator's thumb (R40), and
/// the scroll bar's band and thumb (R72).
struct ScrollParts {
  /// The device pixels of the indicator's thumb, cut to the node's box, and
  /// its colour with the fade applied; empty for a node that shows none.
  PixelRect indicator{};
  Colour indicator_colour{.red = 0, .green = 0, .blue = 0, .alpha = 0};
  /// The bar's band, which takes the pointer whether the bar shows or not, and
  /// its thumb, in device pixels, cut to the node's box; empty for content
  /// that fits. While the bar shows (or fades) it has the colours of its track
  /// and its thumb, and the radius of the thumb's ends, and there is no
  /// indicator.
  PixelRect band{};
  PixelRect thumb{};
  Colour track_colour{.red = 0, .green = 0, .blue = 0, .alpha = 0};
  Colour thumb_colour{.red = 0, .green = 0, .blue = 0, .alpha = 0};
  double thumb_radius = 0;

  friend bool operator==(const ScrollParts &, const ScrollParts &) = default;
};

/// One node as it is shown. Every length is a plain value, and the text is a
/// shared layout, so resolving a frame copies no string.
struct ResolvedNode {
  /// What a choice's mark box shows in it.
  enum class ChoiceMark : std::uint8_t { kNone, kCheck, kDash, kDot };
  NodeId id = 0;
  protocol::app::NodeKind kind = protocol::app::NodeKind::kBox;
  /// A choice's shape, state and mark (toolkit-showcase R22, R23), kept
  /// beside the kind so they fill its padding.
  protocol::app::ChoiceShape choice_shape = protocol::app::ChoiceShape::kBox;
  protocol::app::ChoiceState choice_state = protocol::app::ChoiceState::kOff;
  ChoiceMark choice_mark = ChoiceMark::kNone;
  /// Where the parent is among the nodes, which are in tree order.
  std::size_t parent = 0;
  /// The box in units from the content box's top-left, its offsets applied.
  RectF box;
  /// The box in device pixels, each edge rounded to the nearest pixel, halves
  /// up.
  PixelRect device;
  /// What the ancestors' clips and the content box leave to draw in.
  PixelRect clip;
  /// The part of the box that is shown: the box cut to the clip. Empty for a
  /// node that is not drawn, which is one wholly outside its clip.
  PixelRect visible;
  /// Opacity from 0 to 255 multiplied down from the ancestors.
  std::uint8_t opacity = kFullOpacity;
  /// A container's fill and border (its text's colour for a text), each with
  /// the opacity applied; the radius and border width in device pixels.
  Colour fill;
  Colour border;
  Colour colour;
  double radius = 0;
  double border_width = 0;
  /// The corners that take the radius and the edges that carry the border,
  /// all on until a container sets them (toolkit-polish R53).
  BoxCorners corners;
  BoxEdges edges;
  /// Where a child's boxes are from: this node's top-left, or the base it has
  /// when it is no frame, and what the children are clipped to and drawn
  /// under.
  PointF child_base;
  PixelRect child_clip;
  std::uint8_t child_opacity = kFullOpacity;
  /// Whether a box is a control, which takes the focus, and the buttons whose
  /// presses it reports (left 1, right 2, middle 4).
  bool focusable = false;
  std::uint8_t pointer_buttons = 0;
  /// A text, or a field's text or placeholder, laid out, and where its top-left
  /// is in device pixels (fractional, as the layout gives it).
  std::shared_ptr<const TextLayout> text;
  PointF text_origin;
  /// Where the text, and a field's selection, show: the node's `visible`,
  /// narrowed for a cell editor to its box less its side paddings (R5).
  PixelRect text_clip;
  /// A text area's shown visual lines, in order (R2).
  std::vector<AreaLineShown> area_lines;
  /// A list's rows that its app has not built, among the ones it shows: each
  /// one's box in device pixels, and the colour they are drawn in (R42).
  std::vector<PixelRect> placeholders;
  Colour placeholder;
  /// A field's caret (R28), 1 unit wide and a line high, and the boxes of its
  /// selection (R29), each cut to the field's box; their colours. Empty when
  /// the field shows none.
  PixelRect caret;
  Colour caret_colour;
  std::vector<PixelRect> selection;
  Colour selection_colour;
  /// What a scroll, list or grid shows of its scroll across and down. A
  /// grid's two bars have the same colours.
  ScrollParts scroll_x;
  ScrollParts scroll_y;
  /// A grid's drawn parts, back to front.
  std::vector<GridPart> grid_parts;
  /// The four strips of the outline of a grid's selected cell, drawn after
  /// the nodes, over a cell editor that lies on the cell (R7).
  std::vector<GridPart> grid_outline;
  /// The field that holds an open grid edit, whose keys are the grid's (R20),
  /// the grid's linked field, and the cell editor of a grid while no edit is
  /// open in it, which takes no press and no traversal focus (R21).
  bool grid_edit = false;
  bool grid_linked = false;
  bool hidden = false;
  /// The control that is the one Tab stop of the nearest box above that names
  /// one, or -1 (toolkit-showcase R4).
  std::int64_t tab_stop = -1;
  /// A choice's mark box in device pixels cut to the clip (empty when none
  /// shows), the radius of its corners, a unit in device pixels, its fill,
  /// border and mark colors, and the mark (toolkit-showcase R22, R23). The
  /// choice's own box has no fill: only this box does.
  PixelRect choice_box;
  double choice_radius = 0;
  double choice_unit = 1;
  Colour choice_fill;
  Colour choice_border;
  Colour choice_mark_colour;
  /// The box a focus ring goes round: a choice's mark box, not its text as
  /// well, and any other node's box.
  [[nodiscard]] const PixelRect &RingBox() const {
    return kind == protocol::app::NodeKind::kChoice && !choice_box.Empty()
               ? choice_box
               : device;
  }
  /// The corner radius of that box.
  [[nodiscard]] double RingBoxRadius() const {
    return &RingBox() == &choice_box ? choice_radius : radius;
  }
  /// A divider's grab zone, its box 3 units wider each side in device pixels
  /// cut to the clip, which takes the pointer; and its pane's width and the
  /// range of it, in units (toolkit-showcase R9).
  PixelRect grab;
  int divider_width = 0;
  int divider_min = 0;
  int divider_max = 0;
  /// Whether the node has a tooltip (toolkit-showcase R47).
  bool has_tooltip = false;
  /// A switch's knob in device pixels cut to the clip, its colour, and its
  /// radius (system-settings R11); the track is the node's fill and radius.
  PixelRect knob;
  Colour knob_colour;
  double knob_radius = 0;
  /// The control a linked text names while both are enabled in the window, or
  /// -1 (toolkit-polish R16, R17).
  std::int64_t label_for = -1;
  /// The overlaid node (toolkit-polish R27) the node is or lies in, the
  /// nearest, or -1.
  std::int64_t overlay_root = -1;
  /// Whether a button, field or switch is enabled (any other node is).
  bool enabled = true;
  /// Whether a field may take its window's first focus (files-app R42).
  bool first_focus = true;
  /// Whether the node has the accessibility role `link` (R72, R74).
  bool link = false;
  /// The focus ring of the focused control (R24): the device pixels it
  /// covers, 2 units outside the box and cut to the clip; empty for a node
  /// with none. Its colour, and the radius of its outer edge.
  PixelRect ring;
  Colour ring_colour;
  double ring_radius = 0;
  /// A surface's pixels, and its size.
  SurfacePixels pixels;
  int pixel_width = 0;
  int pixel_height = 0;
  /// The pixels are premultiplied ARGB8888, not XRGB8888 (desktop R41).
  bool pixels_alpha = false;

  friend bool operator==(const ResolvedNode &, const ResolvedNode &) = default;
};

/// Whether the point, in device pixels, is in the rectangle's half-open box.
[[nodiscard]] inline bool Holds(const PixelRect &rect, double x, double y) {
  return x >= rect.x && x < rect.Right() && y >= rect.y && y < rect.Bottom();
}

/// The tooltip that shows (toolkit-showcase R47), a draw item of the frame
/// and no node: its box in device pixels, the radius of its corners and its
/// border's width, its colours, and its text laid out from `text_origin`.
struct ResolvedTooltip {
  PixelRect box;
  double radius = 0;
  double border_width = 0;
  Colour fill;
  Colour border;
  Colour colour;
  std::shared_ptr<const TextLayout> text;
  PointF text_origin;

  friend bool operator==(const ResolvedTooltip &,
                         const ResolvedTooltip &) = default;
};

/// A window's nodes as they are shown, in tree order, and its background.
struct ResolvedFrame {
  /// The window's buffer, and the device pixels in a logical unit.
  PixelRect content;
  double scale = 1;
  Colour background;
  std::vector<ResolvedNode> nodes;
  /// Whether any node is a divider, or has a tooltip, so the pointer scans
  /// for none when none is (toolkit-showcase R9, R47).
  bool has_dividers = false;
  bool has_tooltips = false;
  /// The tooltip that shows over the nodes, if one does.
  std::optional<ResolvedTooltip> tooltip;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A control's pressed, hover and focus states, by its node.
using StatesOf = std::function<ControlStates(NodeId)>;

/// What a field's editor shows of the field (R28, R29, R33): the device
/// pixels its text is scrolled sideways by, where its caret is, and what is
/// selected, as bytes.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that one resolve reads.
struct FieldShown {
  double scroll = 0;
  std::size_t caret = 0;
  std::optional<std::pair<std::size_t, std::size_t>> selection;
  /// Whether the caret is in its shown half (R28).
  bool caret_shown = true;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What a field shows, given its node, the layout of its text and the device
/// pixels its text has between its paddings; nothing for a field with no
/// editor.
using FieldsOf = std::function<std::optional<FieldShown>(
    NodeId, const TextLayout &, double)>;

/// What a node shows of its scroller in one axis (R38, R40): how far its
/// content is moved toward the start, in units, and how much of its indicator
/// shows, from 0 to 1.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that one resolve reads.
struct ScrollAxisShown {
  double offset = 0;
  double indicator = 0;
  /// How much of the scroll bar shows, from 0 to 1 (R72).
  double bar = 0;
  /// Whether the pointer is over the thumb with no press holding, and whether
  /// a drag holds it (R72).
  bool thumb_hover = false;
  bool thumb_pressed = false;
};

/// What a scroll or list node shows of its scroll across and down.
struct ScrollShown {
  ScrollAxisShown x{};
  ScrollAxisShown y{};
  /// The content's height in units when the layout can't say, as for a text
  /// area, whose text is laid out as it is shown.
  std::optional<double> content = std::nullopt;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What a scroll or list node shows, given its node; nothing for a node with
/// no scroller.
using ScrollsOf = std::function<std::optional<ScrollShown>(NodeId)>;

/// What a text area shows (R2, R7, R28, R29), all in device pixels of the
/// content: the visual lines the shown part has, the offset it is scrolled
/// by, where the caret is, what is selected as bytes, and whether the caret
/// is in its shown half.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that one resolve reads.
struct AreaView {
  std::vector<AreaLine> lines;
  double offset = 0;
  std::optional<LinePlace> caret;
  std::optional<std::pair<std::size_t, std::size_t>> selection;
  bool caret_shown = true;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What a text area shows, given its node and the device pixels its text has
/// between its paddings, across and down; nothing for an area that shows no
/// text.
using AreasOf = std::function<std::optional<AreaView>(NodeId, double, double)>;

/// What a grid shows, for the frame: the parts in the grid's units from its
/// top left, as scrolled, the nodes of its fields (its own cell editor, the
/// linked field), which of them holds an open edit, and where the open edit
/// field is (R21).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that one resolve reads.
struct GridPlace {
  GridShown shown;
  std::optional<NodeId> cell_editor;
  std::optional<NodeId> linked_field;
  std::optional<GridField> open;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What a grid node shows; nothing for a node that is no grid.
using GridsOf = std::function<std::optional<GridPlace>(NodeId)>;

/// What a frame is resolved from.
struct FrameInputs {
  const Tree *tree = nullptr;
  const Layout *layout = nullptr;
  const Theme *theme = nullptr;
  Variant variant = Variant::kLight;
  /// Lays the text out, at the scale the layout was made for.
  TextLayouter *text = nullptr;
  /// What moves, at `now` (microseconds); none when nothing is told of. It
  /// also keeps the colours of the controls' states, so that they move.
  Animator *motion = nullptr;
  std::int64_t now = 0;
  /// A control's pressed, hover and focus states (R20); every control is in
  /// none when this is not given. `disabled` is the tree's.
  const StatesOf *states = nullptr;
  /// What each field's editor shows; every field shows its text from its
  /// start, with no caret and no selection, when this is not given.
  const FieldsOf *fields = nullptr;
  /// Where each scroll or list's content is and its indicator; every one
  /// shows its content from the top, with no indicator, when this is not
  /// given.
  const ScrollsOf *scrolls = nullptr;
  /// What each text area shows; none shows any text when this is not given.
  const AreasOf *areas = nullptr;
  /// What each grid shows; none shows anything when this is not given.
  const GridsOf *grids = nullptr;
};

/// Resolves the frame into `frame`, which keeps its storage from the frame
/// before. Each box is turned from units into device pixels by one saturating
/// conversion, clamped to ±2^24. A node wholly outside its clip is marked not
/// drawn, and its text is not laid out.
void ResolveFrame(const FrameInputs &inputs, ResolvedFrame &frame);

/// The device pixels in which `next` differs from `previous`, walking both in
/// step: a node that differs is damaged where it was and where it is. A
/// different background damages the whole buffer.
[[nodiscard]] Region Diff(const ResolvedFrame &previous,
                          const ResolvedFrame &next);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FRAME_H_
