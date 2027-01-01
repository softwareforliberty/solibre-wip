// Which button of a box's press is down, and the message each of its events
// gives the app.
#include "box_press.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

#include "drawing/geometry.h"
#include "frame.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene_tree.h"

namespace solibre::display {

namespace app = protocol::app;
namespace worker = protocol::worker;

namespace {

// The most a place may be from the box's corner, in 1/256 units: 1,048,576
// units (R7).
constexpr double kFarthest = 1048576.0 * kPointsPerUnit;

constexpr std::uint64_t kMicrosPerMilli = 1000;

// A length in 1/256 units, rounded, and held within the range of a place.
std::int32_t Held(double points) {
  return static_cast<std::int32_t>(
      std::lround(std::clamp(points, -kFarthest, kFarthest)));
}

// The box's name for a pointer button, none for a button it can't take.
std::optional<app::BoxButton> ButtonOf(worker::Button button) {
  switch (button) {
    case worker::Button::kLeft:
      return app::BoxButton::kLeft;
    case worker::Button::kRight:
      return app::BoxButton::kRight;
    case worker::Button::kMiddle:
      return app::BoxButton::kMiddle;
    case worker::Button::kNone:
      break;
  }
  return std::nullopt;
}

// The message of `event` over `box`, for the press `message` is of, its place
// from `corner`. The event and the corner are both measured from the window's
// content box, whatever the scale, and the box counts its scrolling.
app::BoxPointer At(app::BoxPointer message, const ResolvedNode &box,
                   PointF corner, app::BoxPointerKind kind,
                   const worker::Pointer &event) {
  message.node = box.id;
  message.kind = kind;
  message.x = Held(event.x - corner.x * kPointsPerUnit);
  message.y = Held(event.y - corner.y * kPointsPerUnit);
  message.width = Held(box.box.width * kPointsPerUnit);
  message.height = Held(box.box.height * kPointsPerUnit);
  message.modifiers = event.modifiers;
  message.time = event.time / kMicrosPerMilli;
  return message;
}

// Where the box is shown now.
PointF CornerOf(const ResolvedNode &box) {
  return {.x = box.box.x, .y = box.box.y};
}

}  // namespace

std::optional<app::BoxPointer> BoxPress::Press(const ResolvedNode &box,
                                               const worker::Pointer &event) {
  const std::optional<app::BoxButton> button = ButtonOf(event.button);
  if (held_ || !box.enabled || !button ||
      !Takes(box.pointer_buttons, *button)) {
    return std::nullopt;
  }
  divider_was_at_.reset();
  if (box.kind == protocol::app::NodeKind::kDivider) {
    divider_was_at_ = CornerOf(box);
  }
  held_ = At({.window = window_, .button = *button}, box, CornerOf(box),
             app::BoxPointerKind::kPress, event);
  return held_;
}

std::optional<app::BoxPointer> BoxPress::Drag(const ResolvedNode &box,
                                              const worker::Pointer &event) {
  if (!held_) {
    return std::nullopt;
  }
  held_ = At(*held_, box, divider_was_at_.value_or(CornerOf(box)),
             app::BoxPointerKind::kDrag, event);
  return held_;
}

std::optional<app::BoxPointer> BoxPress::Release(const ResolvedNode &box,
                                                 const worker::Pointer &event) {
  if (!held_ || ButtonOf(event.button) != held_->button) {
    return std::nullopt;
  }
  const app::BoxPointer released =
      At(*held_, box, divider_was_at_.value_or(CornerOf(box)),
         app::BoxPointerKind::kRelease, event);
  held_.reset();
  return released;
}

std::optional<app::BoxPointer> BoxPress::End() {
  std::optional<app::BoxPointer> cancel = std::exchange(held_, std::nullopt);
  if (cancel) {
    cancel->kind = app::BoxPointerKind::kCancel;
  }
  return cancel;
}

// Left 1, right 2 and middle 4 are in the buttons' order.
bool BoxPress::Takes(std::uint8_t buttons, app::BoxButton button) {
  return (buttons & (1U << static_cast<unsigned>(button))) != 0;
}

std::optional<NodeId> BoxPress::Node() const {
  return held_ ? std::optional<NodeId>(held_->node) : std::nullopt;
}

}  // namespace solibre::display
