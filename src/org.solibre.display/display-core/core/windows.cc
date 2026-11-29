#include "windows.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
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

// Where a coordinate is along the span from `start` to `end`: 0 before it, 1
// within it, 2 after it.
std::size_t PlaceIn(double at, int start, int end) {
  if (at < start) {
    return 0;
  }
  return at >= end ? 2 : 1;
}

// Which end of the span a coordinate is within `kResizeCorner` of: 0 the start,
// 2 the end, 1 neither.
std::size_t EndNear(double at, int start, int end) {
  if (at < start + kResizeCorner) {
    return 0;
  }
  return at >= end - kResizeCorner ? 2 : 1;
}

// The edge or corner a point in the band round `frame` names, none when the
// point is not in the band or is in the frame. Along an edge, near its end,
// the point names the corner there.
ResizeEdge EdgeOfBand(const PixelRect &frame, const PointF &point) {
  const PixelRect outer{frame.x - kResizeBand, frame.y - kResizeBand,
                        frame.width + (2 * kResizeBand),
                        frame.height + (2 * kResizeBand)};
  if (!Holds(outer, point) || Holds(frame, point)) {
    return ResizeEdge::kNone;
  }
  std::size_t column = PlaceIn(point.x, frame.x, frame.Right());
  std::size_t row = PlaceIn(point.y, frame.y, frame.Bottom());
  if (column == 1) {
    column = EndNear(point.x, frame.x, frame.Right());
  }
  if (row == 1) {
    row = EndNear(point.y, frame.y, frame.Bottom());
  }
  // Rows are above, level with and below the frame; columns left, within and
  // right of it.
  constexpr std::array<ResizeEdge, 9> kEdges = {
      ResizeEdge::kTopLeft,    ResizeEdge::kTop,    ResizeEdge::kTopRight,
      ResizeEdge::kLeft,       ResizeEdge::kNone,   ResizeEdge::kRight,
      ResizeEdge::kBottomLeft, ResizeEdge::kBottom, ResizeEdge::kBottomRight};
  return kEdges.at((row * 3) + column);
}

// The sides of a window that a resize from an edge or corner moves.
struct Sides {
  bool left = false;
  bool right = false;
  bool top = false;
  bool bottom = false;
};

Sides SidesOf(ResizeEdge edge) {
  Sides sides;
  sides.left = edge == ResizeEdge::kLeft || edge == ResizeEdge::kTopLeft ||
               edge == ResizeEdge::kBottomLeft;
  sides.right = edge == ResizeEdge::kRight || edge == ResizeEdge::kTopRight ||
                edge == ResizeEdge::kBottomRight;
  sides.top = edge == ResizeEdge::kTop || edge == ResizeEdge::kTopLeft ||
              edge == ResizeEdge::kTopRight;
  sides.bottom = edge == ResizeEdge::kBottom ||
                 edge == ResizeEdge::kBottomLeft ||
                 edge == ResizeEdge::kBottomRight;
  return sides;
}

// The most units a window has along an edge: 4,096, and as many as stay
// within the device pixels an edge has at `scale`.
int MostUnits(double scale) {
  int most = std::min(kMostWindowSize,
                      static_cast<int>(kMaxWindowDevicePixels / scale) + 1);
  while (most > 0 && DevicePixels(most, scale) > kMaxWindowDevicePixels) {
    --most;
  }
  return most;
}

// The most units, from `least` to `most`, whose device pixels are at most
// `device`; `least` when none are.
int FitUnits(std::int64_t device, double scale, int least, int most) {
  int units =
      std::min(most, static_cast<int>(static_cast<double>(device) / scale) + 1);
  while (units > least && DevicePixels(units, scale) > device) {
    --units;
  }
  return std::max(units, least);
}

// A width and a height, in logical units.
struct Extent {
  int width = 0;
  int height = 0;
};

// The device pixels of a box of the extent at `scale`.
std::int64_t AreaOf(const Extent &extent, double scale) {
  return std::int64_t{DevicePixels(extent.width, scale)} *
         DevicePixels(extent.height, scale);
}

