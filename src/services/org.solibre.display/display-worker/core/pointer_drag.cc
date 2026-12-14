#include "pointer_drag.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene_tree.h"

namespace solibre::display {
namespace {

namespace app = protocol::app;
namespace worker = protocol::worker;

// The most a place is sent as, in units: a place is never nearer the limit of
// an `i32` than this.
constexpr double kMostUnits = 1048576;

// A place in units, floored and held to what the message carries.
int Place(double units) {
  return static_cast<int>(
      std::floor(std::clamp(units, -kMostUnits, kMostUnits)));
}

std::optional<app::PointerButton> ButtonOf(worker::Button button) {
  switch (button) {
    case worker::Button::kLeft:
      return app::PointerButton::kLeft;
    case worker::Button::kRight:
      return app::PointerButton::kRight;
    default:
      return std::nullopt;
  }
}

}  // namespace

app::Pointer PointerDrag::Make(NodeId region, app::PointerKind kind, double x,
                               double y, bool shift) const {
  return app::Pointer{window_,  region,   kind, button_,
                      Place(x), Place(y), shift};
}

std::optional<app::Pointer> PointerDrag::Press(NodeId region,
                                               worker::Button button, double x,
                                               double y, bool shift) {
  const std::optional<app::PointerButton> pressed = ButtonOf(button);
  if (region_ || !pressed) {
    return std::nullopt;
  }
  region_ = region;
  button_ = *pressed;
  return Make(region, app::PointerKind::kPress, x, y, shift);
}

std::optional<app::Pointer> PointerDrag::Motion(double x, double y,
                                                bool shift) const {
  if (!region_) {
    return std::nullopt;
  }
  return Make(*region_, app::PointerKind::kMotion, x, y, shift);
}

std::optional<app::Pointer> PointerDrag::Release(worker::Button button,
                                                 double x, double y,
                                                 bool shift) {
  if (!region_ || ButtonOf(button) != button_) {
    return std::nullopt;
  }
  const app::Pointer release =
      Make(*region_, app::PointerKind::kRelease, x, y, shift);
  region_.reset();
  return release;
}

}  // namespace solibre::display
