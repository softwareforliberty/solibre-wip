#include "frame.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "drawing/colour.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "focus.h"
#include "grid_picture.h"
#include "grid_view.h"
#include "layout.h"
#include "protocol/app.h"
#include "rows.h"
#include "scene/area_layout.h"
#include "scene/grid_geometry.h"
#include "scene/grid_keys.h"
#include "scene/text_layout.h"
#include "scene/theme_fonts.h"
#include "scene/values.h"
#include "scene_tree.h"
#include "scroller.h"
#include "tokens.h"

namespace solibre::display {
namespace {

using protocol::app::NodeKind;
using protocol::app::Property;

/// Device pixels never leave this range, so no sum or difference of two of
/// them can overflow an `int`.
constexpr double kLimit = 16777216.0;  // 2^24
constexpr double kHalf = 0.5;
constexpr unsigned kOpaqueScale = 255;

// A length in device pixels held in the range, whatever it was.
double Clamped(double value) {
  return std::isnan(value) ? 0.0 : std::clamp(value, -kLimit, kLimit);
}

// The one conversion from a length to whole pixels: saturating, and rounding
// to the nearest, halves up.
int Saturate(double value) {
  return static_cast<int>(std::floor(Clamped(value) + kHalf));
}

// The width in device pixels that a field's text is laid out in: its box
// less its side paddings.
double FieldInnerWidth(const Theme &theme, const FieldProps &props,
                       double box_width, double scale) {
  const ResolvedPadding padding =
      ResolvePadding(theme, props.container.padding);
  return std::max(0.0, box_width - padding.left - padding.right) * scale;
}

PixelRect DeviceOf(const RectF &box, double scale) {
  const int left = Saturate(box.x * scale);
  const int top = Saturate(box.y * scale);
  const int right = Saturate((box.x + box.width) * scale);
  const int bottom = Saturate((box.y + box.height) * scale);
  return FromEdges(left, top, right, bottom);
}

std::uint8_t Scaled(unsigned value, unsigned by) {
  return static_cast<std::uint8_t>((value * by + kOpaqueScale / 2) /
                                   kOpaqueScale);
}

Colour WithOpacity(Colour colour, std::uint8_t opacity) {
  colour.alpha = Scaled(colour.alpha, opacity);
  return colour;
}

// Whether a node's children are always clipped to its box.
bool AlwaysClips(const Node &node) {
  return node.kind == NodeKind::kScroll || node.kind == NodeKind::kList ||
         node.kind == NodeKind::kField || node.kind == NodeKind::kTextArea ||
         node.kind == NodeKind::kGrid;
}

// Whether the node is a control, whose states its colours and its contents'
// follow (R20): one of a control's kind, or a focusable box.
bool IsControl(const Node &node) {
  const auto *box = std::get_if<BoxProps>(&node.props);
  return (box != nullptr && box->focusable) || node.kind == NodeKind::kButton ||
         node.kind == NodeKind::kField || node.kind == NodeKind::kTextArea ||
         node.kind == NodeKind::kList || node.kind == NodeKind::kSwitch ||
         node.kind == NodeKind::kChoice || node.kind == NodeKind::kGrid;
}

// How a node's colours follow the innermost control it is or lies inside:
// that control's states, and whether they move over `motion.state` (a list's
// rows are too many to keep a track for each).
struct Look {
  ControlStates states;
  bool moves = false;
};

// Where a grid's open cell editor is resolved in place of its own box, while
// it is: the grown box the grid draws the cell in, and the cell area in device
// pixels, which clips it. The `end_box`, in device pixels, is the box its text
// ends in, at the end text place, when the cell is right-aligned and the text
// fits it (grid-editor-follow-ups R19).
struct CellEditorOverride {
  RectF box;
  PixelRect clip;
  std::optional<PixelRect> end_box;
};

// The slots of a node's colours that follow its control's states.
constexpr int kFillSlot = 0;
constexpr int kBorderSlot = 1;
constexpr int kColourSlot = 2;

// The ring is 2 units outside the box and 2 units wide (R24).
constexpr double kRingUnits = 2.0;

// The indicator's thumb is 4 units wide and 2 units in from the right edge
// (R40).
constexpr double kIndicatorWidth = 4.0;
constexpr double kIndicatorInset = 2.0;

// The bar's thumb is the bar's width less 4 units wide and 2 units in from the
// node's right edge (R72), and its colour is the fourth of a node's slots.
constexpr double kBarThumbLess = 4.0;
constexpr double kBarThumbInset = 2.0;
constexpr int kThumbSlot = 3;

// A switch's knob is 4 units less than its track's height and 2 units in from
// its ends (system-settings R11); its colour is the fifth of a node's slots.
constexpr double kKnobLess = 4.0;
constexpr double kKnobInset = 2.0;
constexpr int kKnobSlot = 4;

// A choice's mark box colors are the sixth to eighth of a node's slots, apart
// from the fill of the choice's own box (slot 0).
constexpr int kChoiceFillSlot = 5;
constexpr int kChoiceBorderSlot = 6;
constexpr int kChoiceMarkSlot = 7;

// The thumb of a two-way view's bar across moves to its own color, the ninth
// of a node's slots.
constexpr int kThumbAcrossSlot = 8;

bool Scrolls(const Node &node) {
  return node.kind == NodeKind::kScroll || node.kind == NodeKind::kList ||
         node.kind == NodeKind::kTextArea;
}

// The boxes of one line's selected graphemes, joined where they touch and cut
// to the node's box, in a node's `selection`.
class SelectionRuns {
 public:
  SelectionRuns(ResolvedNode &out, int top, int height)
      : out_(&out), top_(top), height_(height) {}

  /// Adds the span from `begin` to `end`, in device pixels across.
  void Add(int begin, int end) {
    if (run_ && begin <= run_->Right()) {
      run_->width = std::max(run_->width, end - run_->x);
    } else {
      Flush();
      run_ = PixelRect{.x = begin,
                       .y = top_,
                       .width = std::max(0, end - begin),
                       .height = height_};
    }
  }

  /// Puts the run in progress into the node's selection, if it shows.
  void Flush() {
    if (!run_) {
      return;
    }
    const PixelRect cut = Intersect(*run_, out_->child_clip);
    if (!cut.Empty()) {
      out_->selection.push_back(cut);
    }
    run_.reset();
  }

 private:
  ResolvedNode *out_;
  int top_;
  int height_;
  std::optional<PixelRect> run_;
};

// Resolves the nodes of one frame, in tree order, so that a node's parent is
// resolved before it.
class Resolver {
 public:
  explicit Resolver(const FrameInputs &inputs)
      : inputs_(&inputs),
        scale_(inputs.text->Scale()),
        state_ms_(ResolveDuration(
            *inputs.theme,
            scene::Quantity{.name = "motion.state", .number = 0})) {}

