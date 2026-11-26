#include "interaction.h"

#include <algorithm>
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

// The Field keys table's key a keysym is, with Control held or not.
std::optional<FieldKey> FieldKeyOf(std::uint32_t keysym, bool control) {
  switch (keysym) {
    case keysym::kLeft:
      return control ? FieldKey::kWordLeft : FieldKey::kLeft;
    case keysym::kRight:
      return control ? FieldKey::kWordRight : FieldKey::kRight;
    case keysym::kHome:
      return FieldKey::kHome;
    case keysym::kEnd:
      return FieldKey::kEnd;
    case keysym::kBackSpace:
      return control ? FieldKey::kWordBackspace : FieldKey::kBackspace;
    case keysym::kDelete:
      return control ? FieldKey::kWordDelete : FieldKey::kDelete;
    case keysym::kLowerA:
    case keysym::kUpperA:
      return control ? std::optional(FieldKey::kSelectAll) : std::nullopt;
    default:
      return std::nullopt;
  }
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
      effects.events.push_back({window_, node, RegionKind::kReleased});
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
}

Effects Interaction::Press(const ResolvedFrame &frame, double x, double y) {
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
    effects.events.push_back({window_, *hit, RegionKind::kPressed});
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
  effects.events.push_back({window_, id, RegionKind::kReleased});
  if (Holds(node->visible, x, y)) {
    effects.events.push_back({window_, id, RegionKind::kClicked});
  }
  return effects;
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
  switch (event.kind) {
    case worker::PointerKind::kEnter:
    case worker::PointerKind::kMotion: {
      Effects effects = Hover(Hit(frame, x, y));
      if (pressed_) {
        const ResolvedNode *node = Find(frame, *pressed_);
        const bool over = node != nullptr && Holds(node->visible, x, y);
        effects.redraw = effects.redraw ||
                         (over != pressed_over_ && Visual(frame, pressed_));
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
    case worker::PointerKind::kLeave: {
      Effects effects = Hover(std::nullopt);
      effects.redraw =
          effects.redraw || (pressed_over_ && Visual(frame, pressed_));
      pressed_over_ = false;
      return effects;
    }
    case worker::PointerKind::kPress:
      return event.button == worker::Button::kLeft ? Press(frame, x, y)
                                                   : Effects{};
    case worker::PointerKind::kRelease:
      return event.button == worker::Button::kLeft ? Release(frame, x, y)
                                                   : Effects{};
  }
  return {};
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
    taken_.insert(key.keysym);
    return effects;
  }
  const ResolvedNode *focused = focus_ ? FindEnabled(frame, *focus_) : nullptr;
  if (focused == nullptr) {
    return effects;
  }
  if (focused->kind == NodeKind::kButton &&
      (key.keysym == keysym::kSpace || IsEnter(key.keysym))) {
    key_presses_[key.keysym] = focused->id;
    effects.events.push_back({window_, focused->id, RegionKind::kPressed});
    effects.redraw = true;
  } else if (focused->kind == NodeKind::kField && IsEnter(key.keysym)) {
    effects.submitted.push_back({window_, focused->id});
  } else if (focused->kind == NodeKind::kField) {
    const std::optional<FieldEdit> edit = EditOf(key, focused->id);
    if (!edit) {
      return effects;
    }
    effects.edits.push_back(*edit);
  } else {
    return effects;
  }
  effects.taken = true;
  taken_.insert(key.keysym);
  return effects;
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
    effects.events.push_back({window_, node, RegionKind::kReleased});
    effects.events.push_back({window_, node, RegionKind::kClicked});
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

void Interaction::Retain(const std::function<NodeState(NodeId)> &state) {
  const auto is = [&](std::optional<NodeId> node, NodeState wanted) {
    return node && state(*node) == wanted;
  };
  if (is(hovered_, NodeState::kGone)) {
    hovered_.reset();
  }
  const auto unusable = [&](NodeId node) {
    return state(node) != NodeState::kEnabled;
  };
  if (pressed_ && unusable(*pressed_)) {
    pressed_.reset();
    pressed_over_ = false;
  }
  if (focus_ && unusable(*focus_)) {
    focus_.reset();
  }
  std::erase_if(key_presses_,
                [&](const auto &entry) { return unusable(entry.second); });
}

}  // namespace solibre::display
