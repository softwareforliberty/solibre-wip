#include "interaction.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <ranges>
#include <string>
#include <vector>

#include "drawing/geometry.h"
#include "field_editor.h"
#include "focus.h"
#include "frame.h"
#include "keysyms.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene_tree.h"
#include "tokens.h"

namespace solibre::display {
namespace {

using protocol::app::NodeKind;
using protocol::app::RegionKind;
namespace worker = protocol::worker;

// Whether the point, in device pixels, is in the rectangle's half-open box.
bool Holds(const PixelRect &rect, double x, double y) {
  return x >= rect.x && x < rect.Right() && y >= rect.y && y < rect.Bottom();
}

bool Takes(const ResolvedNode &node) {
  return node.kind == NodeKind::kRegion || node.kind == NodeKind::kButton ||
         node.kind == NodeKind::kField;
}

// Whether a node sends region events: a field takes the press and sends none.
bool SendsEvents(const ResolvedNode &node) {
  return node.kind == NodeKind::kRegion || node.kind == NodeKind::kButton;
}

constexpr std::uint8_t kShiftLeftBit = 1;
constexpr std::uint8_t kShiftRightBit = 2;
constexpr std::uint8_t kControlLeftBit = 4;
constexpr std::uint8_t kControlRightBit = 8;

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
    default:
      return 0;
  }
}

// One row of the Field keys table: the key a keysym is, with Control held or
// not.
struct FieldKeyRow {
  std::uint32_t keysym;
  std::optional<FieldKey> plain;
  std::optional<FieldKey> control;
};

constexpr std::array<FieldKeyRow, 8> kFieldKeys{{
    {keysym::kLeft, FieldKey::kLeft, FieldKey::kWordLeft},
    {keysym::kRight, FieldKey::kRight, FieldKey::kWordRight},
    {keysym::kHome, FieldKey::kHome, FieldKey::kHome},
    {keysym::kEnd, FieldKey::kEnd, FieldKey::kEnd},
    {keysym::kBackSpace, FieldKey::kBackspace, FieldKey::kWordBackspace},
    {keysym::kDelete, FieldKey::kDelete, FieldKey::kWordDelete},
    {keysym::kLowerA, std::nullopt, FieldKey::kSelectAll},
    {keysym::kUpperA, std::nullopt, FieldKey::kSelectAll},
}};

// The Field keys table's key a keysym is, with Control held or not.
std::optional<FieldKey> FieldKeyOf(std::uint32_t keysym, bool control) {
  const auto *const row =
      std::ranges::find(kFieldKeys, keysym, &FieldKeyRow::keysym);
  if (row == kFieldKeys.end()) {
    return std::nullopt;
  }
  return control ? row->control : row->plain;
}

bool IsEnter(std::uint32_t keysym) {
  return keysym == keysym::kReturn || keysym == keysym::kKeypadEnter;
}

const ResolvedNode *Find(const ResolvedFrame &frame, NodeId id);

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

}  // namespace

