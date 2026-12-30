// What the window stack test checks, as the spec's numbers
// say them and not as the code computes them: which part and edge of a window
// each point of its surroundings is over, with the window's close button on
// and off, resizable and not, wide and narrow.
#ifndef TESTS_DISPLAY_CORE_CORE_WINDOW_GEOMETRY_CHECKS_H_
#define TESTS_DISPLAY_CORE_CORE_WINDOW_GEOMETRY_CHECKS_H_

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "../../../../../../tests/support/cxx/expect.h"
#include "core/windows.h"
#include "drawing/geometry.h"

// The spec's numbers are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace solibre::display::testing {

// A window's content box and what it has, for `CheckEveryPointOver`.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct GeometryCase {
  PixelRect content;
  bool close = true;
  bool resizable = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// The names of the nine places in the band round a frame, row by row: `none`
// for the frame itself.
inline constexpr std::array<std::string_view, 9> kPlaces = {
    "resize top-left",    "resize top",    "resize top-right",
    "resize left",        "none",          "resize right",
    "resize bottom-left", "resize bottom", "resize bottom-right"};

// What a hit is, as text: `content`, `close`, `title`, `border`, `resize` and
// the edge for a resize area, or `none` for no hit.
inline std::string NameOf(const std::optional<Hit> &hit) {
  if (!hit) {
    return "none";
  }
  switch (hit->part) {
    case Part::kContent:
      return "content";
    case Part::kCloseButton:
      return "close";
    case Part::kTitleBar:
      return "title";
    case Part::kBorder:
      return "border";
    case Part::kResize:
      break;
  }
  constexpr std::array<ResizeEdge, 9> kEdges = {
      ResizeEdge::kTopLeft,    ResizeEdge::kTop,    ResizeEdge::kTopRight,
      ResizeEdge::kLeft,       ResizeEdge::kNone,   ResizeEdge::kRight,
      ResizeEdge::kBottomLeft, ResizeEdge::kBottom, ResizeEdge::kBottomRight};
  for (std::size_t place = 0; place < kEdges.size(); ++place) {
    if (kEdges.at(place) == hit->edge) {
      return std::string(kPlaces.at(place));
    }
  }
  return "no edge";
}

inline bool Within(double at, double first, double end) {
  return at >= first && at < end;
}

// Which third of the band round a frame `at` is in along one axis: 0 before
// the frame or within 12 units of its start, 2 after it or within 12 units of
// its end, else 1.
inline std::size_t Third(double at, double first, double end) {
  if (at < first + 12) {
    return 0;
  }
  return at >= end - 12 ? 2 : 1;
}

// The spec's answer for a point: the content box, the 20-unit close square
// whose centre is 16 right of the content's left and 14 above its top, the
// 28-unit title bar, the 1-unit border, then a resizable window's 5-unit band
// outside the frame, whose part within 12 units of a corner along an edge
// is the corner's.
inline std::string Specified(const GeometryCase &window, double x, double y) {
  const PixelRect &box = window.content;
  const double left = box.x - 1;
  const double top = box.y - 28 - 1;
  const double right = box.x + box.width + 1;
  const double bottom = box.y + box.height + 1;
  if (Within(x, box.x, box.x + box.width) &&
      Within(y, box.y, box.y + box.height)) {
    return "content";
  }
  if (window.close && Within(x, left, right) &&
      Within(x, box.x + 6, box.x + 26) && Within(y, box.y - 24, box.y - 4)) {
    return "close";
  }
  if (Within(x, box.x, box.x + box.width) && Within(y, box.y - 28, box.y)) {
    return "title";
  }
  if (Within(x, left, right) && Within(y, top, bottom)) {
    return "border";
  }
  if (!window.resizable || !Within(x, left - 5, right + 5) ||
      !Within(y, top - 5, bottom + 5)) {
    return "none";
  }
  const std::size_t column = Third(x, left, right);
  const std::size_t row = Third(y, top, bottom);
  return std::string(kPlaces.at((row * 3) + column));
}

// Every half unit of the window's surroundings is what the spec says.
inline void CheckEveryPointOver(const GeometryCase &window) {
  WindowStack stack(800, 600);
  Window *placed = stack.Place(WindowKey{.app = 1, .id = 1}, "w",
                               window.content.width, window.content.height,
                               PixelRect{.x = window.content.x,
                                         .y = window.content.y,
                                         .width = 0,
                                         .height = 0});
  solibre::testing::Expect(placed != nullptr);
  placed->resizable = window.resizable;
  placed->buttons = TitleBarButtons::FromBits(window.close ? 1 : 6);
  const GeometryCase wanted{.content = placed->content,
                            .close = window.close,
                            .resizable = window.resizable};
  const PixelRect &box = placed->content;
  // Every half unit, counted in halves.
  for (int half_y = 2 * (box.y - 40); half_y < 2 * (box.y + box.height + 12);
       ++half_y) {
    for (int half_x = 2 * (box.x - 12); half_x < 2 * (box.x + box.width + 12);
         ++half_x) {
      const double x = half_x / 2.0;
      const double y = half_y / 2.0;
      const std::string got = NameOf(stack.At(PointF{.x = x, .y = y}));
      solibre::testing::Expect(got == Specified(wanted, x, y),
                               got + " but " + Specified(wanted, x, y) +
                                   " at " + std::to_string(x) + ", " +
                                   std::to_string(y));
    }
  }
}

// Wide and narrow, with and without the close button, resizable and not.
inline void CheckEveryPointOverEachKindOfWindow() {
  for (const bool close : {true, false}) {
    for (const bool resizable : {true, false}) {
      CheckEveryPointOver(
          {.content = PixelRect{.x = 100, .y = 100, .width = 60, .height = 40},
           .close = close,
           .resizable = resizable});
      CheckEveryPointOver(
          {.content = PixelRect{.x = 100, .y = 100, .width = 14, .height = 10},
           .close = close,
           .resizable = resizable});
    }
  }
}

}  // namespace solibre::display::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

#endif  // TESTS_DISPLAY_CORE_CORE_WINDOW_GEOMETRY_CHECKS_H_
