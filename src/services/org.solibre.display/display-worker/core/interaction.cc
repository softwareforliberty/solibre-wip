#include "interaction.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

#include "drawing/geometry.h"
#include "focus.h"
#include "frame.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/grid_keys.h"
#include "scene/keysyms.h"
#include "scene/rules.h"
#include "scene_tree.h"
#include "tokens.h"

namespace solibre::display {
namespace {

using protocol::app::NodeKind;
using protocol::app::RegionKind;
namespace worker = protocol::worker;

// Whether the kind is a flip control: a press that ends on it is one click of
// count 1, with no `pressed` or `released`.
bool Flips(NodeKind kind) {
  return kind == NodeKind::kSwitch || kind == NodeKind::kChoice;
}

// An enabled divider takes the pointer (toolkit-showcase R9).
bool IsGrabbable(const ResolvedNode &node) {
  return node.kind == NodeKind::kDivider && node.enabled;
}

// The node a link naming a box focuses: the Tab stop of the radio group the
// box holds, which is one of its options, never a stop the box inherits from
// above; else the stop the box itself names, else the box.
NodeId StopOfBox(const ResolvedFrame &frame, const ResolvedNode &box) {
  const auto index = static_cast<std::size_t>(&box - frame.nodes.data());
  const auto is_radio = [&](const ResolvedNode &child) {
    return child.parent == index && child.id != box.id &&
           child.kind == NodeKind::kChoice &&
           child.choice_shape == protocol::app::ChoiceShape::kRadio;
  };
  const auto option = std::ranges::find_if(frame.nodes, is_radio);
  if (option == frame.nodes.end()) {
    return box.tab_stop >= 0 ? static_cast<NodeId>(box.tab_stop) : box.id;
  }
  // The options share one stop, of them, or one the box inherits.
  const auto stop = static_cast<NodeId>(option->tab_stop);
  const bool is_own_option =
      option->tab_stop >= 0 &&
      std::ranges::any_of(frame.nodes, [&](const ResolvedNode &other) {
        return other.id == stop && other.parent == index;
      });
  return is_own_option ? stop : box.id;
}

// Tells the text area `node`, if it is one, that its press ended.
void EndAreaPress(const ResolvedNode *node, Effects &effects) {
  if (node != nullptr && node->kind == NodeKind::kTextArea) {
    AreaEdit edit;
    edit.kind = AreaEdit::Kind::kRelease;
    edit.node = node->id;
    effects.area_edits.push_back(edit);
  }
}

// A box that is a control, or that reports the presses on it: it takes the
// presses on it, and passes none to what is behind.
bool IsPressBox(const ResolvedNode &node) {
  return node.kind == NodeKind::kBox &&
         (node.focusable || node.pointer_buttons != 0);
}

bool Takes(const ResolvedNode &node) {
  return !node.hidden &&
         (node.kind == NodeKind::kRegion || node.kind == NodeKind::kButton ||
          IsGrabbable(node) || node.kind == NodeKind::kField ||
          node.kind == NodeKind::kTextArea || Flips(node.kind) ||
          node.kind == NodeKind::kGrid || node.label_for >= 0 ||
          IsPressBox(node));
}

// Whether a node sends region events: a field takes the press and sends none.
bool SendsEvents(const ResolvedNode &node) {
  return node.kind == NodeKind::kRegion || node.kind == NodeKind::kButton;
}

constexpr std::uint8_t kShiftLeftBit = 1;
constexpr std::uint8_t kShiftRightBit = 2;
constexpr std::uint8_t kControlLeftBit = 4;
constexpr std::uint8_t kControlRightBit = 8;
constexpr std::uint8_t kSuperLeftBit = 16;
constexpr std::uint8_t kSuperRightBit = 32;
constexpr std::uint8_t kAltLeftBit = 64;
constexpr std::uint8_t kAltRightBit = 128;

// The held modifiers as the app's `key` and `region` carry them (R3, R4).
constexpr std::uint8_t kSuperProtocolBit = 1;
constexpr std::uint8_t kAltProtocolBit = 4;
constexpr std::uint8_t kControlProtocolBit = 8;

// The modifier bit a keysym sets, or 0.
std::uint8_t ModifierBit(std::uint32_t keysym) {
  switch (keysym) {
    case keysym::kShiftLeft:
      return kShiftLeftBit;
    case keysym::kShiftRight:
      return kShiftRightBit;
    case keysym::kControlLeft:
      return kControlLeftBit;
    case keysym::kControlRight:
      return kControlRightBit;
    case keysym::kSuperLeft:
      return kSuperLeftBit;
    case keysym::kSuperRight:
      return kSuperRightBit;
    case keysym::kAltLeft:
      return kAltLeftBit;
    case keysym::kAltRight:
      return kAltRightBit;
    default:
      return 0;
  }
}

bool IsEnter(std::uint32_t keysym) {
  return keysym == keysym::kReturn || keysym == keysym::kKeypadEnter;
}

const ResolvedNode *Find(const ResolvedFrame &frame, NodeId id);

// Whether the point is in a node's scroll bar, one of a grid's two or the
// one of a scroll.
bool InBand(const ResolvedNode &node, double x, double y) {
  const auto holds = [x, y](const ScrollParts &parts) {
    return !parts.band.Empty() && Holds(parts.band, x, y);
  };
  return holds(node.scroll_y) || holds(node.scroll_x);
}

// Whose band the point is in: a two-way view has one along each edge. Down,
// where there is no node.
ScrollAxis BandAxis(const ResolvedNode *node, double x, double y) {
  return node == nullptr || Holds(node->scroll_y.band, x, y) ? ScrollAxis::kY
                                                             : ScrollAxis::kX;
}

// Which of the node's thumbs the point is on, if either.
std::optional<ScrollAxis> ThumbAt(const ResolvedNode &node, double x,
                                  double y) {
  if (Holds(node.scroll_y.thumb, x, y)) {
    return ScrollAxis::kY;
  }
  if (Holds(node.scroll_x.thumb, x, y)) {
    return ScrollAxis::kX;
  }
  return std::nullopt;
}

// Whether the node, if it is there, looks different in a state: a region has
// no look.
bool Visual(const ResolvedFrame &frame, std::optional<NodeId> id) {
  const ResolvedNode *node = id ? Find(frame, *id) : nullptr;
  return node != nullptr && node->kind != NodeKind::kRegion;
}

const ResolvedNode *Find(const ResolvedFrame &frame, NodeId id) {
  for (const ResolvedNode &node : frame.nodes) {
    if (node.id == id) {
      return &node;
    }
  }
  return nullptr;
}

// The node, if it is in the frame and enabled.
const ResolvedNode *FindEnabled(const ResolvedFrame &frame, NodeId id) {
  const ResolvedNode *node = Find(frame, id);
  return node != nullptr && node->enabled ? node : nullptr;
}

// Adds what `more` redraws and calls on the scroll bars to `effects`.
void Merge(Effects &effects, const Effects &more) {
  effects.redraw = effects.redraw || more.redraw;
  for (const BarCall &call : more.bars) {
    effects.bars.push_back(call);
  }
}

// The overlaid node, the last in tree order, whose box holds the point.
std::optional<NodeId> OverlayAt(const ResolvedFrame &frame, double x,
                                double y) {
  for (const ResolvedNode &node : std::views::reverse(frame.nodes)) {
    if (std::cmp_equal(node.overlay_root, node.id) && !node.hidden &&
        Holds(node.visible, x, y)) {
      return node.id;
    }
  }
  return std::nullopt;
}

// Whether a press under the overlay, if there is one, can reach the node: only
// what the overlay is or holds can.
bool Reaches(const std::optional<NodeId> &overlay, const ResolvedNode &node) {
  return !overlay || std::cmp_equal(node.overlay_root, *overlay);
}

// The divider whose grab zone holds the point: it reaches over what is beside
// it, so it is tried first, and only in a frame that has one.
std::optional<NodeId> GrabbedDivider(const ResolvedFrame &frame, double x,
                                     double y) {
  if (!frame.has_dividers) {
    return std::nullopt;
  }
  for (const ResolvedNode &node : std::views::reverse(frame.nodes)) {
    if (!node.hidden && IsGrabbable(node) && Holds(node.grab, x, y)) {
      return node.id;
    }
  }
  return std::nullopt;
}

}  // namespace

std::optional<NodeId> Interaction::Hit(const ResolvedFrame &frame, double x,
                                       double y) {
  if (const std::optional<NodeId> divider = GrabbedDivider(frame, x, y)) {
    return divider;
  }
  // A press inside an overlaid node reaches nothing beneath it (R27).
  const std::optional<NodeId> overlay = OverlayAt(frame, x, y);
  for (const ResolvedNode &node : std::views::reverse(frame.nodes)) {
    if (Reaches(overlay, node) && Takes(node) && !IsGrabbable(node) &&
        Holds(node.visible, x, y)) {
      return node.id;
    }
  }
  return std::nullopt;
}

std::vector<NodeId> Interaction::ScrollTargets(
    const ResolvedFrame &frame) const {
  std::vector<NodeId> targets;
  if (!pointer_) {
    return targets;
  }
  // The node whose band the pointer is in comes first (R73).
  const std::optional<NodeId> band = BandAt(frame, pointer_->x, pointer_->y);
  if (band) {
    targets.push_back(*band);
  }
  for (const ResolvedNode &node : std::views::reverse(frame.nodes)) {
    if ((node.kind == NodeKind::kScroll || node.kind == NodeKind::kList ||
         node.kind == NodeKind::kTextArea || node.kind == NodeKind::kGrid) &&
        node.id != band && Holds(node.visible, pointer_->x, pointer_->y)) {
      targets.push_back(node.id);
    }
  }
  return targets;
}

std::optional<NodeId> Interaction::BandAt(const ResolvedFrame &frame, double x,
                                          double y) {
  for (const ResolvedNode &node : std::views::reverse(frame.nodes)) {
    if (InBand(node, x, y)) {
      return node.id;
    }
  }
  return std::nullopt;
}

Effects Interaction::BarOver(std::optional<NodeId> band,
                             const ResolvedFrame &frame, double x, double y) {
  Effects effects;
  const ResolvedNode *node = band ? Find(frame, *band) : nullptr;
  const ScrollAxis over = BandAxis(node, x, y);
  if (band != bar_over_ || (band && over != bar_over_axis_)) {
    MoveBarOver(band, over, x, y, effects);
  }
  const std::optional<ScrollAxis> axis =
      node == nullptr ? std::nullopt : ThumbAt(*node, x, y);
  const std::optional<NodeId> thumb = axis ? band : std::nullopt;
  effects.redraw = thumb != thumb_hover_ || (thumb && axis != thumb_axis_);
  thumb_hover_ = thumb;
  thumb_axis_ = axis.value_or(ScrollAxis::kY);
  return effects;
}

void Interaction::MoveBarOver(std::optional<NodeId> band, ScrollAxis axis,
                              double x, double y, Effects &effects) {
  if (bar_over_) {
    effects.bars.push_back({.kind = BarCall::Kind::kLeave,
                            .node = *bar_over_,
                            .y = y,
                            .x = x,
                            .horizontal = bar_over_axis_ == ScrollAxis::kX});
  }
  if (band) {
    effects.bars.push_back({.kind = BarCall::Kind::kOver,
                            .node = *band,
                            .y = y,
                            .x = x,
                            .horizontal = axis == ScrollAxis::kX});
  }
  bar_over_ = band;
  bar_over_axis_ = axis;
}

// What a motion does when no press holds the pointer: the band under it, or
// the node under it, is hovered.
Effects Interaction::Refresh(const ResolvedFrame &frame, double x, double y) {
  const std::optional<NodeId> band =
      outside_ ? std::nullopt : BandAt(frame, x, y);
  Effects effects = BarOver(band, frame, x, y);
  const Effects hover = Hover(band ? std::nullopt : Hit(frame, x, y));
  effects.redraw = effects.redraw || hover.redraw;
  return effects;
}

// A left press in the band at (x, y): on the thumb a drag begins, and in the
// track a page, and the band's node has the pointer until the release (R74,
// R75).
Effects Interaction::PressBar(NodeId band, const ResolvedFrame &frame, double x,
                              double y) {
  Effects effects = BarOver(band, frame, x, y);
  const ResolvedNode *node = Find(frame, band);
  bar_horizontal_ = BandAxis(node, x, y) == ScrollAxis::kX;
  bar_drag_ =
      node != nullptr &&
      Holds((bar_horizontal_ ? node->scroll_x : node->scroll_y).thumb, x, y);
  bar_press_ = band;
  thumb_hover_.reset();
  effects.bars.push_back({.kind = bar_drag_ ? BarCall::Kind::kDragBegin
                                            : BarCall::Kind::kPageBegin,
                          .node = band,
                          .y = y,
                          .x = x,
                          .horizontal = bar_horizontal_});
  static_cast<void>(Hover(std::nullopt));
  effects.redraw = true;
  return effects;
}

// The release of the left button that holds a scroll bar.
Effects Interaction::ReleaseBar(NodeId node, double x, double y) {
  Effects effects;
  effects.bars.push_back(
      {.kind = bar_drag_ ? BarCall::Kind::kDragEnd : BarCall::Kind::kPageEnd,
       .node = node,
       .y = y,
       .x = x,
       .horizontal = bar_horizontal_});
  effects.redraw = true;
  bar_press_.reset();
  bar_drag_ = false;
  bar_horizontal_ = false;
  return effects;
}

ControlStates Interaction::States(NodeId node) const {
  ControlStates states;
  const bool key_pressed = std::ranges::any_of(
      key_presses_, [&](const auto &entry) { return entry.second == node; });
  // A pressed box stays pressed wherever the pointer goes, and no other node
  // is hovered meanwhile.
  const std::optional<NodeId> box = box_.Node();
  states.pressed =
      (pressed_ == node && pressed_over_) || box == node || key_pressed;
  states.hover = hovered_ == node && (!pressed_ || pressed_ == node) &&
                 (!box || box == node);
  states.focus = keyboard_ && focus_ == node;
  return states;
}

void Interaction::EndKeyPresses(const ResolvedFrame &frame, Effects &effects) {
  for (const auto &[key, node] : key_presses_) {
    const ResolvedNode *held = FindEnabled(frame, node);
    if (held != nullptr && !Flips(held->kind)) {
      effects.events.push_back({.window = window_,
                                .region = node,
                                .kind = RegionKind::kReleased,
                                .count = 0});
    }
  }
  effects.redraw = effects.redraw || !key_presses_.empty();
  key_presses_.clear();
}

void Interaction::MoveFocus(std::optional<NodeId> to,
                            const ResolvedFrame &frame, Effects &effects) {
  if (to == focus_) {
    return;
  }
  EndKeyPresses(frame, effects);
  SetFocus(to, frame, effects);
  effects.redraw = true;
  effects.reveal = to;
}

void Interaction::SetFocus(std::optional<NodeId> to, const ResolvedFrame &frame,
                           Effects &effects) {
  if (focus_ && focus_is_field_) {
    effects.field_focus.push_back(
        {.node = *focus_, .focused = false, .area = focus_is_area_});
  }
  focus_ = to;
  focus_is_field_ = false;
  focus_is_area_ = false;
  if (!to) {
    return;
  }
  const ResolvedNode *control = FindEnabled(frame, *to);
  focus_is_area_ = control != nullptr && control->kind == NodeKind::kTextArea;
  focus_is_field_ = focus_is_area_ ||
                    (control != nullptr && control->kind == NodeKind::kField);
  if (focus_is_field_) {
    effects.field_focus.push_back(
        {.node = *to, .focused = true, .area = focus_is_area_});
  }
}

namespace {

// The call a press on the node makes of a grid's editor, if it is on the grid,
// its linked field with no edit open, or an open edit's field.
std::optional<GridInput::Kind> GridPressKind(const ResolvedNode &node) {
  if (node.kind == NodeKind::kGrid) {
    return GridInput::Kind::kPress;
  }
  if (node.kind != NodeKind::kField) {
    return std::nullopt;
  }
  if (node.grid_edit) {
    return GridInput::Kind::kFieldPress;
  }
  return node.grid_linked ? std::optional(GridInput::Kind::kLinkedFieldPress)
                          : std::nullopt;
}

}  // namespace

// A press on a grid, its linked field with no edit open, or an open edit's
// field: the editor decides, and moves the focus by its effects (R20, R34).
// Whether the node is one of them.
bool Interaction::PressGridPart(const ResolvedNode &node, double x, double y,
                                Effects &effects) {
  const std::optional<GridInput::Kind> kind = GridPressKind(node);
  if (!kind) {
    return false;
  }
  GridInput input;
  input.kind = *kind;
  input.node = node.id;
  input.x = x;
  input.y = y;
  effects.grid_inputs.push_back(input);
  if (*kind == GridInput::Kind::kFieldPress) {
    // The app's text input places the caret of the open edit's field.
    effects.text_pointers.push_back(
        TextPointerOf(node, protocol::app::TextPointerKind::kPress, x));
  }
  return true;
}

Effects Interaction::Press(const ResolvedFrame &frame, double x, double y,
                           std::uint64_t time) {
  Effects effects;
  const std::optional<NodeId> hit = Hit(frame, x, y);
  if (!hit) {
    return effects;
  }
  const ResolvedNode *node = FindEnabled(frame, *hit);
  if (node == nullptr) {
    return effects;
  }
  pressed_ = hit;
  press_time_ = time;
  pressed_over_ = true;
  effects.redraw = Visual(frame, hit);
  if (node->kind == NodeKind::kDivider) {
    grab_ = DividerGrab{
        .x = x, .width = node->divider_width, .last = node->divider_width};
    return effects;
  }
  if (PressGridPart(*node, x, y, effects)) {
    return effects;
  }
  if (node->kind == NodeKind::kField) {
    MoveFocus(hit, frame, effects);
    effects.text_pointers.push_back(
        TextPointerOf(*node, protocol::app::TextPointerKind::kPress, x));
  } else if (node->kind == NodeKind::kTextArea) {
    MoveFocus(hit, frame, effects);
    AreaEdit edit;
    edit.kind = AreaEdit::Kind::kPress;
    edit.node = *hit;
    edit.modifiers = HeldModifiers();
    edit.x = x;
    edit.y = y;
    edit.time = time;
    effects.area_edits.push_back(edit);
  }
  if (SendsEvents(*node)) {
    effects.events.push_back({.window = window_,
                              .region = *hit,
                              .kind = RegionKind::kPressed,
                              .count = 0});
  }
  return effects;
}

Effects Interaction::Release(const ResolvedFrame &frame, double x, double y) {
  Effects effects;
  if (!pressed_) {
    return effects;
  }
  const NodeId id = *pressed_;
  pressed_.reset();
  grab_.reset();
  pressed_over_ = false;
  effects.redraw = Visual(frame, id);
  const ResolvedNode *node = FindEnabled(frame, id);
  EndAreaPress(node, effects);
  if (node != nullptr && node->label_for >= 0) {
    ClickLabel(*node, frame, Holds(node->visible, x, y), effects);
    return effects;
  }
  if (node != nullptr && Flips(node->kind)) {
    if (Holds(node->visible, x, y)) {
      effects.flips.push_back(id);
    }
    return effects;
  }
  if (node == nullptr || !SendsEvents(*node)) {
    return effects;
  }
  effects.events.push_back({.window = window_,
                            .region = id,
                            .kind = RegionKind::kReleased,
                            .count = 0});
  if (Holds(node->visible, x, y)) {
    effects.events.push_back({.window = window_,
                              .region = id,
                              .kind = RegionKind::kClicked,
                              .count = CountClick(id),
                              .modifiers = HeldModifiers()});
  }
  return effects;
}

// A click on a linked label acts on its control as a click on the control
// would: it takes the focus (toolkit-polish R17).
void Interaction::ClickLabel(const ResolvedNode &label,
                             const ResolvedFrame &frame, bool released_over,
                             Effects &effects) {
  const ResolvedNode *control =
      FindEnabled(frame, static_cast<NodeId>(label.label_for));
  if (!released_over || control == nullptr) {
    return;
  }
  const NodeId target = control->kind == NodeKind::kBox
                            ? StopOfBox(frame, *control)
                            : control->id;
  if (StillFocusable(frame, target)) {
    MoveFocus(target, frame, effects);
  }
  const bool box_choice =
      control->kind == NodeKind::kChoice &&
      control->choice_shape == protocol::app::ChoiceShape::kBox;
  if (control->kind == NodeKind::kSwitch || box_choice) {
    effects.flips.push_back(control->id);
  }
  effects.redraw = true;
}

std::uint8_t Interaction::CountClick(NodeId node) {
  constexpr std::uint64_t kDoubleClickUs = 500'000;
  constexpr std::uint8_t kMostClicks = 255;
  const bool again = last_click_ && last_click_->node == node &&
                     press_time_ >= last_click_->time &&
                     press_time_ - last_click_->time <= kDoubleClickUs;
  const std::uint8_t count = again ? static_cast<std::uint8_t>(std::min<int>(
                                         last_click_->count + 1, kMostClicks))
                                   : 1;
  last_click_ = LastClick{.node = node, .time = press_time_, .count = count};
  return count;
}

Effects Interaction::Hover(std::optional<NodeId> now) {
  Effects effects;
  effects.redraw = now != hovered_;
  hovered_ = now;
  return effects;
}

Effects Interaction::OnPointer(const worker::Pointer &event,
                               const ResolvedFrame &frame) {
  constexpr double kPoint = 1.0 / kPointsPerUnit;
  const double x = event.x * kPoint * frame.scale;
  const double y = event.y * kPoint * frame.scale;
  event_time_ = event.time;
  if (event.kind == worker::PointerKind::kLeave) {
    pointer_.reset();
  } else {
    pointer_ = PointF{.x = x, .y = y};
  }
  switch (event.kind) {
    case worker::PointerKind::kEnter:
    case worker::PointerKind::kMotion: {
      Effects effects = Motion(frame, x, y);
      DragBox(event, frame, effects);
      return effects;
    }
    case worker::PointerKind::kLeave:
      return Leave(frame, y);
    case worker::PointerKind::kPress:
      return PressAny(event, frame, x, y);
    case worker::PointerKind::kRelease:
      return ReleaseAny(event, frame, x, y);
  }
  return {};
}

Effects Interaction::Motion(const ResolvedFrame &frame, double x, double y) {
  if (bar_press_) {
    // A press on the bar has the pointer wherever it goes (R74, R75).
    Effects effects;
    effects.bars.push_back(
        {.kind = bar_drag_ ? BarCall::Kind::kDragTo : BarCall::Kind::kPageTo,
         .node = *bar_press_,
         .y = y,
         .x = x,
         .horizontal = bar_horizontal_});
    return effects;
  }
  Effects effects = Refresh(frame, x, y);
  if (pressed_) {
    Drag(frame, *pressed_, x, y, effects);
  }
  return effects;
}

void Interaction::Drag(const ResolvedFrame &frame, NodeId pressed, double x,
                       double y, Effects &effects) {
  const ResolvedNode *node = Find(frame, pressed);
  const bool over = node != nullptr && Holds(node->visible, x, y);
  effects.redraw =
      effects.redraw || (over != pressed_over_ && Visual(frame, pressed));
  pressed_over_ = over;
  if (node != nullptr && node->kind == NodeKind::kDivider) {
    DragDivider(*node, x, frame.scale, effects);
  } else if (node != nullptr) {
    DragText(*node, x, y, effects);
  }
}

// The drag of a pressed field or text area: a field's is the toolkit's to
// make, an area's the worker's.
void Interaction::DragText(const ResolvedNode &node, double x, double y,
                           Effects &effects) const {
  if (node.kind == NodeKind::kField) {
    effects.text_pointers.push_back(
        TextPointerOf(node, protocol::app::TextPointerKind::kDrag, x));
  } else if (node.kind == NodeKind::kTextArea) {
    AreaEdit drag;
    drag.kind = AreaEdit::Kind::kDrag;
    drag.node = node.id;
    drag.x = x;
    drag.y = y;
    drag.time = event_time_;
    drag.modifiers = HeldModifiers();
    effects.area_edits.push_back(drag);
  }
}

// R9: the grabbed divider's pane takes the width it had at the grab plus the
// pointer's move in units, held within the divider's range before it is
// rounded, so no move can overflow; a width the drag already gave is not sent
// again.
void Interaction::DragDivider(const ResolvedNode &node, double x, double scale,
                              Effects &effects) {
  if (!grab_) {
    return;
  }
  const double units = grab_->width + ((x - grab_->x) / scale);
  const double held = std::clamp(units, static_cast<double>(node.divider_min),
                                 static_cast<double>(node.divider_max));
  const int width = static_cast<int>(std::lround(held));
  if (width == grab_->last) {
    return;
  }
  grab_->last = width;
  effects.dividers.push_back({.node = node.id, .width = width});
}

Effects Interaction::Leave(const ResolvedFrame &frame, double y) {
  if (bar_press_) {
    return {};
  }
  Effects effects = BarOver(std::nullopt, frame, 0, y);
  const Effects hover = Hover(std::nullopt);
  effects.redraw = effects.redraw || hover.redraw ||
                   (pressed_over_ && Visual(frame, pressed_));
  pressed_over_ = false;
  return effects;
}

const ResolvedNode *Interaction::PressedBox(const ResolvedFrame &frame) const {
  const std::optional<NodeId> held = box_.Node();
  return held ? Find(frame, *held) : nullptr;
}

void Interaction::DragBox(const worker::Pointer &event,
                          const ResolvedFrame &frame, Effects &effects) {
  if (const ResolvedNode *box = PressedBox(frame)) {
    if (const auto drag = box_.Drag(*box, event)) {
      effects.box_pointers.push_back(*drag);
    }
  }
}

void Interaction::ReleaseBox(const worker::Pointer &event,
                             const ResolvedFrame &frame, Effects &effects) {
  if (const ResolvedNode *box = PressedBox(frame)) {
    if (const auto release = box_.Release(*box, event)) {
      effects.box_pointers.push_back(*release);
      effects.redraw = true;
    }
  }
}

// A press of any button: the band of a scroll bar takes a left one that begins
// where no press holds (R73), and nothing else of it; a press that begins
// outside every band keeps the pointer from them until its release. A box
// takes a press of any button that begins with none held.
Effects Interaction::PressAny(const worker::Pointer &event,
                              const ResolvedFrame &frame, double x, double y) {
  const worker::Button button = event.button;
  const bool first = held_ == 0;
  ++held_;
  if (bar_press_ || box_.Node()) {
    return {};
  }
  if (!outside_) {
    if (const std::optional<NodeId> band = BandAt(frame, x, y)) {
      return button == worker::Button::kLeft ? PressBar(*band, frame, x, y)
                                             : Effects{};
    }
    outside_ = first;
  }
  if (const ResolvedNode *box = PressBoxAt(frame, x, y)) {
    return PressBox(*box, event);
  }
  return button == worker::Button::kLeft ? Press(frame, x, y, event.time)
                                         : Effects{};
}

const ResolvedNode *Interaction::PressBoxAt(const ResolvedFrame &frame,
                                            double x, double y) {
  const std::optional<NodeId> hit = Hit(frame, x, y);
  const ResolvedNode *node = hit ? Find(frame, *hit) : nullptr;
  return node != nullptr && IsPressBox(*node) ? node : nullptr;
}

Effects Interaction::ForgetPresses(const ResolvedFrame &frame) {
  // A bar's drag or page ends where it is, so no place is given.
  Effects effects = bar_press_ ? ReleaseBar(*bar_press_, 0, 0) : Effects{};
  if (const auto cancel = box_.End()) {
    effects.box_pointers.push_back(*cancel);
    effects.redraw = true;
  }
  if (pressed_) {
    EndAreaPress(FindEnabled(frame, *pressed_), effects);
    pressed_.reset();
    effects.redraw = true;
  }
  effects.redraw = effects.redraw || !key_presses_.empty();
  key_presses_.clear();
  taken_.clear();
  grab_.reset();
  pressed_over_ = false;
  held_ = 0;
  outside_ = false;
  return effects;
}

// A press on a box moves no focus, and one the box doesn't take is unheard.
// Only a press that begins with no button held reaches it.
Effects Interaction::PressBox(const ResolvedNode &box,
                              const worker::Pointer &event) {
  Effects effects;
  const auto press = held_ == 1 ? box_.Press(box, event) : std::nullopt;
  if (press) {
    effects.box_pointers.push_back(*press);
    effects.redraw = true;
  }
  return effects;
}

Effects Interaction::ReleaseAny(const worker::Pointer &event,
                                const ResolvedFrame &frame, double x,
                                double y) {
  const worker::Button button = event.button;
  held_ = std::max(0, held_ - 1);
  const bool all_up = held_ == 0;
  const bool was_outside = outside_;
  outside_ = outside_ && !all_up;
  Effects effects;
  bool bar_ended = false;
  if (box_.Node()) {
    ReleaseBox(event, frame, effects);
  } else if (button == worker::Button::kLeft) {
    if (bar_press_) {
      effects = ReleaseBar(*bar_press_, x, y);
      bar_ended = true;
    } else {
      effects = Release(frame, x, y);
    }
  }
  if (all_up && !bar_press_ &&
      (bar_ended || (was_outside && BandAt(frame, x, y) != bar_over_))) {
    // The band that the pointer is over has it again.
    Merge(effects, Refresh(frame, x, y));
  }
  return effects;
}

protocol::app::TextPointer Interaction::TextPointerOf(
    const ResolvedNode &node, protocol::app::TextPointerKind kind,
    double x) const {
  constexpr double kMostPixels = 1e9;
  constexpr std::uint64_t kMicrosPerMilli = 1000;
  // The text's own left edge is where the pointer's x is counted from: it
  // lies left of the box by the field's scroll.
  const double in_text =
      std::clamp(x - node.text_origin.x, -kMostPixels, kMostPixels);
  protocol::app::TextPointer pointer;
  pointer.window = window_;
  pointer.node = node.id;
  pointer.kind = kind;
  pointer.x = static_cast<std::int32_t>(std::lround(in_text));
  pointer.count = 1;
  pointer.modifiers = HeldModifiers();
  pointer.time = event_time_ / kMicrosPerMilli;
  return pointer;
}

std::uint8_t Interaction::HeldModifiers() const {
  std::uint8_t held = 0;
  held |= Super() ? kSuperProtocolBit : 0;
  held |= Shift() ? kShiftProtocolBit : 0;
  held |= Alt() ? kAltProtocolBit : 0;
  held |= Control() ? kControlProtocolBit : 0;
  return held;
}

bool Interaction::Control() const {
  return (modifiers_ & (kControlLeftBit | kControlRightBit)) != 0;
}

bool Interaction::Super() const {
  return (modifiers_ & (kSuperLeftBit | kSuperRightBit)) != 0;
}

bool Interaction::Alt() const {
  return (modifiers_ & (kAltLeftBit | kAltRightBit)) != 0;
}

protocol::worker::CursorShape CursorOver(const ResolvedNode *node) {
  if (node == nullptr) {
    return worker::CursorShape::kArrow;
  }
  if (IsGrabbable(*node)) {
    return worker::CursorShape::kAcross;
  }
  if (node->kind == NodeKind::kField ||
      (node->kind == NodeKind::kTextArea && node->enabled)) {
    return worker::CursorShape::kText;
  }
  return node->link && node->enabled ? worker::CursorShape::kPointer
                                     : worker::CursorShape::kArrow;
}

bool Interaction::Shift() const {
  return (modifiers_ & (kShiftLeftBit | kShiftRightBit)) != 0;
}

void Interaction::TrackModifier(const KeyInput &key) {
  const std::uint8_t bit = ModifierBit(key.keysym);
  if (key.pressed) {
    modifiers_ |= bit;
  } else {
    modifiers_ &= static_cast<std::uint8_t>(~bit);
  }
}

Effects Interaction::PressKey(const KeyInput &key, const ResolvedFrame &frame) {
  Effects effects;
  if (focus_ && !StillFocusable(frame, *focus_)) {
    // A focus the frame no longer holds, before a commit has pruned it.
    focus_.reset();
    focus_is_field_ = false;
    focus_is_area_ = false;
  }
  if (key_presses_.contains(key.keysym)) {
    // The held key's repeat: the button is pressed already.
    effects.taken = true;
    return effects;
  }
  if (!GridKeys(key, frame) && !TabMovesFocus(key, frame, effects)) {
    PressFocused(key, frame, effects);
  }
  if (effects.taken) {
    taken_.insert(key.keysym);
  }
  return effects;
}

// The rules are the scene's, which the toolkit's grid acts on as well.
std::optional<GridKey> Interaction::GridKeyOf(const KeyInput &key) const {
  return GridKeyFor(key.keysym, key.text, Shift(),
                    Control() || Super() || Alt());
}

// The keys that end or leave an open edit (R20): Enter, Tab, Escape, and Up
// and Down, which a field of one line gives no other use.
std::optional<GridKey> Interaction::EditKeyOf(const KeyInput &key) const {
  return EditKeyFor(key.keysym, Shift(), Control() || Super() || Alt());
}

bool Interaction::GridKeys(const KeyInput &key,
                           const ResolvedFrame &frame) const {
  const ResolvedNode *focused = focus_ ? FindEnabled(frame, *focus_) : nullptr;
  if (focused == nullptr) {
    return false;
  }
  const bool grid = focused->kind == NodeKind::kGrid;
  if (!grid && !focused->grid_edit) {
    return false;
  }
  // A key the grid editor maps is the app's grid editor's: it is not taken
  // here, so it goes to the app with the focused node, and nothing else acts
  // on it (R16, R20).
  return (grid ? GridKeyOf(key) : EditKeyOf(key)).has_value();
}

bool Interaction::TabMovesFocus(const KeyInput &key, const ResolvedFrame &frame,
                                Effects &effects) {
  const bool tab =
      key.keysym == keysym::kTab || key.keysym == keysym::kIsoLeftTab;
  const bool back = key.keysym == keysym::kIsoLeftTab || Shift();
  // Tab is text in a text area (R5), Shift+Tab alone moves the focus.
  const ResolvedNode *focused = focus_ ? FindEnabled(frame, *focus_) : nullptr;
  const bool in_area =
      focused != nullptr && focused->kind == NodeKind::kTextArea;
  if (!tab || !NextFocusable(frame, std::nullopt) || (!back && in_area)) {
    return false;
  }
  MoveFocus(
      back ? PreviousFocusable(frame, focus_) : NextFocusable(frame, focus_),
      frame, effects);
  effects.taken = true;
  return true;
}

// A key pressed with a control focused: Space or Enter presses a button or
// flips a switch. Any other key, in a field or text area, is the toolkit's
// text input's: it edits, submits or leaves it.
void Interaction::PressFocused(const KeyInput &key, const ResolvedFrame &frame,
                               Effects &effects) {
  const ResolvedNode *focused = focus_ ? FindEnabled(frame, *focus_) : nullptr;
  if (focused == nullptr) {
    return;
  }
  if (SelectsRadioOption(key, *focused, frame, effects)) {
    effects.taken = true;
    return;
  }
  if (PressControl(key, *focused, effects)) {
    effects.taken = true;
  }
}

namespace {

// How far an arrow key moves a radio selection: 1 for Down and Right, -1 for
// Up and Left, else 0.
int RadioStep(std::uint32_t keysym) {
  if (keysym == keysym::kDown || keysym == keysym::kRight) {
    return 1;
  }
  return keysym == keysym::kUp || keysym == keysym::kLeft ? -1 : 0;
}

// The options of a radio option's group in the frame, in order: the radio
// choices among its siblings, by the rule the toolkit shares (R23).
std::vector<const ResolvedNode *> RadioGroupIn(const ResolvedFrame &frame,
                                               const ResolvedNode &option) {
  std::vector<const ResolvedNode *> siblings;
  std::vector<scene::Sibling> kinds;
  std::size_t index = 0;
  for (const ResolvedNode &node : frame.nodes) {
    if (node.id == 0 || node.parent != option.parent) {
      continue;
    }
    if (node.id == option.id) {
      index = siblings.size();
    }
    siblings.push_back(&node);
    kinds.push_back(
        {.kind = node.kind == NodeKind::kChoice ? scene::Kind::kChoice
                                                : scene::Kind::kBox,
         .shape = static_cast<scene::ChoiceShape>(node.choice_shape)});
  }
  std::vector<const ResolvedNode *> group;
  for (const std::size_t at : scene::RadioGroup(kinds, index)) {
    group.push_back(siblings.at(at));
  }
  return group;
}

// The enabled shown option `step` places after `option` in its group,
// wrapping round, or null when no other is.
const ResolvedNode *RadioOptionAfter(const ResolvedFrame &frame,
                                     const ResolvedNode &option, int step) {
  const std::vector<const ResolvedNode *> group = RadioGroupIn(frame, option);
  const auto self = std::ranges::find(group, &option);
  const auto count = static_cast<std::ptrdiff_t>(group.size());
  for (std::ptrdiff_t moved = 1; self != group.end() && moved < count;
       ++moved) {
    const std::ptrdiff_t at =
        ((self - group.begin()) + step * moved % count + count) % count;
    const ResolvedNode *candidate = group.at(static_cast<std::size_t>(at));
    if (candidate->enabled && !candidate->hidden) {
      return candidate;
    }
  }
  return nullptr;
}

}  // namespace

bool Interaction::SelectsRadioOption(const KeyInput &key,
                                     const ResolvedNode &focused,
                                     const ResolvedFrame &frame,
                                     Effects &effects) {
  const int step = RadioStep(key.keysym);
  if (step == 0 || focused.kind != NodeKind::kChoice ||
      focused.choice_shape != protocol::app::ChoiceShape::kRadio) {
    return false;
  }
  if (const ResolvedNode *option = RadioOptionAfter(frame, focused, step)) {
    MoveFocus(option->id, frame, effects);
    effects.flips.push_back(option->id);
  }
  return true;
}

bool Interaction::PressControl(const KeyInput &key, const ResolvedNode &node,
                               Effects &effects) {
  const bool space = key.keysym == keysym::kSpace;
  const bool presses = node.kind == NodeKind::kButton
                           ? space || IsEnter(key.keysym)
                           : Flips(node.kind) && space;
  if (!presses) {
    return false;
  }
  key_presses_[key.keysym] = node.id;
  if (node.kind == NodeKind::kButton) {
    effects.events.push_back({.window = window_,
                              .region = node.id,
                              .kind = RegionKind::kPressed,
                              .count = 0});
  }
  effects.redraw = true;
  return true;
}

Effects Interaction::ReleaseKey(const KeyInput &key,
                                const ResolvedFrame &frame) {
  Effects effects;
  effects.taken = taken_.erase(key.keysym) > 0;
  const auto held = key_presses_.find(key.keysym);
  if (held == key_presses_.end()) {
    return effects;
  }
  const NodeId node = held->second;
  key_presses_.erase(held);
  effects.redraw = true;
  const ResolvedNode *released = FindEnabled(frame, node);
  if (released != nullptr && Flips(released->kind)) {
    effects.flips.push_back(node);
  } else if (released != nullptr) {
    effects.events.push_back({.window = window_,
                              .region = node,
                              .kind = RegionKind::kReleased,
                              .count = 0});
    // A key has no input time: it is one click, and the next starts again.
    last_click_.reset();
    effects.events.push_back({.window = window_,
                              .region = node,
                              .kind = RegionKind::kClicked,
                              .count = 1,
                              .modifiers = HeldModifiers()});
  }
  return effects;
}

Effects Interaction::OnKey(const KeyInput &key, const ResolvedFrame &frame) {
  if (ModifierBit(key.keysym) != 0) {
    TrackModifier(key);
    return {};
  }
  return key.pressed ? PressKey(key, frame) : ReleaseKey(key, frame);
}

void Interaction::TakeFocusOnGaining(const ResolvedFrame &frame,
                                     Effects &effects) {
  if (!keyboard_ || frame.nodes.empty()) {
    return;
  }
  if (const std::optional<NodeId> asked = std::exchange(requested_, {})) {
    gained_ = true;
    effects = RequestFocus(*asked, frame);
    return;
  }
  if (gained_) {
    return;
  }
  gained_ = true;
  if (!focus_) {
    SetFocus(FirstField(frame), frame, effects);
    effects.redraw = focus_.has_value();
    effects.reveal = focus_;
  }
}

Effects Interaction::RequestFocus(NodeId node, const ResolvedFrame &frame) {
  Effects effects;
  if (!keyboard_ || frame.nodes.empty()) {
    requested_ = node;
    return effects;
  }
  requested_.reset();
  // Any enabled control that takes the focus (toolkit-showcase R4).
  if (FindEnabled(frame, node) != nullptr && StillFocusable(frame, node)) {
    MoveFocus(node, frame, effects);
  }
  return effects;
}

Effects Interaction::FocusNode(NodeId node, const ResolvedFrame &frame) {
  Effects effects;
  if (StillFocusable(frame, node)) {
    MoveFocus(node, frame, effects);
  }
  return effects;
}

Effects Interaction::ClearFocus(const ResolvedFrame &frame) {
  Effects effects;
  requested_.reset();
  gained_ = true;
  MoveFocus(std::nullopt, frame, effects);
  return effects;
}

Effects Interaction::MoveTo(NodeId node, const ResolvedFrame &frame) {
  Effects effects;
  MoveFocus(node, frame, effects);
  return effects;
}

Effects Interaction::OnFocus(bool focused, const ResolvedFrame &frame) {
  Effects effects;
  keyboard_ = focused;
  effects.redraw = focus_.has_value();
  if (focused) {
    TakeFocusOnGaining(frame, effects);
    effects.redraw = effects.redraw || focus_.has_value();
    return effects;
  }
  modifiers_ = 0;
  EndKeyPresses(frame, effects);
  taken_.clear();
  return effects;
}

Effects Interaction::OnFrame(const ResolvedFrame &frame) {
  Effects effects;
  TakeFocusOnGaining(frame, effects);
  return effects;
}

namespace {

// Forgets the node when the test says to; whether it did.
template <typename Test>
bool ForgetIf(std::optional<NodeId> &node, const Test &test) {
  if (!node || !test(*node)) {
    return false;
  }
  node.reset();
  return true;
}

}  // namespace

// A press whose box can take it no more ends in `cancel`.
void Interaction::EndLostBoxPress(
    const std::function<NodeState(NodeId)> &state,
    const std::function<std::uint8_t(NodeId)> &buttons, Effects &effects) {
  const std::optional<protocol::app::BoxPointer> &held = box_.Held();
  if (!held ||
      (state(held->node) == NodeState::kEnabled &&
       (!buttons || BoxPress::Takes(buttons(held->node), held->button)))) {
    return;
  }
  if (const auto cancel = box_.End()) {
    effects.box_pointers.push_back(*cancel);
    effects.redraw = true;
  }
}

Effects Interaction::Retain(
    const std::function<NodeState(NodeId)> &state,
    const std::function<std::uint8_t(NodeId)> &buttons) {
  Effects effects;
  EndLostBoxPress(state, buttons, effects);
  const auto gone = [&](NodeId node) {
    return state(node) == NodeState::kGone;
  };
  const auto unusable = [&](NodeId node) {
    return state(node) != NodeState::kEnabled;
  };
  ForgetIf(hovered_, gone);
  ForgetIf(bar_over_, gone);
  ForgetIf(thumb_hover_, gone);
  if (ForgetIf(bar_press_, gone)) {
    bar_drag_ = false;
    bar_horizontal_ = false;
  }
  // The toolkit reuses a removed node's id, which must not count as a second
  // click on the node that took it (R73).
  if (last_click_ && gone(last_click_->node)) {
    last_click_.reset();
  }
  if (ForgetIf(pressed_, unusable)) {
    pressed_over_ = false;
  }
  if (focus_ && unusable(*focus_)) {
    if (focus_is_field_ && state(*focus_) == NodeState::kDisabled) {
      effects.field_focus.push_back(
          {.node = *focus_, .focused = false, .area = focus_is_area_});
    }
    focus_.reset();
    focus_is_field_ = false;
    focus_is_area_ = false;
  }
  std::erase_if(key_presses_,
                [&](const auto &entry) { return unusable(entry.second); });
  return effects;
}

}  // namespace solibre::display
