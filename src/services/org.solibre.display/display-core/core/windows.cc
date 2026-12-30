#include "windows.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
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
  return {.x = content.x,
          .y = content.y - kTitleBarHeight,
          .width = content.width,
          .height = kTitleBarHeight};
}

PixelRect CloseSquareOf(const PixelRect &content) {
  return {.x = content.x + kCloseCentreX - (kCloseSquare / 2),
          .y = content.y - kCloseCentreY - (kCloseSquare / 2),
          .width = kCloseSquare,
          .height = kCloseSquare};
}

Part PartOf(const Window &window, const PointF &point) {
  const PixelRect &content = window.content;
  if (Holds(content, point)) {
    return Part::kContent;
  }
  // A window without the close button has no square that takes presses (R10).
  if (window.buttons.HasClose() && Holds(CloseSquareOf(content), point)) {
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
  const PixelRect outer{.x = frame.x - kResizeBand,
                        .y = frame.y - kResizeBand,
                        .width = frame.width + (2 * kResizeBand),
                        .height = frame.height + (2 * kResizeBand)};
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
  return {.x = x, .y = y, .width = extent.width, .height = extent.height};
}

}  // namespace

PixelRect FrameOf(const PixelRect &content) {
  return {.x = content.x - kFrameBorder,
          .y = content.y - kTitleBarHeight - kFrameBorder,
          .width = content.width + (2 * kFrameBorder),
          .height = content.height + kTitleBarHeight + (2 * kFrameBorder)};
}

PixelRect FrameOfWindow(const Window &window) {
  return HasFrame(window) ? FrameOf(window.content) : window.content;
}

namespace {

bool IsMenu(WindowKind kind) {
  return kind == WindowKind::kMenu || kind == WindowKind::kPopUp;
}

// The layer of a window's kind, lowest first (ADR 0024).
enum class Layer : std::uint8_t { kNormal, kPanel, kBarAndDock, kMenus };
constexpr std::size_t kLayers = 4;

Layer LayerOf(WindowKind kind) {
  switch (kind) {
    case WindowKind::kNormal:
      return Layer::kNormal;
    case WindowKind::kPanel:
      return Layer::kPanel;
    case WindowKind::kBar:
    case WindowKind::kDock:
      return Layer::kBarAndDock;
    case WindowKind::kMenu:
    case WindowKind::kPopUp:
      break;
  }
  return Layer::kMenus;
}

// The owner relation of the normal windows: for each, the windows it owns, in
// the order the stack has them (so the newest is last).
struct Owned {
  std::vector<std::vector<std::size_t>> children;
  std::vector<bool> has_owner;
};

Owned OwnedOf(const std::vector<Window> &normals) {
  Owned owned{.children = std::vector<std::vector<std::size_t>>(normals.size()),
              .has_owner = std::vector<bool>(normals.size(), false)};
  for (std::size_t i = 0; i < normals.size(); ++i) {
    const std::optional<WindowKey> &owner_key = normals[i].owner;
    if (!owner_key) {
      continue;
    }
    const auto at = std::ranges::find(normals, *owner_key, &Window::key);
    const auto owner = static_cast<std::size_t>(at - normals.begin());
    if (owner < normals.size() && owner != i) {
      owned.children[owner].push_back(i);
      owned.has_owner[i] = true;
    }
  }
  return owned;
}

// Adds a window and, after it, all it owns, each once, owners before what they
// own: an owner cycle can't run it forever. A walk of its own stack, as the
// recursive one it stands for is a lint finding.
void CollectGroup(std::size_t root, const Owned &owned,
                  std::vector<bool> &taken, std::vector<std::size_t> &group) {
  std::vector<std::size_t> pending{root};
  while (!pending.empty()) {
    const std::size_t at = pending.back();
    pending.pop_back();
    if (taken[at]) {
      continue;
    }
    taken[at] = true;
    group.push_back(at);
    // The first child is the next off the stack.
    const std::vector<std::size_t> &children = owned.children[at];
    pending.insert(pending.end(), children.rbegin(), children.rend());
  }
}

// The normal windows in order: each group, a window with the windows it owns
// directly after it, sits where its topmost member was. A window the walk from
// the roots doesn't reach, which an owner cycle makes, is a root of its own, so
// no window is lost.
std::vector<std::size_t> GroupedOrder(const std::vector<Window> &normals) {
  const Owned owned = OwnedOf(normals);
  std::vector<bool> taken(normals.size(), false);
  std::vector<std::vector<std::size_t>> groups;
  const auto add_group = [&](std::size_t root) {
    std::vector<std::size_t> group;
    CollectGroup(root, owned, taken, group);
    if (!group.empty()) {
      groups.push_back(std::move(group));
    }
  };
  for (std::size_t i = 0; i < normals.size(); ++i) {
    if (!owned.has_owner[i]) {
      add_group(i);
    }
  }
  for (std::size_t i = 0; i < normals.size(); ++i) {
    add_group(i);
  }
  const auto top = [](const std::vector<std::size_t> &group) {
    return *std::ranges::max_element(group);
  };
  std::ranges::stable_sort(groups, {}, top);
  std::vector<std::size_t> order;
  for (const std::vector<std::size_t> &group : groups) {
    order.insert(order.end(), group.begin(), group.end());
  }
  return order;
}

}  // namespace

