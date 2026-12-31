// Covers: canvas-slider R28
//
// The `Pointer area` section as the worker draws it, over the whole scene
// worker: the border that frames the drawing area, and where presses draw.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "core/layout.h"
#include "demo_joined.h"
#include "demo_shot.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "protocol/app.h"

// The numbers are pages, sizes in units and places beside the area.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::demo::testing::Case;
using solibre::demo::testing::kWindow;
using solibre::display::ColourRole;
using solibre::display::Layout;
using solibre::display::Placement;
using solibre::display::RectF;
using solibre::display::SizeD;
using solibre::display::Variant;
using solibre::testing::Expect;
using solibre::toolkit::testing::ParentOf;
using solibre::toolkit::testing::TextNode;

constexpr std::size_t kIcons = 3;
// As tall as the screen, so the whole section shows without scrolling.
constexpr SizeD kTall{.width = 900, .height = 720};

// The pointer area's node: two above the picture's pieces, the only surfaces
// of 160 x 100.
std::uint32_t AreaNode(Case &shot) {
  for (const auto &message : shot.Loop().Sent()) {
    if (const auto *set = std::get_if<app::SetSurfaceOut>(&message);
        set && (set->pixel_width == 160) && (set->pixel_height == 100)) {
      return ParentOf(shot.Loop(), ParentOf(shot.Loop(), set->node));
    }
  }
  return 0;
}

// The box of `node` in the window: a layout places a node from the top left
// of the scroll that holds it, each of which is at its top here.
RectF InWindow(Case &shot, std::uint32_t node) {
  const Layout layout = shot.Laid();
  const std::span<const Placement> entries = layout.Entries();
  const auto found = std::ranges::find(entries, node, &Placement::id);
  Expect(found != entries.end());
  if (found == entries.end()) {
    return {};
  }
  RectF box = found->box;
  for (std::size_t above = found->parent; above != 0;
       above = entries[above].parent) {
    if (entries[above].content) {
      box.x += entries[above].box.x;
      box.y += entries[above].box.y;
    }
  }
  return box;
}

// The window's color at (`x`, `y`), without its alpha.
std::uint32_t Shown(Case &shot, double x, double y) {
  return shot.Frame(kWindow).At(static_cast<int>(x), static_cast<int>(y)) &
         0xffffffU;
}

std::uint32_t ThemeColor(Case &shot, ColourRole role) {
  const auto color =
      Resolve(shot.Joined().stage.ThemeOf(), Variant::kLight).At(role);
  return solibre::display::testing::Rgb(color.red, color.green, color.blue);
}

// Covers: canvas-slider R28: a border 1 unit wide in `field.border` frames
// the drawing area, just outside it.
void TestABorderFramesTheDrawingArea() {
  Case shot(1, kIcons, kTall);
  shot.Step([&shot] {
    const RectF area = InWindow(shot, AreaNode(shot));
    Expect(area.width == 320 && area.height == 200);
    const std::uint32_t view = ParentOf(shot.Loop(), AreaNode(shot));
    Expect(InWindow(shot, view).width == 320, "the view");
    const std::uint32_t border = ThemeColor(shot, ColourRole::kFieldBorder);
    const double middle_x = area.x + (area.width / 2);
    const double middle_y = area.y + (area.height / 2);
    Expect(Shown(shot, area.x - 1, middle_y) == border, "left");
    Expect(Shown(shot, area.x + area.width, middle_y) == border, "right");
    Expect(Shown(shot, middle_x, area.y - 1) == border, "top");
    Expect(Shown(shot, middle_x, area.y + area.height) == border, "bottom");
    Expect(Shown(shot, area.x - 2, middle_y) != border, "one unit wide");
  });
  shot.Finish();
}

// Presses and releases the left button at (`x`, `y`) of the window.
void PressAt(Case &shot, double x, double y) {
  const RectF at{.x = x, .y = y, .width = 0, .height = 0};
  solibre::toolkit::testing::Click(shot.Joined().stage, at);
}

// Covers: canvas-slider R28: where the page is narrower than the bordered view,
// the view is 2 units narrower than the page allows.
void TestTheBorderedViewNarrowsWithThePage() {
  constexpr SizeD kLeast{.width = 360, .height = 480};
  // The window less the page's padding on each side.
  constexpr double kPageAllows = 312;
  Case shot(1, kIcons, kLeast);
  shot.Step([&shot] {
    const std::uint32_t view = ParentOf(shot.Loop(), AreaNode(shot));
    Expect(InWindow(shot, ParentOf(shot.Loop(), view)).width == kPageAllows,
           "the frame");
    Expect(InWindow(shot, view).width == kPageAllows - 2, "the view");
  });
  shot.Finish();
}

// Covers: canvas-slider R28: a press on the border reaches the area not at all.
void TestAPressOnTheBorderReachesNothing() {
  Case shot(1, kIcons, kTall);
  RectF area;
  shot.Focus();
  shot.Step([&] {
    area = InWindow(shot, AreaNode(shot));
    PressAt(shot, area.x - 0.5, area.y + 50);
  });
  shot.Step([&] {
    Expect(Shown(shot, area.x - 0.5, area.y + 50) ==
               ThemeColor(shot, ColourRole::kFieldBorder),
           "the border");
  });
  shot.Finish();

  Expect(TextNode(shot.Loop(), "Pointer: left at -1, 50") == 0);
}

// Covers: canvas-slider R28: a press draws the picture pixel under it, at each
// of the area's edges.
void TestAPressDrawsWhereItLandsUpToTheEdges() {
  constexpr std::uint32_t kBlack = 0;
  Case shot(1, kIcons, kTall);
  RectF area;
  double left = 0;
  double top = 0;
  double right = 0;
  double bottom = 0;
  shot.Focus();
  shot.Step([&] {
    area = InWindow(shot, AreaNode(shot));
    left = area.x + 0.5;
    top = area.y + 0.5;
    right = area.x + area.width - 0.5;
    bottom = area.y + area.height - 0.5;
    PressAt(shot, left, top);
  });
  shot.Step([&] { PressAt(shot, right, top); });
  shot.Step([&] { PressAt(shot, left, bottom); });
  shot.Step([&] { PressAt(shot, right, bottom); });
  shot.Step([&] {
    Expect(Shown(shot, left, top) == kBlack, "top left");
    Expect(Shown(shot, right, top) == kBlack, "top right");
    Expect(Shown(shot, left, bottom) == kBlack, "bottom left");
    Expect(Shown(shot, right, bottom) == kBlack, "bottom right");
    Expect(Shown(shot, left + 1, top) != kBlack, "one pixel");
  });
  shot.Finish();

  Expect(TextNode(shot.Loop(), "Pointer: left at 319, 199") != 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestABorderFramesTheDrawingArea();
  TestTheBorderedViewNarrowsWithThePage();
  TestAPressOnTheBorderReachesNothing();
  TestAPressDrawsWhereItLandsUpToTheEdges();
  return check_status();
}
