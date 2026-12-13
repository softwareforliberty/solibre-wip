#include "session.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "cursors.h"
#include "decorations.h"
#include "drawing/damage.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "input_events.h"
#include "scene.h"
#include "windows.h"

namespace solibre::display {
namespace {

bool SamePixel(const PointF &a, const PointF &b) {
  return std::floor(a.x) == std::floor(b.x) &&
         std::floor(a.y) == std::floor(b.y);
}

}  // namespace

Session::Session(const ScreenGeometry &screen, Theme theme, TextShaper &shaper,
                 Variant variant)
    : screen_(screen),
      screen_rect_{0, 0, screen.width, screen.height},
      theme_(std::move(theme)),
      shaper_(&shaper),
      resolved_(Resolve(theme_, variant)),
      variant_(variant),
      pointer_(screen.width, screen.height),
      damage_(kBuffers, screen_rect_) {}

bool Session::SetVariant(Variant variant) {
  if (variant == variant_) {
    return false;
  }
  variant_ = variant;
  resolved_ = Resolve(theme_, variant_);
  scene_stale_ = true;
  Damage(screen_rect_);
  return true;
}

void Session::Damage(const PixelRect &rect) {
  damage_.Add(Region(Intersect(rect, screen_rect_)));
}

void Session::DamageUnits(const PixelRect &units) {
  const RectF box{static_cast<double>(units.x), static_cast<double>(units.y),
                  static_cast<double>(units.width),
                  static_cast<double>(units.height)};
  Damage(RoundOut(ToDevice(box, screen_.scale)));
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
    DrawScene(scene_list_, screen_, resolved_);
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
