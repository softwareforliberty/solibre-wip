#include "interaction.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "drawing/geometry.h"
#include "focus.h"
#include "frame.h"
#include "grid_editor.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/field_editor.h"
#include "scene/keysyms.h"
#include "scene/rules.h"
#include "scene/text_keys.h"
#include "scene_tree.h"
#include "tokens.h"

namespace solibre::display {
namespace {

using protocol::app::NodeKind;
using protocol::app::RegionKind;
namespace worker = protocol::worker;

// Whether the kind flips by the worker alone: a press that ends on it is a
// flip, not a click.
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

bool Takes(const ResolvedNode &node) {
  return !node.hidden &&
         (node.kind == NodeKind::kRegion || node.kind == NodeKind::kButton ||
          IsGrabbable(node) || node.kind == NodeKind::kField ||
          node.kind == NodeKind::kTextArea || Flips(node.kind) ||
          node.kind == NodeKind::kGrid || node.label_for >= 0);
}

// Whether a node is a field the toolkit edits: not a grid's bar or open edit,
// which the worker's editor still edits.
bool IsPlainField(const ResolvedNode &node) {
  return node.kind == NodeKind::kField && !node.grid_edit && !node.grid_bar;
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
constexpr std::uint8_t kShiftProtocolBit = 2;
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
  return (!node.band.Empty() && Holds(node.band, x, y)) ||
         (!node.band_x.Empty() && Holds(node.band_x, x, y));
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
    if (node.overlay_root == static_cast<std::int64_t>(node.id) &&
        !node.hidden && Holds(node.visible, x, y)) {
      return node.id;
    }
  }
  return std::nullopt;
}

// Whether a press under the overlay, if there is one, can reach the node: only
// what the overlay is or holds can.
bool Reaches(const std::optional<NodeId> &overlay, const ResolvedNode &node) {
  return !overlay || node.overlay_root == static_cast<std::int64_t>(*overlay);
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
  if (band != bar_over_) {
    if (bar_over_) {
      effects.bars.push_back({BarCall::Kind::kLeave, *bar_over_, y});
    }
    if (band) {
      effects.bars.push_back({BarCall::Kind::kOver, *band, y});
    }
    bar_over_ = band;
  }
  const ResolvedNode *node = band ? Find(frame, *band) : nullptr;
  const std::optional<NodeId> thumb =
      node != nullptr &&
              (Holds(node->thumb, x, y) || Holds(node->thumb_x, x, y))
          ? band
          : std::nullopt;
  effects.redraw = thumb != thumb_hover_;
  thumb_hover_ = thumb;
  return effects;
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
  bar_horizontal_ = node != nullptr && !Holds(node->band, x, y);
  bar_drag_ = node != nullptr &&
              Holds(bar_horizontal_ ? node->thumb_x : node->thumb, x, y);
  bar_press_ = band;
  thumb_hover_.reset();
  effects.bars.push_back(
      {bar_drag_ ? BarCall::Kind::kDragBegin : BarCall::Kind::kPageBegin, band,
       y, x, bar_horizontal_});
  static_cast<void>(Hover(std::nullopt));
  effects.redraw = true;
  return effects;
}

// The release of the left button that holds a scroll bar.
Effects Interaction::ReleaseBar(NodeId node, double x, double y) {
  Effects effects;
  effects.bars.push_back(
      {bar_drag_ ? BarCall::Kind::kDragEnd : BarCall::Kind::kPageEnd, node, y,
       x, bar_horizontal_});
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
  states.pressed = (pressed_ == node && pressed_over_) || key_pressed;
  states.hover = hovered_ == node && (!pressed_ || pressed_ == node);
  states.focus = keyboard_ && focus_ == node;
  return states;
}

void Interaction::EndKeyPresses(const ResolvedFrame &frame, Effects &effects) {
  for (const auto &[key, node] : key_presses_) {
    const ResolvedNode *held = FindEnabled(frame, node);
    if (held != nullptr && !Flips(held->kind)) {
      effects.events.push_back({window_, node, RegionKind::kReleased, 0});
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
    effects.field_focus.push_back({*focus_, false});
  }
  focus_ = to;
  focus_is_field_ = false;
  if (!to) {
    return;
  }
  const ResolvedNode *control = FindEnabled(frame, *to);
  focus_is_field_ = control != nullptr && control->kind == NodeKind::kField;
  if (focus_is_field_) {
    effects.field_focus.push_back({*to, true});
  }
}

namespace {

// The call a press on the node makes of a grid's editor, if it is on the grid,
// its bar with no edit open, or an open edit's field.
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
  return node.grid_bar ? std::optional(GridInput::Kind::kBarPress)
                       : std::nullopt;
}

}  // namespace

// A press on a grid, its bar with no edit open, or an open edit's field: the
// editor decides, and moves the focus by its effects (R20, R34). Whether the
// node is one of them.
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
  input.count = *kind == GridInput::Kind::kPress ? CountClick(node.id) : 1;
  effects.grid_inputs.push_back(std::move(input));
  if (*kind == GridInput::Kind::kFieldPress) {
    // The press places the caret of the open edit's field.
    FieldEdit edit;
    edit.kind = FieldEdit::Kind::kPress;
    edit.node = node.id;
    edit.shift = Shift();
    edit.x = x;
    effects.edits.push_back(edit);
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
    grab_ = DividerGrab{x, node->divider_width, node->divider_width};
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
    edit.shift = Shift();
    edit.x = x;
    edit.y = y;
    edit.time = time;
    effects.area_edits.push_back(edit);
  }
  if (SendsEvents(*node)) {
    effects.events.push_back({window_, *hit, RegionKind::kPressed, 0});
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
  effects.events.push_back({window_, id, RegionKind::kReleased, 0});
  if (Holds(node->visible, x, y)) {
    effects.events.push_back(
        {window_, id, RegionKind::kClicked, CountClick(id), HeldModifiers()});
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
  last_click_ = LastClick{node, press_time_, count};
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
    pointer_ = PointF{x, y};
  }
  switch (event.kind) {
    case worker::PointerKind::kEnter:
    case worker::PointerKind::kMotion:
      return Motion(frame, x, y);
    case worker::PointerKind::kLeave:
      return Leave(frame, y);
    case worker::PointerKind::kPress:
      return PressAny(event, frame, x, y);
    case worker::PointerKind::kRelease:
      return ReleaseAny(event.button, frame, x, y);
  }
  return {};
}

Effects Interaction::Motion(const ResolvedFrame &frame, double x, double y) {
  if (bar_press_) {
    // A press on the bar has the pointer wherever it goes (R74, R75).
    Effects effects;
    effects.bars.push_back(
        {bar_drag_ ? BarCall::Kind::kDragTo : BarCall::Kind::kPageTo,
         *bar_press_, y, x, bar_horizontal_});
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

// The drag of a pressed field or text area: a plain field's is the toolkit's
// to make, a grid's field and an area's are the worker's.
void Interaction::DragText(const ResolvedNode &node, double x, double y,
                           Effects &effects) const {
  if (IsPlainField(node)) {
    effects.text_pointers.push_back(
        TextPointerOf(node, protocol::app::TextPointerKind::kDrag, x));
  } else if (node.kind == NodeKind::kField) {
    FieldEdit drag;
    drag.kind = FieldEdit::Kind::kDrag;
    drag.node = node.id;
    drag.x = x;
    effects.edits.push_back(drag);
  } else if (node.kind == NodeKind::kTextArea) {
    AreaEdit drag;
    drag.kind = AreaEdit::Kind::kDrag;
    drag.node = node.id;
    drag.x = x;
    drag.y = y;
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
  effects.dividers.push_back({node.id, width});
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

// A press of any button: the band of a scroll bar takes a left one that begins
// where no press holds (R73), and nothing else of it; a press that begins
// outside every band keeps the pointer from them until its release.
Effects Interaction::PressAny(const worker::Pointer &event,
                              const ResolvedFrame &frame, double x, double y) {
  const worker::Button button = event.button;
  const bool first = held_ == 0;
  ++held_;
  if (bar_press_) {
    return {};
  }
  if (!outside_) {
    if (const std::optional<NodeId> band = BandAt(frame, x, y)) {
      return button == worker::Button::kLeft ? PressBar(*band, frame, x, y)
                                             : Effects{};
    }
    outside_ = first;
  }
  return button == worker::Button::kLeft ? Press(frame, x, y, event.time)
                                         : Effects{};
}

Effects Interaction::ReleaseAny(worker::Button button,
                                const ResolvedFrame &frame, double x,
                                double y) {
  held_ = std::max(0, held_ - 1);
  const bool all_up = held_ == 0;
  const bool was_outside = outside_;
  outside_ = outside_ && !all_up;
  Effects effects;
  bool bar_ended = false;
  if (button == worker::Button::kLeft) {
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

std::optional<FieldEdit> Interaction::EditOf(const KeyInput &key,
                                             NodeId field) const {
  const Modifiers held{Shift(), Control(), Super(), Alt()};
  if (const std::optional<TextCommand> command =
          TextCommandOf(key.keysym, held, TextTarget::kField)) {
    FieldEdit edit;
    edit.kind = FieldEdit::Kind::kKey;
    edit.node = field;
    edit.key = *command;
    edit.shift = Shift();
    return edit;
  }
  if (!Control() && !Super() && !Alt() && IsPrintable(key.text)) {
    FieldEdit edit;
    edit.kind = FieldEdit::Kind::kInsert;
    edit.node = field;
    edit.text = std::string(key.text);
    return edit;
  }
  return std::nullopt;
}

std::optional<AreaEdit> Interaction::AreaEditOf(const KeyInput &key,
                                                NodeId area) const {
  const Modifiers held{Shift(), Control(), Super(), Alt()};
  AreaEdit edit;
  edit.node = area;
  if (const std::optional<TextCommand> command =
          TextCommandOf(key.keysym, held, TextTarget::kArea)) {
    edit.kind = AreaEdit::Kind::kKey;
    edit.key = *command;
    edit.shift = Shift();
    return edit;
  }
  if (Control() || Super() || Alt()) {
    return std::nullopt;
  }
  edit.kind = AreaEdit::Kind::kInsert;
  if (IsEnter(key.keysym)) {
    edit.text = "\n";
  } else if (key.keysym == keysym::kTab) {
    edit.text = "\t";
  } else if (IsPrintable(key.text)) {
    edit.text = std::string(key.text);
  } else {
    return std::nullopt;
  }
  return edit;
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
  }
  if (key_presses_.contains(key.keysym)) {
    // The held key's repeat: the button is pressed already.
    effects.taken = true;
    return effects;
  }
  if (!GridKeys(key, frame, effects) && !TabMovesFocus(key, frame, effects)) {
    PressFocused(key, frame, effects);
  }
  if (effects.taken) {
    taken_.insert(key.keysym);
  }
  return effects;
}

namespace {

struct KeyAndGridKey {
  std::uint32_t keysym;
  GridKey key;
};

// The keys of a focused grid that have no modifier but Shift.
constexpr std::array<KeyAndGridKey, 4> kArrows{{
    {keysym::kLeft, GridKey::kLeft},
    {keysym::kRight, GridKey::kRight},
    {keysym::kUp, GridKey::kUp},
    {keysym::kDown, GridKey::kDown},
}};
constexpr std::array<KeyAndGridKey, 4> kEditing{{
    {keysym::kBackSpace, GridKey::kBackSpace},
    {keysym::kDelete, GridKey::kDelete},
    {keysym::kF2, GridKey::kF2},
    {keysym::kEscape, GridKey::kEscape},
}};

template <std::size_t Size>
std::optional<GridKey> Lookup(const std::array<KeyAndGridKey, Size> &table,
                              std::uint32_t keysym) {
  const auto *found = std::ranges::find(table, keysym, &KeyAndGridKey::keysym);
  return found == table.end() ? std::nullopt : std::optional(found->key);
}

// Tab and Enter, with or without Shift (ISO_Left_Tab is Shift+Tab).
std::optional<GridKey> TabOrEnterKey(std::uint32_t keysym, bool shift) {
  if (keysym == keysym::kIsoLeftTab) {
    return GridKey::kShiftTab;
  }
  if (keysym == keysym::kTab) {
    return shift ? GridKey::kShiftTab : GridKey::kTab;
  }
  if (IsEnter(keysym)) {
    return shift ? GridKey::kShiftEnter : GridKey::kEnter;
  }
  return std::nullopt;
}

}  // namespace

std::optional<GridKey> Interaction::GridKeyOf(const KeyInput &key) const {
  if (Control() || Super() || Alt()) {
    return std::nullopt;
  }
  // Shift with an arrow selects, which a grid does not (R16).
  if (const auto arrow = Lookup(kArrows, key.keysym)) {
    return Shift() ? std::nullopt : arrow;
  }
  if (const auto editing = Lookup(kEditing, key.keysym)) {
    return editing;
  }
  if (const std::optional<GridKey> edit = EditKeyOf(key)) {
    return edit;
  }
  return IsPrintable(key.text) ? std::optional(GridKey::kText) : std::nullopt;
}

// The keys that end or leave an open edit (R20): Enter, Tab, Escape, and Up
// and Down, which a field of one line gives no other use.
std::optional<GridKey> Interaction::EditKeyOf(const KeyInput &key) const {
  if (Control() || Super() || Alt()) {
    return std::nullopt;
  }
  if (const auto leaving = TabOrEnterKey(key.keysym, Shift())) {
    return leaving;
  }
  if (Shift()) {
    return std::nullopt;
  }
  if (key.keysym == keysym::kEscape) {
    return GridKey::kEscape;
  }
  const auto vertical = Lookup(kArrows, key.keysym);
  return vertical == GridKey::kUp || vertical == GridKey::kDown ? vertical
                                                                : std::nullopt;
}

bool Interaction::GridKeys(const KeyInput &key, const ResolvedFrame &frame,
                           Effects &effects) const {
  const ResolvedNode *focused = focus_ ? FindEnabled(frame, *focus_) : nullptr;
  if (focused == nullptr) {
    return false;
  }
  const bool grid = focused->kind == NodeKind::kGrid;
  if (!grid && !focused->grid_edit) {
    return false;
  }
  const std::optional<GridKey> grid_key =
      grid ? GridKeyOf(key) : EditKeyOf(key);
  if (!grid_key) {
    return false;
  }
  GridInput input;
  input.kind = grid ? GridInput::Kind::kKey : GridInput::Kind::kEditKey;
  input.node = focused->id;
  input.key = *grid_key;
  input.text = grid && *grid_key == GridKey::kText ? std::string(key.text)
                                                   : std::string();
  effects.grid_inputs.push_back(std::move(input));
  effects.taken = true;
  return true;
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

// A key pressed with a control focused: Space or Enter presses a button,
// Enter submits a field, and any other key of the Text keys table edits it.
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
  if (!PressControl(key, *focused, effects)) {
    if (IsPlainField(*focused)) {
      // The toolkit's text input hears the key: it edits, submits or leaves it.
      return;
    }
    if (focused->kind == NodeKind::kField && IsEnter(key.keysym)) {
      effects.submitted.push_back({window_, focused->id});
    } else if (!EditFocused(key, *focused, effects)) {
      return;
    }
  }
  effects.taken = true;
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
    kinds.push_back({node.kind == NodeKind::kChoice ? scene::Kind::kChoice
                                                    : scene::Kind::kBox,
                     static_cast<scene::ChoiceShape>(node.choice_shape)});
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
    effects.events.push_back({window_, node.id, RegionKind::kPressed, 0});
  }
  effects.redraw = true;
  return true;
}

bool Interaction::EditFocused(const KeyInput &key, const ResolvedNode &node,
                              Effects &effects) const {
  if (IsPlainField(node)) {
    return false;
  }
  if (node.kind == NodeKind::kField) {
    const std::optional<FieldEdit> edit = EditOf(key, node.id);
    if (edit) {
      effects.edits.push_back(*edit);
    }
    return edit.has_value();
  }
  if (node.kind == NodeKind::kTextArea) {
    const std::optional<AreaEdit> edit = AreaEditOf(key, node.id);
    if (edit) {
      effects.area_edits.push_back(*edit);
    }
    return edit.has_value();
  }
  return false;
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
    effects.events.push_back({window_, node, RegionKind::kReleased, 0});
    // A key has no input time: it is one click, and the next starts again.
    last_click_.reset();
    effects.events.push_back(
        {window_, node, RegionKind::kClicked, 1, HeldModifiers()});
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

Effects Interaction::Retain(const std::function<NodeState(NodeId)> &state) {
  Effects effects;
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
      effects.field_focus.push_back({*focus_, false});
    }
    focus_.reset();
    focus_is_field_ = false;
  }
  std::erase_if(key_presses_,
                [&](const auto &entry) { return unusable(entry.second); });
  return effects;
}

bool IsModifierKey(std::uint32_t keysym) { return ModifierBit(keysym) != 0; }

}  // namespace solibre::display