  void Run(ResolvedFrame &frame) {
    const std::vector<Placement> &entries = inputs_->layout->Entries();
    frame.content = DeviceOf(entries.front().box, scale_);
    frame.scale = scale_;
    Colour background =
        ResolveColour(*inputs_->theme, inputs_->variant, "window.background");
    background.alpha = kOpaque;
    frame.background = background;
    frame.nodes.resize(entries.size());
    looks_.assign(entries.size(), Look{});
    stops_.assign(entries.size(), -1);
    for (std::size_t i = 0; i < entries.size(); ++i) {
      frame.nodes.at(i) = ResolvedNode{};
      ResolveOne(entries.at(i), i, frame, frame.nodes.at(i));
    }
    if (!places_.empty()) {
      PlaceGridFields(entries, frame);
    }
    HideUnplacedCellEditors(entries, frame);
    frame.has_dividers =
        std::ranges::any_of(frame.nodes, [](const ResolvedNode &node) {
          return node.kind == NodeKind::kDivider;
        });
    frame.has_tooltips = std::ranges::any_of(
        frame.nodes, [](const ResolvedNode &node) { return node.has_tooltip; });
    frame.tooltip.reset();
  }

 private:
  // Whether the control at `index` shows a focus ring: it is focused, and
  // the ring setting (R55), its own, is on, and it doesn't show its inner
  // selection as its focus indicator (R21, R24). The setting changes only the
  // ring.
  [[nodiscard]] bool HasRing(std::size_t index, const Node &node,
                             const ResolvedNode &out) const {
    return looks_.at(index).states.focus && Focusable(out) &&
           node.item.focus_ring && !InnerSelectionFocus(node);
  }

  // Where the focusable box is whose ring the node draws round itself: the
  // nearest above a box that takes its ring.
  [[nodiscard]] static std::optional<std::size_t> RingGiver(
      const Node &node, std::size_t parent, const ResolvedFrame &frame) {
    const auto *box = std::get_if<BoxProps>(&node.props);
    if (box == nullptr || !box->takes_ring || box->focusable) {
      return std::nullopt;
    }
    for (std::size_t above = parent; above != 0;
         above = frame.nodes.at(above).parent) {
      if (frame.nodes.at(above).focusable) {
        return above;
      }
    }
    return std::nullopt;
  }

  // Draws the node's focus ring, its own or the one of the box above that
  // gives it, which then draws none.
  void ResolveFocusRing(std::size_t index, const Node &node,
                        ResolvedFrame &frame, ResolvedNode &out) const {
    const std::optional<std::size_t> giver = RingGiver(node, out.parent, frame);
    if (!giver) {
      if (HasRing(index, node, out)) {
        ResolveRing(out);
      }
      return;
    }
    ResolvedNode &box = frame.nodes.at(*giver);
    box.ring = {};
    if (HasRing(*giver, *inputs_->tree->Find(box.id), box)) {
      ResolveRing(out);
    }
  }

  // Whether the node shows its inner selection as its focus indicator, so it
  // has no ring (toolkit-polish R21, R23, R24): the node asks for it, and has
  // a selection to show, which a grid does when it has a cell.
  [[nodiscard]] static bool InnerSelectionFocus(const Node &node) {
    if (!node.item.selection_focus) {
      return false;
    }
    const auto *grid = std::get_if<GridProps>(&node.props);
    return grid == nullptr || (grid->rows > 0 && grid->columns > 0);
  }

  // The look of a node: a control's own; a text disabled through its
  // ancestors takes the disabled look (R6); any other the parent's.
  [[nodiscard]] Look LookInTree(const Placement &entry, const Node &node,
                                bool enabled) const {
    Look look = entry.id == 0 ? Look{} : looks_.at(entry.parent);
    if (IsControl(node)) {
      return LookOf(entry.id, node, enabled);
    }
    if (node.kind == NodeKind::kText && !enabled) {
      look.states.disabled = true;
    }
    return look;
  }

  // The control a text is linked to, if it is a text with one (R16).
  [[nodiscard]] std::optional<NodeId> ControlOf(NodeId id,
                                                const Node &node) const {
    if (node.kind != NodeKind::kText) {
      return std::nullopt;
    }
    return LinkedControl(*inputs_->tree, id);
  }

  // Whether a text's control, if it has one, is enabled in the window.
  [[nodiscard]] bool ControlLeavesEnabled(
      const std::optional<NodeId> &control) const {
    return !control || IsEnabledIn(*inputs_->tree, *control);
  }

  // Sets the text's `label_for` to its control when the link acts (R17).
  static void LinkLabel(const std::optional<NodeId> &control, bool acts,
                        ResolvedNode &out) {
    if (control && acts) {
      out.label_for = static_cast<std::int64_t>(*control);
    }
  }

  void ResolveOne(const Placement &entry, std::size_t index,
                  ResolvedFrame &frame, ResolvedNode &out) {
    const Node &node = *inputs_->tree->Find(entry.id);
    // Enabled in the window: the node's own setting and its parent's resolved
    // value, so each node reads the tree's rule once (ADR 0037).
    const bool parent_enabled =
        entry.id == 0 || frame.nodes.at(entry.parent).enabled;
    const bool enabled = parent_enabled && OwnEnabled(node);
    // A linked text is disabled with its control and acts on it only while
    // both are enabled in the window (R16, R17).
    const std::optional<NodeId> control = ControlOf(entry.id, node);
    const bool control_enabled = ControlLeavesEnabled(control);
    LinkLabel(control, enabled && control_enabled, out);
    look_ = LookInTree(entry, node, enabled && control_enabled);
    looks_.at(index) = look_;
    SetTabStop(entry, index, node, parent_enabled, out);
    out.id = entry.id;
    out.kind = node.kind;
    out.parent = entry.parent;
    out.overlay_root = OverlayRootOf(entry, node, frame);
    const ScrollShown scroll =
        Scrolls(node) ? ScrollOf(entry.id) : ScrollShown{};
    Place(entry, node, scroll, frame, out);
    if (const Container *container = ContainerOf(node)) {
      ResolveContainer(*container, node, out);
    }
    ResolveMarks(node, out);
    SetEnabled(node, enabled, out);
    if (out.visible.Empty()) {
      KeepClippedGrid(node, entry.id);
      // A box whose ring goes to a part that shows nowhere has none.
      if (const auto giver = RingGiver(node, out.parent, frame)) {
        frame.nodes.at(*giver).ring = {};
      }
      return;
    }
    ResolveFocusRing(index, node, frame, out);
    if (Scrolls(node)) {
      ResolveScrollParts(entry.id, scroll, out);
    }
    ResolveContent(node, entry.id, scroll, out);
  }

