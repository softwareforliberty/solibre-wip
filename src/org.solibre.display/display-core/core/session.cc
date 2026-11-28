#include "session.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>

#include "cursors.h"
#include "decorations.h"
#include "drawing/damage.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "input_events.h"
#include "overloaded.h"
#include "scene.h"
#include "windows.h"

namespace solibre::display {
namespace {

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

void Session::DamageUnits(const PixelRect &units) {
  const RectF box{static_cast<double>(units.x), static_cast<double>(units.y),
                  static_cast<double>(units.width),
                  static_cast<double>(units.height)};
  Damage(RoundOut(ToDevice(box, screen_.scale)));
}

bool Session::Handle(const InputEvent &event) {
  return std::visit(
      Overloaded{
          [this](const KeyPress &key) {
            HandleKey(key);
            return false;
          },
          [](const KeyRelease &) { return false; },
          [this](const PointerMotion &motion) {
            MovePointer(motion);
            return false;
          },
          [this](const PointerAbsolute &absolute) {
            MovePointer(absolute);
            return false;
          },
          [this](const PointerButton &button) { return HandleButton(button); },
          [](const Scroll &) { return false; },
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

PointF Session::MovePointer(const PointerMotion &motion) {
  const PointF before = pointer_.Position();
  pointer_.MoveBy(motion.dx, motion.dy);
  return AfterMove(before);
}

PointF Session::MovePointer(const PointerAbsolute &absolute) {
  const PointF before = pointer_.Position();
  pointer_.MoveToFraction(absolute.x, absolute.y);
  return AfterMove(before);
}

PointF Session::AfterMove(const PointF &before) {
  const PointF after = pointer_.Position();
  if (!SamePixel(before, after)) {
    Damage(CursorBounds(before, screen_.scale, cursor_));
    Damage(CursorBounds(after, screen_.scale, cursor_));
  }
  // A move within one pixel can still cross the button's fractional edge.
  ShowButton();
  return after;
}

void Session::SetCursorShape(CursorShape shape) {
  if (shape == cursor_) {
    return;
  }
  const PointF at = pointer_.Position();
  Damage(CursorBounds(at, screen_.scale, cursor_));
  cursor_ = shape;
  Damage(CursorBounds(at, screen_.scale, cursor_));
}

void Session::SetCardUnderPointer(bool under) {
  card_under_pointer_ = under;
  ShowButton();
}

bool Session::OverButton() const {
  return card_under_pointer_ && Contains(layout_.button, pointer_.Position());
}

bool Session::HandleButton(const PointerButton &button) {
  if (button.button != Button::kLeft) {
    return false;
  }
  bool switched = false;
  left_held_ = button.pressed;
  if (button.pressed) {
    press_began_over_button_ = OverButton();
  } else {
    const bool clicked = press_began_over_button_ && OverButton();
    press_began_over_button_ = false;
    if (clicked) {
      SwitchVariant();
      switched = true;
    }
  }
  ShowButton();
  return switched;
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

void Session::DrawWindows(DrawList &list, const WindowStack &stack,
                          const std::optional<WindowKey> &close_hovered,
                          const WindowPredicate &not_responding) {
  const double scale = screen_.scale;
  for (const Window &window : stack.BottomToTop()) {
    const PixelRect &box = window.content;
    const RectF device = ToDevice(
        {static_cast<double>(box.x), static_cast<double>(box.y),
         static_cast<double>(box.width), static_cast<double>(box.height)},
        scale);
    const PixelRect pixels{
        DevicePixels(box.x, scale), DevicePixels(box.y, scale),
        DevicePixels(box.width, scale), DevicePixels(box.height, scale)};
    const PixelView view = window.shown ? window.shown->View() : PixelView{};
    // A frame of the box's size fills it. One of another size, as while the
    // window is resized, stays as it was drawn at the box's top left, over the
    // background where it falls short and cut off where it overshoots (R47).
    const bool exact = window.shown && view.width == pixels.width &&
                       view.height == pixels.height;
    if (!exact) {
      list.emplace_back(FillRect{
          device, resolved_.At(ColourRole::kWindowBackground), std::nullopt});
    }
    if (exact) {
      list.emplace_back(DrawImage{view, pixels, std::nullopt});
    } else if (window.shown) {
      list.emplace_back(DrawImage{
          view, {pixels.x, pixels.y, view.width, view.height}, pixels});
    }
    if (window.kind != WindowKind::kNormal) {
      continue;
    }
    DrawDecorations(list, window, stack.Focused() == window.key,
                    close_hovered == window.key,
                    not_responding && not_responding(window), resolved_,
                    *shaper_, scale);
  }
}

Frame Session::BuildFrame(std::size_t buffer, const WindowStack &stack,
                          const std::optional<WindowKey> &close_hovered,
                          const WindowPredicate &not_responding) {
  if (scene_stale_) {
    scene_list_.clear();
    DrawScene(scene_list_, layout_, state_, resolved_, *shaper_);
    scene_stale_ = false;
  }
  Frame frame;
  frame.list = scene_list_;
  DrawWindows(frame.list, stack, close_hovered, not_responding);
  DrawCursor(frame.list, pointer_.Position(), screen_.scale, resolved_,
             cursor_);
  frame.clip = damage_.ForBuffer(buffer);
  frame.kernel = damage_.ForKernel();
  const std::int64_t pixels =
      static_cast<std::int64_t>(screen_.width) * screen_.height;
  frame.full = frame.clip.Area() * 2 > pixels;
  return frame;
}

void Session::FrameShown(std::size_t buffer) { damage_.Drawn(buffer); }

}  // namespace solibre::display