// The extent cut so that its device pixels are at most `room`: the height
// first when the resize moves a top or bottom side, a corner's included, else
// the width, and the other too when that is not enough. Neither goes below the
// window's minimum.
Extent CutToRoom(Extent extent, const Sides &sides, const Window &window,
                 std::int64_t room, double scale) {
  const auto cut_height = [&] {
    extent.height = FitUnits(room / DevicePixels(extent.width, scale), scale,
                             window.min_height, extent.height);
  };
  const auto cut_width = [&] {
    extent.width = FitUnits(room / DevicePixels(extent.height, scale), scale,
                            window.min_width, extent.width);
  };
  if (AreaOf(extent, scale) <= room) {
    return extent;
  }
  const bool vertical = sides.top || sides.bottom;
  if (vertical) {
    cut_height();
  } else {
    cut_width();
  }
  if (AreaOf(extent, scale) > room) {
    if (vertical) {
      cut_width();
    } else {
      cut_height();
    }
  }
  return extent;
}

// The content box of a window resized from `start` to `extent`, the sides it
// did not move where they were, with the title bar's 32 units kept on the
// `screen`, as a move keeps them.
PixelRect PlaceResized(const PixelRect &start, const Sides &sides,
                       Extent extent, const Window &window,
                       const Extent &screen) {
  int x = sides.left ? start.Right() - extent.width : start.x;
  int y = sides.top ? start.Bottom() - extent.height : start.y;
  if (sides.top) {
    y = std::clamp(y, kLeastContentTop,
                   std::max(kLeastContentTop, screen.height));
    extent.height = std::max(start.Bottom() - y, window.min_height);
    y = start.Bottom() - extent.height;
  }
  const int keep = std::min(kKeptTitleBar, extent.width);
  if (sides.left && x > screen.width - keep) {
    extent.width =
        std::max(start.Right() - (screen.width - keep), window.min_width);
    x = start.Right() - extent.width;
  }
  return {x, y, extent.width, extent.height};
}

}  // namespace

PixelRect FrameOf(const PixelRect &content) {
  return {content.x - kFrameBorder, content.y - kTitleBarHeight - kFrameBorder,
          content.width + (2 * kFrameBorder),
          content.height + kTitleBarHeight + (2 * kFrameBorder)};
}

PixelRect FrameOfWindow(const Window &window) {
  return window.kind == WindowKind::kNormal ? FrameOf(window.content)
                                            : window.content;
}

std::size_t WindowStack::FirstDesktop() const {
  const auto first = std::ranges::find_if(windows_, [](const Window &window) {
    return window.kind != WindowKind::kNormal;
  });
  return static_cast<std::size_t>(first - windows_.begin());
}

bool WindowStack::MenuShown() const {
  return std::ranges::any_of(windows_, [](const Window &window) {
    return window.kind == WindowKind::kMenu;
  });
}

Window *WindowStack::PlaceDesktop(const WindowKey &key, WindowKind kind,
                                  std::string title, const PixelRect &place,
                                  std::optional<WindowKey> takes_over) {
  if (kind == WindowKind::kNormal || Find(key) != nullptr) {
    return nullptr;
  }
  Window window;
  window.key = key;
  window.kind = kind;
  window.title = std::move(title);
  window.content = place;
  window.content.x = std::clamp(place.x, 0, std::max(0, width_ - place.width));
  window.content.y =
      std::clamp(place.y, 0, std::max(0, height_ - place.height));
  // The menus are the top layer: the bar and the dock go below the first.
  const auto above =
      kind == WindowKind::kMenu
          ? windows_.end()
          : std::ranges::find(windows_, WindowKind::kMenu, &Window::kind);
  if (kind == WindowKind::kMenu) {
    if (!MenuShown()) {
      return_ = takes_over ? takes_over : focus_;
    }
    focus_ = key;
  }
  return &*windows_.insert(above, std::move(window));
}

void WindowStack::RaiseAll(const std::vector<WindowKey> &keys) {
  const auto normal_end =
      windows_.begin() + static_cast<std::ptrdiff_t>(FirstDesktop());
  // Moves the windows of `keys` after the others, each side in order.
  std::stable_partition(windows_.begin(), normal_end, [&keys](const Window &w) {
    return std::ranges::find(keys, w.key) == keys.end();
  });
}

WindowStack::WindowStack(int width, int height, double scale)
    : width_(width), height_(height), scale_(scale) {}