  // The overlaid node the node is or lies in, the nearest (R27).
  [[nodiscard]] static std::int64_t OverlayRootOf(const Placement &entry,
                                                  const Node &node,
                                                  const ResolvedFrame &frame) {
    if (node.item.overlay != protocol::app::Overlay::kNone) {
      return static_cast<std::int64_t>(entry.id);
    }
    return entry.id == 0 ? -1 : frame.nodes.at(entry.parent).overlay_root;
  }

  // The nearest box above that names a Tab stop is the node's, and a box that
  // names one is the stop of what lies under it.
  void SetTabStop(const Placement &entry, std::size_t index, const Node &node,
                  bool parent_enabled, ResolvedNode &out) {
    std::int64_t stop = entry.id == 0 ? -1 : stops_.at(entry.parent);
    if (const auto *box = std::get_if<BoxProps>(&node.props);
        box != nullptr && box->focus_stop >= 0) {
      stop = box->focus_stop;
    }
    stops_.at(index) = stop;
    out.tab_stop = stop;
    if (const auto *choice = std::get_if<ChoiceProps>(&node.props);
        choice != nullptr &&
        choice->shape == protocol::app::ChoiceShape::kRadio) {
      out.tab_stop = RadioStop(entry.id, parent_enabled).value_or(stop);
    }
  }

  // A radio group is one Tab stop: its option that is on, or when none is
  // (or it is disabled), its first enabled option (toolkit-showcase R23). The
  // options are siblings, so each is enabled in the window when it and their
  // parent, which `parent_enabled` says, are.
  [[nodiscard]] std::optional<std::int64_t> RadioStop(
      NodeId id, bool parent_enabled) const {
    std::optional<NodeId> first;
    for (const NodeId member : RadioGroupOf(*inputs_->tree, id)) {
      const Node &option = *inputs_->tree->Find(member);
      const auto &props = std::get<ChoiceProps>(option.props);
      if (!parent_enabled || !OwnEnabled(option)) {
        continue;
      }
      if (props.state == protocol::app::ChoiceState::kOn) {
        return member;
      }
      first = first.value_or(member);
    }
    return first;
  }

  static void SetEnabled(const Node &node, bool enabled, ResolvedNode &out) {
    out.enabled = enabled;
    if (const auto *box = std::get_if<BoxProps>(&node.props)) {
      out.focusable = box->focusable;
      out.pointer_buttons = box->pointer_buttons;
    }
    if (const auto *field = std::get_if<FieldProps>(&node.props)) {
      out.first_focus = field->first_focus;
    }
    if (const auto *choice = std::get_if<ChoiceProps>(&node.props)) {
      out.choice_shape = choice->shape;
      out.choice_state = choice->state;
    }
    out.link = node.item.role == "link";
  }

  // A node's box, clip, opacity and the base its children are placed from,
  // inherited from its parent's.
  void Place(const Placement &entry, const Node &node,
             const ScrollShown &scroll, const ResolvedFrame &frame,
             ResolvedNode &out) const {
    PointF base;
    PixelRect clip = frame.content;
    unsigned opacity = kOpaqueScale;
    PointF shift;
    if (entry.id != 0) {
      const ResolvedNode &parent = frame.nodes.at(entry.parent);
      base = parent.child_base;
      clip = parent.child_clip;
      opacity = Scaled(parent.child_opacity, OpacityOf(entry.id, node));
      shift = OffsetOf(entry, node);
    }
    out.opacity = static_cast<std::uint8_t>(opacity);
    out.box = {.x = base.x + entry.box.x + shift.x,
               .y = base.y + entry.box.y + shift.y,
               .width = entry.box.width,
               .height = entry.box.height};
    if (override_) {
      out.box = override_->box;
      clip = Intersect(clip, override_->clip);
    }
    out.device = DeviceOf(out.box, scale_);
    out.clip = clip;
    out.visible = Intersect(out.device, clip);
    out.text_clip = out.visible;
    out.child_opacity = out.opacity;
    // A scroll's content is moved up and left by its offsets, from the
    // scroll's own top-left, which stays where it is.
    out.child_base = IsFrame(entry.id, node)
                         ? PointF{.x = out.box.x - scroll.x.offset,
                                  .y = out.box.y - scroll.y.offset}
                         : PointF{.x = base.x + shift.x, .y = base.y + shift.y};
    out.child_clip = clip;
  }

  // What a node of each kind shows of its own.
  void ResolveContent(const Node &node, NodeId id, const ScrollShown &scroll,
                      ResolvedNode &out) {
    if (const auto *list = std::get_if<ListProps>(&node.props)) {
      ResolvePlaceholders(*list, id, scroll.y.offset, out);
    } else if (const auto *text = std::get_if<TextProps>(&node.props)) {
      ResolveText(*text, out);
    } else if (const auto *field = std::get_if<FieldProps>(&node.props)) {
      ResolveField(*field, out);
    } else if (const auto *area = std::get_if<AreaProps>(&node.props)) {
      ResolveArea(*area, out);
    } else if (std::holds_alternative<GridProps>(node.props)) {
      ResolveGrid(id, out);
    } else if (const auto *surface = std::get_if<SurfaceProps>(&node.props)) {
      out.pixels = surface->pixels;
      out.pixel_width = surface->pixel_width;
      out.pixel_height = surface->pixel_height;
      out.pixels_alpha = surface->alpha;
    }
  }

  // What a scroll or list shows of its scroller: nothing moved, no indicator,
  // when none is given.
  [[nodiscard]] ScrollShown ScrollOf(NodeId id) const {
    if (inputs_->scrolls != nullptr && *inputs_->scrolls) {
      if (const auto shown = (*inputs_->scrolls)(id)) {
        return *shown;
      }
    }
    return {};
  }

  // The fade of what a scroll shows, from 0 to 1, as an opacity.
  [[nodiscard]] static std::uint8_t FadeOf(double shown) {
    return static_cast<std::uint8_t>(
        std::lround(std::clamp(shown, 0.0, 1.0) * kOpaqueScale));
  }

  // The scroll bar's thumb colour: the role of its state, moving over
  // `motion.state` when it changes (R72, R43).
  [[nodiscard]] Colour ThumbColour(NodeId id, ScrollAxis axis,
                                   const ScrollAxisShown &scroll) const {
    std::string_view role = "scroll.bar.thumb";
    if (scroll.thumb_pressed) {
      role = "scroll.bar.thumb.pressed";
    } else if (scroll.thumb_hover) {
      role = "scroll.bar.thumb.hover";
    }
    const Colour target =
        ResolveColour(*inputs_->theme, inputs_->variant, role);
    if (inputs_->motion == nullptr) {
      return target;
    }
    return inputs_->motion->ShownColour(
        id, axis == ScrollAxis::kY ? kThumbSlot : kThumbAcrossSlot, target,
        inputs_->now, state_ms_);
  }