bool WindowStack::MenuShown() const {
  return std::ranges::any_of(
      windows_, [](const Window &window) { return IsMenu(window.kind); });
}

std::optional<WindowKey> WindowStack::PopUp() const {
  const auto found =
      std::ranges::find(windows_, WindowKind::kPopUp, &Window::kind);
  return found == windows_.end() ? std::nullopt
                                 : std::optional<WindowKey>(found->key);
}

std::optional<WindowKey> WindowStack::TopmostOfFocusedApp() const {
  if (!focused_app_) {
    return std::nullopt;
  }
  for (const Window &window : std::views::reverse(windows_)) {
    if (window.key.app == *focused_app_ && HasFrame(window) && !window.hidden) {
      return window.key;
    }
  }
  return std::nullopt;
}

void WindowStack::Restack() {
  // A panel window is shown only while its app is the focused app (R11).
  for (Window &window : windows_) {
    window.hidden = window.kind == WindowKind::kPanel &&
                    (!focused_app_ || window.key.app != *focused_app_);
  }
  std::array<std::vector<Window>, kLayers> layers;
  for (Window &window : windows_) {
    layers.at(static_cast<std::size_t>(LayerOf(window.kind)))
        .push_back(std::move(window));
  }
  windows_.clear();
  std::vector<Window> &normals = layers.front();
  for (const std::size_t at : GroupedOrder(normals)) {
    windows_.push_back(std::move(normals.at(at)));
  }
  for (std::size_t layer = 1; layer < kLayers; ++layer) {
    std::ranges::move(layers.at(layer), std::back_inserter(windows_));
  }
  KeepFocusOffHidden();
}

// The focus and the return window stay off a window that is hidden.
void WindowStack::KeepFocusOffHidden() {
  const auto hidden = [this](const std::optional<WindowKey> &key) {
    const Window *window = key ? Find(*key) : nullptr;
    return window != nullptr && window->hidden;
  };
  if (hidden(focus_)) {
    focus_ = TopmostOfFocusedApp();
  }
  if (hidden(return_)) {
    return_ = TopmostOfFocusedApp();
  }
}

void WindowStack::SetFocusedApp(std::optional<AppId> app) {
  if (app == focused_app_) {
    return;
  }
  focused_app_ = app;
  Restack();
}

bool WindowStack::CanOwn(const WindowKey &owner, const WindowKey &key) const {
  const Window *found = Find(owner);
  return found != nullptr && owner.app == key.app && owner != key &&
         found->kind == WindowKind::kNormal && !found->hidden;
}

