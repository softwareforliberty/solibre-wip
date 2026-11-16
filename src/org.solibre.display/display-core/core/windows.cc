#include "windows.h"

#include <algorithm>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "drawing/geometry.h"

namespace solibre::display {

namespace {

// The first window's content box starts here (Placement), and each next one
// this far right and down from the last.
constexpr int kFirstX = 40;
constexpr int kFirstY = 72;
constexpr int kStep = 32;

bool Holds(const PixelRect &box, const PointF &point) {
  return point.x >= box.x && point.x < box.Right() && point.y >= box.y &&
         point.y < box.Bottom();
}

PixelRect TitleBarOf(const PixelRect &content) {
  return {content.x, content.y - kTitleBarHeight, content.width,
          kTitleBarHeight};
}

PixelRect CloseSquareOf(const PixelRect &content) {
  return {content.x + kCloseCentreX - (kCloseSquare / 2),
          content.y - kCloseCentreY - (kCloseSquare / 2), kCloseSquare,
          kCloseSquare};
}

Part PartOf(const PixelRect &content, const PointF &point) {
  if (Holds(content, point)) {
    return Part::kContent;
  }
  if (Holds(CloseSquareOf(content), point)) {
    return Part::kCloseButton;
  }
  return Holds(TitleBarOf(content), point) ? Part::kTitleBar : Part::kBorder;
}

}  // namespace

PixelRect FrameOf(const PixelRect &content) {
  return {content.x - kFrameBorder, content.y - kTitleBarHeight - kFrameBorder,
          content.width + (2 * kFrameBorder),
          content.height + kTitleBarHeight + (2 * kFrameBorder)};
}

WindowStack::WindowStack(int width, int height)
    : width_(width), height_(height) {}

PixelRect WindowStack::NextPlace(int width, int height) const {
  PixelRect place{kFirstX, kFirstY, width, height};
  if (placed_any_) {
    place.x = last_placed_.x + kStep;
    place.y = last_placed_.y + kStep;
    const PixelRect frame = FrameOf(place);
    if (frame.Right() > width_ || frame.Bottom() > height_) {
      place.x = kFirstX;
      place.y = kFirstY;
    }
  }
  return place;
}

Window *WindowStack::Place(const WindowKey &key, std::string title, int width,
                           int height, std::optional<PixelRect> keep) {
  if (Find(key) != nullptr) {
    return nullptr;
  }
  Window window;
  window.key = key;
  window.title = std::move(title);
  window.content = keep ? PixelRect{keep->x, keep->y, width, height}
                        : NextPlace(width, height);
  if (!keep) {
    last_placed_ = window.content;
    placed_any_ = true;
  }
  windows_.push_back(std::move(window));
  focus_ = key;
  return &windows_.back();
}

Window *WindowStack::Find(const WindowKey &key) {
  const auto found = std::ranges::find(windows_, key, &Window::key);
  return found == windows_.end() ? nullptr : &*found;
}

const Window *WindowStack::Find(const WindowKey &key) const {
  const auto found = std::ranges::find(windows_, key, &Window::key);
  return found == windows_.end() ? nullptr : &*found;
}

void WindowStack::Raise(const WindowKey &key) {
  const auto found = std::ranges::find(windows_, key, &Window::key);
  if (found != windows_.end()) {
    std::rotate(found, found + 1, windows_.end());
  }
}

std::optional<WindowKey> WindowStack::Focus(
    const std::optional<WindowKey> &key) {
  if (key == focus_) {
    return std::nullopt;
  }
  const std::optional<WindowKey> before = focus_;
  focus_ = key;
  return before;
}

void WindowStack::MoveBy(const WindowKey &key, int dx, int dy) {
  Window *window = Find(key);
  if (window == nullptr) {
    return;
  }
  PixelRect &box = window->content;
  const int keep = std::min(kKeptTitleBar, box.width);
  box.x = std::clamp(box.x + dx, keep - box.width, width_ - keep);
  box.y = std::clamp(box.y + dy, kTitleBarHeight, height_);
}

void WindowStack::Remove(const WindowKey &key) {
  std::erase_if(windows_, [&key](const Window &w) { return w.key == key; });
  if (focus_ == key) {
    focus_.reset();
  }
}

std::optional<Hit> WindowStack::At(const PointF &point) const {
  for (const Window &window : std::views::reverse(windows_)) {
    if (Holds(FrameOf(window.content), point)) {
      return Hit{window.key, PartOf(window.content, point)};
    }
  }
  return std::nullopt;
}

}  // namespace solibre::display