  // One axis of a node whose content doesn't fit: the node's length and the
  // content's that way, and the bar's track, which stops short of the other
  // bar (R21).
  struct ScrollRun {
    ScrollAxis axis;
    double length;
    double content;
    double track;
  };

  // The parts of a scroll or list whose content is larger than it, on each
  // axis it is: the band that takes the pointer and its thumb, and either the
  // scroll bar while it shows (R72), or the indicator while that shows (R40).
  void ResolveScrollParts(NodeId id, const ScrollShown &scroll,
                          ResolvedNode &out) const {
    const std::optional<double> height =
        scroll.content ? scroll.content : inputs_->layout->ContentHeight(id);
    const std::optional<double> width = inputs_->layout->ContentWidth(id);
    const bool down = height && *height > out.box.height;
    const bool across = width && *width > out.box.width;
    const double bar = ResolveSpacing(
        *inputs_->theme,
        scene::Quantity{.name = "scroll.bar.width", .number = 0});
    if (down) {
      ResolveRun(id,
                 {.axis = ScrollAxis::kY,
                  .length = out.box.height,
                  .content = *height,
                  .track = out.box.height - (across ? bar : 0)},
                 bar, scroll.y, out);
    }
    if (across) {
      ResolveRun(id,
                 {.axis = ScrollAxis::kX,
                  .length = out.box.width,
                  .content = *width,
                  .track = out.box.width - (down ? bar : 0)},
                 bar, scroll.x, out);
    }
  }

  void ResolveRun(NodeId id, const ScrollRun &run, double bar,
                  const ScrollAxisShown &shown, ResolvedNode &out) const {
    const bool down = run.axis == ScrollAxis::kY;
    const double thumb_width = std::max(0.0, bar - kBarThumbLess);
    const ThumbBox thumb =
        ThumbIn(run.track, run.length, run.content, shown.offset);
    // The device pixels of a rectangle along the axis, `start` from the
    // node's start and `length` long, and `thick` wide, `in` from the edge
    // the bar is on.
    const auto strip = [&](double start, double length, double in,
                           double thick) {
      const RectF box =
          down ? RectF{.x = out.box.x + out.box.width - in - thick,
                       .y = out.box.y + start,
                       .width = thick,
                       .height = length}
               : RectF{.x = out.box.x + start,
                       .y = out.box.y + out.box.height - in - thick,
                       .width = length,
                       .height = thick};
      return Intersect(DeviceOf(box, scale_), out.child_clip);
    };
    ScrollParts &parts = down ? out.scroll_y : out.scroll_x;
    parts.band = strip(0, run.track, 0, bar);
    parts.thumb = strip(thumb.top, thumb.length, kBarThumbInset, thumb_width);
    const Theme &theme = *inputs_->theme;
    if (shown.bar > 0) {
      const std::uint8_t fade = FadeOf(shown.bar);
      parts.track_colour = WithOpacity(
          WithOpacity(
              ResolveColour(theme, inputs_->variant, "scroll.bar.track"), fade),
          out.opacity);
      parts.thumb_colour = WithOpacity(
          WithOpacity(ThumbColour(id, run.axis, shown), fade), out.opacity);
      parts.thumb_radius = thumb_width / 2 * scale_;
    } else if (shown.indicator > 0) {
      parts.indicator =
          strip(thumb.top, thumb.length, kIndicatorInset, kIndicatorWidth);
      parts.indicator_colour = WithOpacity(
          WithOpacity(
              ResolveColour(theme, inputs_->variant, "scroll.indicator"),
              FadeOf(shown.indicator)),
          out.opacity);
    }
  }

  // A grid wholly clipped shows nothing, but its place is kept, so its cell
  // editor is hidden, or kept open, as it is for a grid in view (R3).
  void KeepClippedGrid(const Node &node, NodeId id) {
    if (node.kind != NodeKind::kGrid || !HasGrids()) {
      return;
    }
    if (std::optional<GridPlace> place = (*inputs_->grids)(id)) {
      places_.emplace(id, *std::move(place));
    }
  }

  // A grid's parts, and its two scroll bars, always shown (R14, R13).
  void ResolveGrid(NodeId id, ResolvedNode &out) {
    if (!HasGrids()) {
      return;
    }
    std::optional<GridPlace> place = (*inputs_->grids)(id);
    if (!place) {
      return;
    }
    const Theme &theme = *inputs_->theme;
    ControlStates states;
    states.disabled = !out.enabled;
    const auto colour = [&](std::string_view role) {
      return WithOpacity(ResolveColour(role, states, theme, inputs_->variant),
                         out.opacity);
    };
    const GridColours colours{
        .fill = colour("grid.fill"),
        .line = colour("grid.line"),
        .header_fill = colour("grid.header.fill"),
        .header_text = colour("grid.header.text"),
        .header_selected = colour("grid.header.selected"),
        .selection = colour(GridFocused(*place) ? "grid.selection"
                                                : "grid.selection.inactive"),
        .text = colour("text.body")};
    GridCanvas canvas;
    canvas.origin = {.x = out.box.x, .y = out.box.y};
    canvas.scale = scale_;
    canvas.box = out.device;
    canvas.clip = out.child_clip;
    canvas.font = ResolveFont(theme, "");
    GridPicture picture =
        PictureOf(place->shown, colours, canvas, *inputs_->text);
    out.grid_parts = std::move(picture.parts);
    out.grid_outline = std::move(picture.outline);
    ResolveGridBars(place->shown, out);
    places_.emplace(id, *std::move(place));
  }

  // Whether the app gave a way to ask for a grid's place.
  [[nodiscard]] bool HasGrids() const {
    return inputs_->grids != nullptr && *inputs_->grids;
  }

  // A node that shows nothing and takes no press.
  static void Hide(ResolvedNode &node) {
    node.hidden = true;
    node.visible = {};
    node.ring = {};
  }

  // Whether the grid or its cell editor has the keyboard focus, which the
  // selection's outline shows (R7).
  [[nodiscard]] bool GridFocused(const GridPlace &place) const {
    if (look_.states.focus) {
      return true;
    }
    return place.cell_editor && inputs_->states != nullptr &&
           *inputs_->states && (*inputs_->states)(*place.cell_editor).focus;
  }