bool WindowStack::PopUpFits(const WindowKey &key,
                            const PixelRect &place) const {
  const bool second = std::ranges::any_of(windows_, [&key](const Window &w) {
    return w.key.app == key.app && w.kind == WindowKind::kPopUp;
  });
  const bool sized = place.width >= 1 && place.height >= 1 &&
                     place.width <= width_ && place.height <= height_;
  return !second && sized && Find(key) == nullptr;
}

PopUpPlaced WindowStack::PlacePopUp(const WindowKey &key,
                                    const WindowKey &owner,
                                    const PixelRect &place) {
  if (!PopUpFits(key, place) || !CanOwn(owner, key)) {
    return {.outcome = PopUpPlace::kProtocolError, .window = nullptr};
  }
  // The worker looked at the focus when it opened the menu, and it may have
  // moved since: a race, so the pop-up is closed, not a fault.
  if (focus_ != owner) {
    return {.outcome = PopUpPlace::kClosed, .window = nullptr};
  }
  Window *placed = PlaceDesktop(key, WindowKind::kPopUp, std::string(), place);
  if (placed == nullptr) {
    return {.outcome = PopUpPlace::kProtocolError, .window = nullptr};
  }
  placed->owner = owner;
  return {.outcome = PopUpPlace::kPlaced, .window = placed};
}

