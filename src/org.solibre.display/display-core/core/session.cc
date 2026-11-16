#include "session.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <variant>

#include "drawing/damage.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "input_events.h"
#include "scene.h"

namespace solibre::display {
namespace {

// Builds one function object from several, for `std::visit`.
template <typename... Handlers>
struct Overloaded : Handlers... {
  using Handlers::operator()...;
};
template <typename... Handlers>
Overloaded(Handlers...) -> Overloaded<Handlers...>;

bool Contains(const RectF &box, const PointF &point) {
  return point.x >= box.x && point.x < box.x + box.width && point.y >= box.y &&
         point.y < box.y + box.height;
}

bool SamePixel(const PointF &a, const PointF &b) {
  return std::floor(a.x) == std::floor(b.x) &&
         std::floor(a.y) == std::floor(b.y);
}

}  // namespace

Session::Session(const ScreenGeometry &screen, Theme theme, TextShaper &shaper)
    : screen_(screen),
      screen_rect_{0, 0, screen.width, screen.height},
      theme_(std::move(theme)),
      shaper_(&shaper),
      resolved_(Resolve(theme_, Variant::kLight)),
      layout_(Layout(screen_, resolved_, *shaper_)),
      pointer_(screen.width, screen.height),
      damage_(kBuffers, screen_rect_) {}

void Session::Damage(const PixelRect &rect) {
  damage_.Add(Region(Intersect(rect, screen_rect_)));
}

void Session::Handle(const InputEvent &event) {
  std::visit(Overloaded{
                 [this](const KeyPress &key) { HandleKey(key); },
                 [](const KeyRelease &) {},
                 [this](const PointerMotion &motion) {
                   MovePointer(motion.dx, motion.dy, false);
                 },
                 [this](const PointerAbsolute &absolute) {
                   MovePointer(absolute.x, absolute.y, true);
                 },
                 [this](const PointerButton &button) { HandleButton(button); },
             },
             event);
}

void Session::HandleKey(const KeyPress &key) {
  const bool changed = key.keysym == kKeysymBackSpace ? field_.Backspace()
                                                      : field_.Append(key.text);
  if (changed) {
    state_.field_text = field_.Text();
    scene_stale_ = true;
    Damage(RoundOut(layout_.field));
  }
}

void Session::MovePointer(double x, double y, bool absolute) {
  const PointF before = pointer_.Position();
  if (absolute) {
    pointer_.MoveToFraction(x, y);
  } else {
    pointer_.MoveBy(x, y);
  }
  const PointF after = pointer_.Position();
  if (!SamePixel(before, after)) {
    Damage(CursorBounds(before, screen_.scale));
    Damage(CursorBounds(after, screen_.scale));
  }
  // A move within one pixel can still cross the button's fractional edge.
  ShowButton();
}

bool Session::OverButton() const {
  return Contains(layout_.button, pointer_.Position());
}

void Session::HandleButton(const PointerButton &button) {
  if (button.button != Button::kLeft) {
    return;
  }
  left_held_ = button.pressed;
  if (button.pressed) {
    press_began_over_button_ = OverButton();
  } else {
    const bool clicked = press_began_over_button_ && OverButton();
    press_began_over_button_ = false;
    if (clicked) {
      SwitchVariant();
    }
  }
  ShowButton();
}

void Session::SwitchVariant() {
  state_.variant =
      state_.variant == Variant::kLight ? Variant::kDark : Variant::kLight;
  resolved_ = Resolve(theme_, state_.variant);
  scene_stale_ = true;
  Damage(screen_rect_);
}

// Sets the button's state from the pointer and the left button, damaging the
// button when it changes.
void Session::ShowButton() {
  ButtonState wanted = ButtonState::kIdle;
  if (left_held_ && press_began_over_button_) {
    wanted = ButtonState::kPressed;
  } else if (OverButton()) {
    wanted = ButtonState::kHovered;
  }
  if (wanted != state_.button) {
    state_.button = wanted;
    scene_stale_ = true;
    Damage(RoundOut(layout_.button));
  }
}

bool Session::WantsFrame() const { return !damage_.ForKernel().Empty(); }

Frame Session::BuildFrame(std::size_t buffer) {
  if (scene_stale_) {
    scene_list_.clear();
    DrawScene(scene_list_, layout_, state_, resolved_, *shaper_);
    scene_stale_ = false;
  }
  Frame frame;
  frame.list = scene_list_;
  DrawCursor(frame.list, pointer_.Position(), screen_.scale, resolved_);
  frame.clip = damage_.ForBuffer(buffer);
  frame.kernel = damage_.ForKernel();
  const std::int64_t pixels =
      static_cast<std::int64_t>(screen_.width) * screen_.height;
  frame.full = frame.clip.Area() * 2 > pixels;
  return frame;
}

void Session::FrameShown(std::size_t buffer) { damage_.Drawn(buffer); }

}  // namespace solibre::display