  void ResolveGridBars(const GridShown &shown, ResolvedNode &out) const {
    const Theme &theme = *inputs_->theme;
    const auto device = [&](const scene::GridBox &box) {
      return Intersect(DeviceOf({.x = out.box.x + box.x,
                                 .y = out.box.y + box.y,
                                 .width = box.width,
                                 .height = box.height},
                                scale_),
                       out.child_clip);
    };
    const Colour track =
        WithOpacity(ResolveColour(theme, inputs_->variant, "scroll.bar.track"),
                    out.opacity);
    const Colour thumb =
        WithOpacity(ResolveColour(theme, inputs_->variant, "scroll.bar.thumb"),
                    out.opacity);
    const auto parts = [&](const GridBarShown &bar, double thickness) {
      return ScrollParts{.band = device(bar.band),
                         .thumb = device(bar.thumb),
                         .track_colour = track,
                         .thumb_colour = thumb,
                         .thumb_radius = thickness / 2 * scale_};
    };
    if (shown.bar_y.present) {
      out.scroll_y = parts(shown.bar_y, shown.bar_y.thumb.width);
    }
    if (shown.bar_x.present) {
      out.scroll_x = parts(shown.bar_x, shown.bar_x.thumb.height);
    }
  }

  // The fields of the grids: the cell editor over its cell, clipped to the
  // cell area, where an edit is open in it, and hidden where none is; the
  // linked field and an open edit's fields marked (R20, R21).
  void PlaceGridFields(const std::vector<Placement> &entries,
                       ResolvedFrame &frame) {
    for (const auto &[grid, place] : places_) {
      const std::size_t at = IndexOf(entries, grid);
      if (at == entries.size()) {
        continue;
      }
      const ResolvedNode shown = frame.nodes.at(at);
      if (place.cell_editor) {
        PlaceCellEditor(entries, frame, shown, place, *place.cell_editor);
      }
      const std::size_t linked = place.linked_field
                                     ? IndexOf(entries, *place.linked_field)
                                     : entries.size();
      if (linked != entries.size()) {
        ResolvedNode &field = frame.nodes.at(linked);
        field.grid_linked = true;
        field.grid_edit = place.open == GridField::kLinkedField;
      }
    }
  }

  // A field in a grid the worker has no place for shows nothing: the grid's
  // cell editor is hidden until the grid is placed (R3).
  void HideUnplacedCellEditors(const std::vector<Placement> &entries,
                               ResolvedFrame &frame) {
    for (std::size_t i = 0; i < entries.size(); ++i) {
      const std::size_t parent = entries.at(i).parent;
      ResolvedNode &field = frame.nodes.at(i);
      if (field.kind == NodeKind::kField && parent != i &&
          frame.nodes.at(parent).kind == NodeKind::kGrid &&
          !places_.contains(entries.at(parent).id)) {
        Hide(field);
      }
    }
  }

  // The grid's cell editor `editor`: over its cell, on the box the grid draws
  // the cell in, while the edit is open in it, and hidden from the first frame
  // otherwise (R3, R5, R6).
  void PlaceCellEditor(const std::vector<Placement> &entries,
                       ResolvedFrame &frame, const ResolvedNode &grid,
                       const GridPlace &place, NodeId editor) {
    const std::size_t at = IndexOf(entries, editor);
    if (at == entries.size()) {
      return;
    }
    const bool open = place.open == GridField::kCellEditor;
    if (!open) {
      Hide(frame.nodes.at(at));
      return;
    }
    if (!place.shown.cell_editor.has_value() ||
        !place.shown.cell_editor->visible) {
      // Scrolled wholly out of view it stays open and focused, and shows
      // nothing, so it takes no press (R21).
      ResolvedNode &field = frame.nodes.at(at);
      field.grid_edit = true;
      field.visible = {};
      field.ring = {};
      return;
    }
    const scene::GridBox &area = place.shown.area;
    // The box the grid draws the cell in, so the two texts meet (R6).
    const PixelRect cell =
        CellDeviceBox(place.shown.cell_editor->box,
                      {.x = grid.box.x, .y = grid.box.y}, scale_);
    override_ = CellEditorOverride{.box = {.x = cell.x / scale_,
                                           .y = cell.y / scale_,
                                           .width = cell.width / scale_,
                                           .height = cell.height / scale_},
                                   .clip = DeviceOf({.x = grid.box.x + area.x,
                                                     .y = grid.box.y + area.y,
                                                     .width = area.width,
                                                     .height = area.height},
                                                    scale_),
                                   .end_box = place.shown.cell_editor->at_end
                                                  ? std::optional(cell)
                                                  : std::nullopt};
    frame.nodes.at(at) = ResolvedNode{};
    ResolveOne(entries.at(at), at, frame, frame.nodes.at(at));
    ResolvedNode &field = frame.nodes.at(at);
    field.grid_edit = true;
    const int pad = Saturate(scene::kGridCellPadding * scale_);
    field.text_clip = Intersect(
        field.visible, PixelRect{.x = cell.x + pad,
                                 .y = cell.y,
                                 .width = std::max(0, cell.width - 2 * pad),
                                 .height = cell.height});
    // The selection shows only where the text does.
    for (PixelRect &shown : field.selection) {
      shown = Intersect(shown, field.text_clip);
    }
    std::erase_if(field.selection,
                  [](const PixelRect &shown) { return shown.Empty(); });
    override_.reset();
  }

  [[nodiscard]] static std::size_t IndexOf(
      const std::vector<Placement> &entries, NodeId id) {
    const auto found = std::ranges::find(entries, id, &Placement::id);
    return static_cast<std::size_t>(found - entries.begin());
  }

  // The opacity a node shows: its own, or what a motion gives it.
  [[nodiscard]] unsigned OpacityOf(NodeId id, const Node &node) const {
    const double committed = node.item.opacity;
    const std::optional<double> moving =
        inputs_->motion == nullptr
            ? std::nullopt
            : inputs_->motion->Shown(id, Property::kOpacity, committed,
                                     inputs_->now);
    return static_cast<unsigned>(
        std::clamp(std::floor(moving.value_or(committed) + kHalf), 0.0,
                   static_cast<double>(kFullOpacity)));
  }

  // The offsets a node shows, in units: its own resolved against what they
  // are a share of, or where a motion has them.
  [[nodiscard]] PointF OffsetOf(const Placement &entry,
                                const Node &node) const {
    const scene::OffsetPair committed{.x = node.item.offset_x,
                                      .y = node.item.offset_y};
    if (inputs_->motion != nullptr) {
      if (const auto moving =
              inputs_->motion->Shown(entry.id, Property::kOffset, committed,
                                     entry.basis, inputs_->now)) {
        return *moving;
      }
    }
    return {.x = ResolveOffset(committed.x, entry.basis.width),
            .y = ResolveOffset(committed.y, entry.basis.height)};
  }