std::optional<NodeId> Interaction::Hit(const ResolvedFrame &frame, double x,
                                       double y) {
  for (const ResolvedNode &node : std::views::reverse(frame.nodes)) {
    if (Takes(node) && Holds(node.visible, x, y)) {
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
    if ((node.kind == NodeKind::kScroll || node.kind == NodeKind::kList) &&
        node.id != band && Holds(node.visible, pointer_->x, pointer_->y)) {
      targets.push_back(node.id);
    }
  }
  return targets;
}

std::optional<NodeId> Interaction::BandAt(const ResolvedFrame &frame, double x,
                                          double y) {
  for (const ResolvedNode &node : std::views::reverse(frame.nodes)) {
    if (!node.band.Empty() && Holds(node.band, x, y)) {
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
      node != nullptr && Holds(node->thumb, x, y) ? band : std::nullopt;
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
  bar_drag_ = node != nullptr && Holds(node->thumb, x, y);
  bar_press_ = band;
  thumb_hover_.reset();
  effects.bars.push_back(
      {bar_drag_ ? BarCall::Kind::kDragBegin : BarCall::Kind::kPageBegin, band,
       y});
  static_cast<void>(Hover(std::nullopt));
  effects.redraw = true;
  return effects;
}

// The release of the left button that holds a scroll bar.
Effects Interaction::ReleaseBar(NodeId node, double y) {
  Effects effects;
  effects.bars.push_back(
      {bar_drag_ ? BarCall::Kind::kDragEnd : BarCall::Kind::kPageEnd, node, y});
  effects.redraw = true;
  bar_press_.reset();
  bar_drag_ = false;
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
    if (FindEnabled(frame, node) != nullptr) {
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
  focus_ = to;
  effects.redraw = true;
  effects.reveal = to;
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
  if (node->kind == NodeKind::kField) {
    MoveFocus(hit, frame, effects);
    FieldEdit edit;
    edit.kind = FieldEdit::Kind::kPress;
    edit.node = *hit;
    edit.shift = Shift();
    edit.x = x;
    effects.edits.push_back(edit);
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
  pressed_over_ = false;
  effects.redraw = Visual(frame, id);
  const ResolvedNode *node = FindEnabled(frame, id);
  if (node == nullptr || !SendsEvents(*node)) {
    return effects;
  }
  effects.events.push_back({window_, id, RegionKind::kReleased, 0});
  if (Holds(node->visible, x, y)) {
    effects.events.push_back(
        {window_, id, RegionKind::kClicked, CountClick(id)});
  }
  return effects;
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
         *bar_press_, y});
    return effects;
  }
  Effects effects = Refresh(frame, x, y);
  if (pressed_) {
    const ResolvedNode *node = Find(frame, *pressed_);
    const bool over = node != nullptr && Holds(node->visible, x, y);
    effects.redraw =
        effects.redraw || (over != pressed_over_ && Visual(frame, pressed_));
    pressed_over_ = over;
    if (node != nullptr && node->kind == NodeKind::kField) {
      FieldEdit drag;
      drag.kind = FieldEdit::Kind::kDrag;
      drag.node = node->id;
      drag.x = x;
      effects.edits.push_back(drag);
    }
  }
  return effects;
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
      effects = ReleaseBar(*bar_press_, y);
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

bool Interaction::Control() const {
  return (modifiers_ & (kControlLeftBit | kControlRightBit)) != 0;
}

std::optional<FieldEdit> Interaction::EditOf(const KeyInput &key,
                                             NodeId field) const {
  if (const std::optional<FieldKey> field_key =
          FieldKeyOf(key.keysym, Control())) {
    FieldEdit edit;
    edit.kind = FieldEdit::Kind::kKey;
    edit.node = field;
    edit.key = *field_key;
    edit.shift = Shift();
    return edit;
  }
  if (!Control() && IsPrintable(key.text)) {
    FieldEdit edit;
    edit.kind = FieldEdit::Kind::kInsert;
    edit.node = field;
    edit.text = std::string(key.text);
    return edit;
  }
  return std::nullopt;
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
  }
  if (key_presses_.contains(key.keysym)) {
    // The held key's repeat: the button is pressed already.
    effects.taken = true;
    return effects;
  }
  const bool tab =
      key.keysym == keysym::kTab || key.keysym == keysym::kIsoLeftTab;
  if (tab && NextFocusable(frame, std::nullopt)) {
    const bool back = key.keysym == keysym::kIsoLeftTab || Shift();
    MoveFocus(
        back ? PreviousFocusable(frame, focus_) : NextFocusable(frame, focus_),
        frame, effects);
    effects.taken = true;
  } else {
    PressFocused(key, frame, effects);
  }
  if (effects.taken) {
    taken_.insert(key.keysym);
  }
  return effects;
}

// A key pressed with a control focused: Space or Enter presses a button,
// Enter submits a field, and any other key of the Field keys table edits it.
void Interaction::PressFocused(const KeyInput &key, const ResolvedFrame &frame,
                               Effects &effects) {
  const ResolvedNode *focused = focus_ ? FindEnabled(frame, *focus_) : nullptr;
  if (focused == nullptr) {
    return;
  }
  if (focused->kind == NodeKind::kButton &&
      (key.keysym == keysym::kSpace || IsEnter(key.keysym))) {
    key_presses_[key.keysym] = focused->id;
    effects.events.push_back({window_, focused->id, RegionKind::kPressed, 0});
    effects.redraw = true;
  } else if (focused->kind == NodeKind::kField && IsEnter(key.keysym)) {
    effects.submitted.push_back({window_, focused->id});
  } else if (focused->kind == NodeKind::kField) {
    const std::optional<FieldEdit> edit = EditOf(key, focused->id);
    if (!edit) {
      return;
    }
    effects.edits.push_back(*edit);
  } else {
    return;
  }
  effects.taken = true;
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
  if (FindEnabled(frame, node) != nullptr) {
    effects.events.push_back({window_, node, RegionKind::kReleased, 0});
    // A key has no input time: it is one click, and the next starts again.
    last_click_.reset();
    effects.events.push_back({window_, node, RegionKind::kClicked, 1});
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

void Interaction::TakeFirstField(const ResolvedFrame &frame, Effects &effects) {
  if (!keyboard_ || gained_ || frame.nodes.empty()) {
    return;
  }
  gained_ = true;
  if (!focus_) {
    focus_ = FirstField(frame);
    effects.redraw = focus_.has_value();
    effects.reveal = focus_;
  }
}

Effects Interaction::OnFocus(bool focused, const ResolvedFrame &frame) {
  Effects effects;
  keyboard_ = focused;
  effects.redraw = focus_.has_value();
  if (focused) {
    TakeFirstField(frame, effects);
    return effects;
  }
  modifiers_ = 0;
  EndKeyPresses(frame, effects);
  taken_.clear();
  return effects;
}

Effects Interaction::OnFrame(const ResolvedFrame &frame) {
  Effects effects;
  TakeFirstField(frame, effects);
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

void Interaction::Retain(const std::function<NodeState(NodeId)> &state) {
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
  }
  // The toolkit reuses a removed node's id, which must not count as a second
  // click on the node that took it (R73).
  if (last_click_ && gone(last_click_->node)) {
    last_click_.reset();
  }
  if (ForgetIf(pressed_, unusable)) {
    pressed_over_ = false;
  }
  ForgetIf(focus_, unusable);
  std::erase_if(key_presses_,
                [&](const auto &entry) { return unusable(entry.second); });
}

}  // namespace solibre::display