PixelRect WindowStack::NextPlace(int width, int height) const {
  PixelRect place{kFirstX, kFirstY, width, height};
  if (placed_any_) {
    place.x = last_placed_.x + kStep;
    place.y = last_placed_.y + kStep;
    const PixelRect frame = FrameOf(place);
    if (frame.Right() > width_ || frame.Bottom() > height_ - kDockBand) {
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
  window.content = keep
                       ? PixelRect{keep->x, std::max(keep->y, kLeastContentTop),
                                   width, height}
                       : NextPlace(width, height);
  if (!keep) {
    last_placed_ = window.content;
    placed_any_ = true;
  }
  const auto inserted = windows_.insert(
      windows_.begin() + static_cast<std::ptrdiff_t>(FirstDesktop()),
      std::move(window));
  Focus(key);
  return &*inserted;
}

bool WindowStack::SetTitle(const WindowKey &key, std::string title) {
  Window *window = Find(key);
  if (window == nullptr) {
    return false;
  }
  window->title = std::move(title);
  return true;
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
  if (found == windows_.end() || found->kind != WindowKind::kNormal) {
    return;
  }
  const auto end =
      windows_.begin() + static_cast<std::ptrdiff_t>(FirstDesktop());
  std::rotate(found, found + 1, end);
}

std::optional<WindowKey> WindowStack::Focus(
    const std::optional<WindowKey> &key) {
  // A menu keeps the focus: the target is what focus returns to.
  std::optional<WindowKey> &held = MenuShown() ? return_ : focus_;
  if (key == held) {
    return std::nullopt;
  }
  const std::optional<WindowKey> before = held;
  held = key;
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
  box.y = std::clamp(box.y + dy, kLeastContentTop, height_);
}

std::optional<MenuClosed> WindowStack::Remove(const WindowKey &key) {
  const Window *removed = Find(key);
  const bool menu = removed != nullptr && removed->kind == WindowKind::kMenu;
  std::erase_if(windows_, [&key](const Window &w) { return w.key == key; });
  if (focus_ == key) {
    focus_.reset();
  }
  if (return_ == key) {
    return_.reset();
  }
  if (!menu || MenuShown()) {
    return std::nullopt;
  }
  return MenuClosed{std::exchange(return_, std::nullopt)};
}

std::optional<Hit> WindowStack::At(const PointF &point) const {
  for (const Window &window : std::views::reverse(windows_)) {
    const PixelRect frame = FrameOfWindow(window);
    const bool normal = window.kind == WindowKind::kNormal;
    if (Holds(frame, point)) {
      return Hit{window.key,
                 normal ? PartOf(window.content, point) : Part::kContent};
    }
    if (window.resizable && normal) {
      const ResizeEdge edge = EdgeOfBand(frame, point);
      if (edge != ResizeEdge::kNone) {
        return Hit{window.key, Part::kResize, edge};
      }
    }
  }
  return std::nullopt;
}

PixelRect WindowStack::Resize(const WindowKey &key, ResizeEdge edge,
                              const PixelRect &start, int dx, int dy) {
  Window *window = Find(key);
  if (window == nullptr) {
    return start;
  }
  if (!window->resizable) {
    return window->content;
  }
  const Sides sides = SidesOf(edge);
  const int most = MostUnits(scale_);
  Extent extent{
      std::clamp(start.width + (sides.right ? dx : 0) - (sides.left ? dx : 0),
                 window->min_width, std::max(window->min_width, most)),
      std::clamp(start.height + (sides.bottom ? dy : 0) - (sides.top ? dy : 0),
                 window->min_height, std::max(window->min_height, most))};
  // The app connection's windows together stay within their device pixels.
  std::int64_t others = 0;
  for (const Window &other : windows_) {
    if (other.key.app == key.app && other.key != key) {
      others +=
          AreaOf(Extent{other.content.width, other.content.height}, scale_);
    }
  }
  extent = CutToRoom(extent, sides, *window,
                     std::max<std::int64_t>(kMaxAppDevicePixels - others, 0),
                     scale_);
  window->content =
      PlaceResized(start, sides, extent, *window, {width_, height_});
  return window->content;
}

}  // namespace solibre::display