  // The look of a control: its states, and whether it is enabled in its window.
  [[nodiscard]] Look LookOf(NodeId id, const Node &node, bool enabled) const {
    Look look;
    if (inputs_->states != nullptr && *inputs_->states) {
      look.states = (*inputs_->states)(id);
    }
    look.states.disabled = look.states.disabled || !enabled;
    look.moves = node.kind != NodeKind::kList;
    return look;
  }

  // A colour property as it is shown: the committed colour resolved for the
  // states of the control it is in, or where a motion has it; a change of
  // state moves over `motion.state`, eased out (R43).
  [[nodiscard]] Colour ColourOf(NodeId id, Property property, int slot,
                                std::string_view role) const {
    const Colour committed =
        ResolveColour(role, look_.states, *inputs_->theme, inputs_->variant);
    if (inputs_->motion == nullptr) {
      return committed;
    }
    if (const auto moving = inputs_->motion->Shown(
            id, property, committed, inputs_->now,
            {.theme = inputs_->theme, .variant = inputs_->variant})) {
      return *moving;
    }
    if (!look_.moves) {
      return committed;
    }
    return inputs_->motion->ShownColour(id, slot, committed, inputs_->now,
                                        state_ms_);
  }

  // The focused control's ring: 2 units outside its box, cut to its clip; a
  // choice's goes round its mark box, not its text as well (toolkit-showcase
  // R22).
  void ResolveRing(ResolvedNode &out) const {
    const double grow = kRingUnits * scale_;
    const PixelRect &base = out.RingBox();
    const RectF outer{.x = base.x - grow,
                      .y = base.y - grow,
                      .width = base.width + 2 * grow,
                      .height = base.height + 2 * grow};
    out.ring = Intersect(PixelRect{.x = Saturate(outer.x),
                                   .y = Saturate(outer.y),
                                   .width = Saturate(outer.width),
                                   .height = Saturate(outer.height)},
                         out.clip);
    out.ring_radius = out.RingBoxRadius() + grow;
    out.ring_colour = WithOpacity(
        ResolveColour(*inputs_->theme, inputs_->variant, "focus.ring"),
        out.opacity);
  }

  // The parts a switch or a choice draws apart from its own box.
  void ResolveMarks(const Node &node, ResolvedNode &out) const {
    if (const auto *flipper = std::get_if<SwitchProps>(&node.props)) {
      ResolveSwitch(*flipper, out);
    }
    if (const auto *choice = std::get_if<ChoiceProps>(&node.props)) {
      ResolveChoice(*choice, out);
    }
    if (const auto *divider = std::get_if<DividerProps>(&node.props)) {
      ResolveDivider(*divider, node, out);
    }
    out.has_tooltip = node.tooltip.has_value();
  }

  // A divider is a line of the `separator` color, over whose box and 3 units
  // each side the pointer grabs it; its pane's width and range are the
  // frame's, for a drag to start from (toolkit-showcase R9).
  void ResolveDivider(const DividerProps &props, const Node &node,
                      ResolvedNode &out) const {
    constexpr double kGrab = 3;
    Container line;
    line.fill = "separator";
    ResolveContainer(line, node, out);
    out.divider_width = props.width;
    out.divider_min = props.min;
    out.divider_max = props.max;
    out.grab = Intersect(DeviceOf({.x = out.box.x - kGrab,
                                   .y = out.box.y,
                                   .width = out.box.width + (2 * kGrab),
                                   .height = out.box.height},
                                  scale_),
                         out.clip);
  }

  // A choice's mark box in its leading 16 by 16 units, centered on its
  // height: a rounded square, or a circle for a radio option, filled and
  // bordered by its state, with a check, a dash or a dot in it
  // (toolkit-showcase R22, R23). A box fills with the accent as it is
  // checked; a radio option keeps its white and shows an accent dot and
  // border. The mark box has motion slots of its own, so the choice's own box
  // (which has no fill) does not follow them.
  void ResolveChoice(const ChoiceProps &props, ResolvedNode &out) const {
    using protocol::app::ChoiceShape;
    using protocol::app::ChoiceState;
    constexpr double kSide = 16;
    constexpr double kBoxRadius = 4;
    const bool radio = props.shape == ChoiceShape::kRadio;
    const bool on = props.state != ChoiceState::kOff;
    const double top = out.box.y + std::max(0.0, (out.box.height - kSide) / 2);
    out.choice_box = Intersect(
        DeviceOf({.x = out.box.x, .y = top, .width = kSide, .height = kSide},
                 scale_),
        out.clip);
    out.choice_radius = (radio ? kSide / 2 : kBoxRadius) * scale_;
    out.choice_unit = scale_;
    constexpr std::string_view kAccent = "choice.fill.on";
    out.choice_fill =
        WithOpacity(ColourOf(out.id, Property::kFill, kChoiceFillSlot,
                             on && !radio ? kAccent : "choice.fill"),
                    out.opacity);
    out.choice_border =
        WithOpacity(ColourOf(out.id, Property::kBorder, kChoiceBorderSlot,
                             on ? kAccent : "choice.border"),
                    out.opacity);
    out.choice_mark_colour =
        WithOpacity(ColourOf(out.id, Property::kColour, kChoiceMarkSlot,
                             radio ? kAccent : "choice.mark"),
                    out.opacity);
    using Mark = ResolvedNode::ChoiceMark;
    if (!on) {
      out.choice_mark = Mark::kNone;
    } else if (radio) {
      out.choice_mark = Mark::kDot;
    } else {
      out.choice_mark =
          props.state == ChoiceState::kMixed ? Mark::kDash : Mark::kCheck;
    }
  }

  // A switch's track, as a rounded box of half its height, and its knob, which
  // sits at the track's start while off and its end while on, and moves over
  // `motion.state` when that changes (system-settings R11).
  void ResolveSwitch(const SwitchProps &props, ResolvedNode &out) const {
    const std::string_view track =
        props.on ? "switch.track.on" : "switch.track";
    out.fill = WithOpacity(ColourOf(out.id, Property::kFill, kFillSlot, track),
                           out.opacity);
    out.radius = out.box.height / 2 * scale_;
    const double target = props.on ? 1.0 : 0.0;
    const double share = inputs_->motion != nullptr && look_.moves
                             ? inputs_->motion->ShownPlace(
                                   out.id, target, inputs_->now, state_ms_)
                             : target;
    const double diameter = std::max(0.0, out.box.height - kKnobLess);
    const double travel = std::max(0.0, out.box.width - out.box.height);
    out.knob = Intersect(DeviceOf({.x = out.box.x + kKnobInset + share * travel,
                                   .y = out.box.y + kKnobInset,
                                   .width = diameter,
                                   .height = diameter},
                                  scale_),
                         out.clip);
    out.knob_radius = diameter / 2 * scale_;
    out.knob_colour = WithOpacity(
        ColourOf(out.id, Property::kColour, kKnobSlot, "switch.knob"),
        out.opacity);
  }