Window *WindowStack::PlaceDesktop(const WindowKey &key, WindowKind kind,
                                  std::string title, const PixelRect &place,
                                  std::optional<WindowKey> takes_over) {
  if (HasFrame(kind) || Find(key) != nullptr) {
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
  if (IsMenu(kind)) {
    if (!MenuShown()) {
      return_ = takes_over ? takes_over : focus_;
    }
    focus_ = key;
  }
  windows_.push_back(std::move(window));
  Restack();
  return Find(key);
}

void WindowStack::RaiseAll(const std::vector<WindowKey> &keys) {
  // Moves the normal windows of `keys` after the others, each side in order.
  std::ranges::stable_partition(windows_, [&keys](const Window &w) {
    return w.kind != WindowKind::kNormal ||
           std::ranges::find(keys, w.key) == keys.end();
  });
  Restack();
}

WindowStack::WindowStack(int width, int height, double scale)
    : width_(width), height_(height), scale_(scale) {}

PixelRect WindowStack::NextPlace(int width, int height) const {
  PixelRect place{.x = kFirstX, .y = kFirstY, .width = width, .height = height};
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
                           int height, std::optional<PixelRect> keep,
                           WindowKind kind, std::optional<WindowKey> owner) {
  if (Find(key) != nullptr || !HasFrame(kind) ||
      (owner && !CanOwn(*owner, key))) {
    return nullptr;
  }
  Window window;
  window.key = key;
  window.kind = kind;
  window.owner = owner;
  window.title = std::move(title);
  window.content = keep ? PixelRect{.x = keep->x,
                                    .y = std::max(keep->y, kLeastContentTop),
                                    .width = width,
                                    .height = height}
                        : NextPlace(width, height);
  if (!keep) {
    last_placed_ = window.content;
    placed_any_ = true;
  }
  const std::optional<WindowKey> focus_before = focus_;
  const std::optional<WindowKey> return_before = return_;
  windows_.push_back(std::move(window));
  Focus(key);
  Restack();
  Window *placed = Find(key);
  if (placed != nullptr && placed->hidden) {
    // A panel window of an app that isn't focused takes no focus.
    focus_ = focus_before;
    return_ = return_before;
  }
  return placed;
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

// The root of the window's owner chain and everything owned under it (R12).
// The walk up takes at most one step a window, which an owner cycle can't run
// past.
std::vector<WindowKey> WindowStack::GroupOf(const WindowKey &key) const {
  WindowKey root = key;
  for (std::size_t steps = 0; steps < windows_.size(); ++steps) {
    const Window *at = Find(root);
    const Window *owner =
        at != nullptr && at->owner ? Find(*at->owner) : nullptr;
    if (owner == nullptr) {
      break;
    }
    root = owner->key;
  }
  std::vector<WindowKey> group{root};
  for (std::size_t at = 0; at < group.size(); ++at) {
    for (const Window &window : windows_) {
      if (window.owner == group[at] &&
          std::ranges::find(group, window.key) == group.end()) {
        group.push_back(window.key);
      }
    }
  }
  return group;
}

void WindowStack::Raise(const WindowKey &key) {
  const Window *found = Find(key);
  if (found == nullptr || !HasFrame(*found)) {
    return;
  }
  if (found->kind != WindowKind::kPanel) {
    RaiseAll(GroupOf(key));
    return;
  }
  // A panel window goes to the top of its layer (R13).
  std::ranges::stable_partition(
      windows_, [&key](const Window &w) { return w.key != key; });
  Restack();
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

// A submenu has the focus its menu window gave it, and gives it back (R36).
std::optional<WindowKey> WindowStack::FocusBackOf(const WindowKey &key) const {
  const Window *submenu = Find(key);
  if (submenu == nullptr || !IsMenu(submenu->kind) || !submenu->owner) {
    return std::nullopt;
  }
  const Window *owner = Find(*submenu->owner);
  if (owner == nullptr || !IsMenu(owner->kind)) {
    return std::nullopt;
  }
  return owner->key;
}

std::optional<MenuClosed> WindowStack::Remove(const WindowKey &key) {
  const Window *removed = Find(key);
  const bool menu = removed != nullptr && IsMenu(removed->kind);
  const std::optional<WindowKey> focus_back =
      focus_ == key ? FocusBackOf(key) : std::nullopt;
  std::erase_if(windows_, [&key](const Window &w) { return w.key == key; });
  // What it owned stays where it is, as a root, until its app closes it.
  for (Window &window : windows_) {
    if (window.owner == key) {
      window.owner.reset();
    }
  }
  if (focus_ == key) {
    focus_ = focus_back;
  }
  if (return_ == key) {
    return_.reset();
  }
  Restack();
  if (!menu || MenuShown()) {
    return std::nullopt;
  }
  return MenuClosed{std::exchange(return_, std::nullopt)};
}

std::optional<Hit> WindowStack::At(const PointF &point) const {
  for (const Window &window : std::views::reverse(Visible())) {
    const PixelRect frame = FrameOfWindow(window);
    const bool normal = HasFrame(window);
    if (Holds(frame, point)) {
      return Hit{.window = window.key,
                 .part = normal ? PartOf(window, point) : Part::kContent};
    }
    if (window.resizable && normal) {
      const ResizeEdge edge = EdgeOfBand(frame, point);
      if (edge != ResizeEdge::kNone) {
        return Hit{.window = window.key, .part = Part::kResize, .edge = edge};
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
      .width = std::clamp(
          start.width + (sides.right ? dx : 0) - (sides.left ? dx : 0),
          window->min_width, std::max(window->min_width, most)),
      .height = std::clamp(
          start.height + (sides.bottom ? dy : 0) - (sides.top ? dy : 0),
          window->min_height, std::max(window->min_height, most))};
  // The app connection's windows together stay within their device pixels.
  std::int64_t others = 0;
  for (const Window &other : windows_) {
    if (other.key.app == key.app && other.key != key) {
      others += AreaOf(
          Extent{.width = other.content.width, .height = other.content.height},
          scale_);
    }
  }
  extent = CutToRoom(extent, sides, *window,
                     std::max<std::int64_t>(kMaxAppDevicePixels - others, 0),
                     scale_);
  window->content = PlaceResized(start, sides, extent, *window,
                                 {.width = width_, .height = height_});
  return window->content;
}

}  // namespace solibre::display