  void ResolveContainer(const Container &container, const Node &node,
                        ResolvedNode &out) const {
    const Theme &theme = *inputs_->theme;
    out.fill = WithOpacity(
        ColourOf(out.id, Property::kFill, kFillSlot, container.fill),
        out.opacity);
    out.border = WithOpacity(
        ColourOf(out.id, Property::kBorder, kBorderSlot, container.border),
        out.opacity);
    out.radius = ResolveRadius(theme, container.radius) * scale_;
    out.border_width = container.border_width * scale_;
    out.corners = container.radius_corners;
    out.edges = container.border_edges;
    if (container.clip || AlwaysClips(node)) {
      out.child_clip = Intersect(out.clip, out.device);
    }
  }

  // The shown rows that the list's app has not built, as boxes in the
  // placeholder colour, from the list's padding, moved up by its offset.
  void ResolvePlaceholders(const ListProps &list, NodeId id, double offset,
                           ResolvedNode &out) const {
    const std::optional<RowRange> shown =
        ShownRows(list, offset, out.box.height);
    if (!shown) {
      return;
    }
    const Theme &theme = *inputs_->theme;
    const auto [left, top, right, bottom] =
        ResolvePadding(theme, list.container.padding);
    const double width = std::max(0.0, out.box.width - left - right);
    const std::set<std::uint32_t> held = HeldRows(*inputs_->tree, id);
    for (std::uint32_t row = shown->first; row <= shown->last; ++row) {
      if (held.contains(row)) {
        continue;
      }
      const RectF box{.x = out.box.x + left,
                      .y = out.box.y + top - offset +
                           row * static_cast<double>(list.row_height),
                      .width = width,
                      .height = static_cast<double>(list.row_height)};
      const PixelRect device = Intersect(DeviceOf(box, scale_), out.child_clip);
      if (!device.Empty()) {
        out.placeholders.push_back(device);
      }
    }
    out.placeholder = WithOpacity(
        ResolveColour(theme, inputs_->variant, "list.row.placeholder"),
        out.opacity);
  }

  // A disabled text takes its colour's disabled variant, or when it has none
  // the body text's, whatever colour the app gave it (R6, R11).
  [[nodiscard]] std::string TextRole(const TextProps &props) const {
    if (look_.states.disabled &&
        !inputs_->theme->roles.contains(props.colour + ".disabled")) {
      return "text.body.disabled";
    }
    return props.colour;
  }

  void ResolveText(const TextProps &props, ResolvedNode &out) const {
    out.colour = WithOpacity(
        ColourOf(out.id, Property::kColour, kColourSlot, TextRole(props)),
        out.opacity);
    if (props.text.empty() || out.colour.alpha == 0) {
      return;
    }
    const double width = out.box.width * scale_;
    out.text = inputs_->text->Lay(TextSpecOf(*inputs_->theme, props), width);
    out.text_origin = Centred(out.box.x * scale_, out.box.y * scale_,
                              out.box.height * scale_, *out.text);
  }

  void ResolveField(const FieldProps &props, ResolvedNode &out) const {
    const Theme &theme = *inputs_->theme;
    const bool placeholder = props.text.empty();
    const std::string_view role = placeholder
                                      ? std::string_view("field.placeholder")
                                      : std::string_view(props.colour);
    out.colour = WithOpacity(
        placeholder ? ResolveColour(theme, inputs_->variant, role)
                    : ColourOf(out.id, Property::kColour, kColourSlot, role),
        out.opacity);
    const bool edited = inputs_->fields != nullptr && *inputs_->fields;
    const bool shows_text =
        (!placeholder || !props.placeholder.empty()) && out.colour.alpha != 0;
    if (!shows_text && !edited) {
      return;
    }
    LayField(props, placeholder, shows_text, edited, out);
  }

  // Where a field's text of `width` device pixels starts: `x`, the text
  // place, unless it is a cell editor's text that ends at the end text place,
  // as a right-aligned cell's does while it fits (R19).
  [[nodiscard]] double TextStartX(double x, double width) const {
    if (override_ && override_->end_box) {
      return EndTextX(*override_->end_box, width, scale_);
    }
    return x;
  }

  // A field's text laid out, where it is drawn and what its editing adds.
  void LayField(const FieldProps &props, bool placeholder, bool shows_text,
                bool edited, ResolvedNode &out) const {
    const Theme &theme = *inputs_->theme;
    const auto [left, top, right, bottom] =
        ResolvePadding(theme, props.container.padding);
    const double height = std::max(0.0, out.box.height - top - bottom);
    const double inner = FieldInnerWidth(theme, props, out.box.width, scale_);
    if (shows_text) {
      out.text =
          inputs_->text->Lay(FieldSpecOf(theme, props, placeholder), inner);
    }
    // The layout of the field's own text, which the editor works over.
    const std::shared_ptr<const TextLayout> own =
        placeholder || !shows_text
            ? inputs_->text->Lay(FieldSpecOf(theme, props, false), inner)
            : out.text;
    PointF origin = Centred((out.box.x + left) * scale_,
                            (out.box.y + top) * scale_, height * scale_, *own);
    origin.x = TextStartX(origin.x, own->width);
    if (edited) {
      if (const auto shown = (*inputs_->fields)(out.id, *own, inner)) {
        origin.x = Clamped(origin.x - shown->scroll);
        ResolveEditing(*shown, *own, origin, out);
      }
    }
    // An edited field's own text keeps its layout, which edits read, even
    // when its colour shows none of it.
    if (edited && !placeholder) {
      out.text = own;
    }
    if (out.text != nullptr) {
      out.text_origin = origin;
    }
  }

  // A text area: its text colour, and the lines, selection and caret the area
  // shows between its paddings (R2, R7, R28, R29).
  void ResolveArea(const AreaProps &props, ResolvedNode &out) const {
    out.colour = WithOpacity(
        ColourOf(out.id, Property::kColour, kColourSlot, props.colour),
        out.opacity);
    if (inputs_->areas == nullptr || !*inputs_->areas) {
      return;
    }
    const Theme &theme = *inputs_->theme;
    const auto [left, top, right, bottom] =
        ResolvePadding(theme, props.container.padding);
    const double inner_width = std::max(0.0, out.box.width - left - right);
    const double inner_height = std::max(0.0, out.box.height - top - bottom);
    const auto view =
        (*inputs_->areas)(out.id, inner_width * scale_, inner_height * scale_);
    if (!view) {
      return;
    }
    const PointF origin{
        .x = Clamped((out.box.x + left) * scale_),
        .y = Clamped((out.box.y + top) * scale_ - view->offset)};
    for (const AreaLine &line : view->lines) {
      out.area_lines.push_back(
          {.layout = line.layout,
           .index = line.index,
           .origin = {.x = origin.x, .y = Clamped(origin.y + line.top)}});
    }
    ResolveAreaEditing(*view, origin, out);
  }

  // A text area's selection, one box on each line it covers, and its caret.
  void ResolveAreaEditing(const AreaView &view, const PointF &origin,
                          ResolvedNode &out) const {
    const Theme &theme = *inputs_->theme;
    if (view.selection) {
      out.selection_colour =
          WithOpacity(ResolveColour(theme, inputs_->variant, "field.selection"),
                      out.opacity);
      for (const AreaLine &line : view.lines) {
        ResolveLineSelection(*view.selection, line, origin, out);
      }
    }
    if (view.caret && look_.states.focus && view.caret_shown) {
      out.caret_colour = WithOpacity(
          ResolveColour(theme, inputs_->variant, "field.caret"), out.opacity);
      const int width = std::max(1, Saturate(scale_));
      const int x = std::min(Saturate(origin.x + view.caret->x),
                             out.child_clip.Right() - width);
      out.caret = Intersect(
          PixelRect{.x = x,
                    .y = Saturate(origin.y + view.caret->top),
                    .width = width,
                    .height = std::max(1, Saturate(view.caret->height))},
          out.child_clip);
    }
  }

  // The boxes of the graphemes of one line inside `range`, joined where they
  // touch.
  static void ResolveLineSelection(
      const std::pair<std::size_t, std::size_t> &range, const AreaLine &line,
      const PointF &origin, ResolvedNode &out) {
    const TextLayout &layout = *line.layout;
    const int top = Saturate(origin.y + line.top);
    const int height = std::max(1, Saturate(line.Line().height));
    SelectionRuns runs(out, top, height);
    for (std::size_t i = 0; i + 1 < layout.stops.size(); ++i) {
      const CaretStop &from = layout.stops.at(i);
      const CaretStop &to = layout.stops.at(i + 1);
      if (from.line != line.index || to.line != line.index ||
          from.byte + line.base < range.first ||
          to.byte + line.base > range.second) {
        continue;
      }
      runs.Add(Saturate(origin.x + std::min(from.x, to.x)),
               Saturate(origin.x + std::max(from.x, to.x)));
    }
    runs.Flush();
  }

  // A field's selection and caret, from where its text is drawn (R28, R29).
  void ResolveEditing(const FieldShown &shown, const TextLayout &text,
                      const PointF &origin, ResolvedNode &out) const {
    const Theme &theme = *inputs_->theme;
    const int top = Saturate(origin.y);
    const int line = std::max(1, Saturate(text.height));
    if (shown.selection) {
      out.selection_colour =
          WithOpacity(ResolveColour(theme, inputs_->variant, "field.selection"),
                      out.opacity);
      ResolveSelection(*shown.selection, text, origin.x, top, line, out);
    }
    if (look_.states.focus && shown.caret_shown) {
      out.caret_colour = WithOpacity(
          ResolveColour(theme, inputs_->variant, "field.caret"), out.opacity);
      const int width = std::max(1, Saturate(scale_));
      // A caret at the box's right edge stays inside it.
      const int x = std::min(Saturate(origin.x + text.CaretX(shown.caret)),
                             out.child_clip.Right() - width);
      out.caret =
          Intersect(PixelRect{.x = x, .y = top, .width = width, .height = line},
                    out.child_clip);
    }
  }

  // The boxes of the graphemes in `[first, last)`, joined where they touch, cut
  // to the field's box.
  static void ResolveSelection(const std::pair<std::size_t, std::size_t> &range,
                               const TextLayout &text, double left, int top,
                               int line, ResolvedNode &out) {
    SelectionRuns runs(out, top, line);
    for (std::size_t i = 0; i + 1 < text.stops.size(); ++i) {
      const CaretStop &from = text.stops.at(i);
      const CaretStop &to = text.stops.at(i + 1);
      if (from.byte < range.first || to.byte > range.second ||
          from.line != to.line) {
        continue;
      }
      runs.Add(Saturate(left + std::min(from.x, to.x)),
               Saturate(left + std::max(from.x, to.x)));
    }
    runs.Flush();
  }

  // Where a text's top-left is when its lines are centred on `height`, or
  // start at the top when they are taller.
  static PointF Centred(double x, double y, double height,
                        const TextLayout &text) {
    return {.x = Clamped(x),
            .y = Clamped(y + std::max(0.0, (height - text.height) * kHalf))};
  }

  const FrameInputs *inputs_;
  double scale_;
  double state_ms_;
  /// The look of each node resolved so far, by its place, and of the node
  /// being resolved.
  std::vector<Look> looks_;
  Look look_;
  /// The Tab stop each node resolved so far lies under, by its place.
  std::vector<std::int64_t> stops_;
  /// What each grid of the frame shows, by node, and where the open edit
  /// field is, while it is resolved over its cell.
  std::map<NodeId, GridPlace> places_;
  std::optional<CellEditorOverride> override_;
};

}  // namespace

void ResolveFrame(const FrameInputs &inputs, ResolvedFrame &frame) {
  Resolver(inputs).Run(frame);
}

Region Diff(const ResolvedFrame &previous, const ResolvedFrame &next) {
  Region damage;
  if (previous.content != next.content ||
      previous.background != next.background) {
    damage.Add(previous.content);
    damage.Add(next.content);
    return damage;
  }
  const std::size_t common = std::min(previous.nodes.size(), next.nodes.size());
  for (std::size_t i = 0; i < common; ++i) {
    const ResolvedNode &was = previous.nodes.at(i);
    const ResolvedNode &is = next.nodes.at(i);
    if (!(was == is)) {
      damage.Add(was.visible);
      damage.Add(is.visible);
      damage.Add(was.ring);
      damage.Add(is.ring);
    }
  }
  for (std::size_t i = common; i < previous.nodes.size(); ++i) {
    damage.Add(previous.nodes.at(i).visible);
    damage.Add(previous.nodes.at(i).ring);
  }
  for (std::size_t i = common; i < next.nodes.size(); ++i) {
    damage.Add(next.nodes.at(i).visible);
    damage.Add(next.nodes.at(i).ring);
  }
  if (previous.tooltip != next.tooltip) {
    // The tooltip going, coming or changing damages where it was and is.
    if (previous.tooltip) {
      damage.Add(previous.tooltip->box);
    }
    if (next.tooltip) {
      damage.Add(next.tooltip->box);
    }
  }
  return damage;
}

}  // namespace solibre::display
