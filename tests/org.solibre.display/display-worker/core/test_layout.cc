// Covers: toolkit-demo R12, R13, R65
//
// The layout of a tree whose boxes are `none` placed: each child at its `x`
// and `y` inside its parent's padding, an `auto` size taking the content size
// of its kind, and a root that is the window's content box.
#include "core/layout.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "core/scene_tree.h"
#include "drawing/geometry.h"
#include "protocol/app.h"

// The numbers are the cases' boxes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Layout;
using solibre::display::LayOut;
using solibre::display::RectF;
using solibre::display::SceneTrees;
using solibre::display::SizeD;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;

// A window 1 of 200 by 100 and the layout of what the app made of it.
class Fixture {
 public:
  Fixture() : trees_(1) {
    Add(app::CreateWindow{1, "t", 200, 100, 64, 64, false});
  }

  void Node(std::uint32_t node, std::uint32_t parent, app::NodeKind kind) {
    Add(app::NodeAdd{1, node, parent, kind, 0, 0});
  }

  // A box or region at (x, y) of w by h, -1 being auto.
  void Place(std::uint32_t node, app::NodeKind kind, int x, int y, int w, int h,
             const std::string &padding = "0") {
    Node(node, 0, kind);
    Set(node, kind, x, y, w, h, padding);
  }

  void Set(std::uint32_t node, app::NodeKind kind, int x, int y, int w, int h,
           const std::string &padding = "0") {
    app::Item item;
    item.x = x;
    item.y = y;
    item.width = w;
    item.height = h;
    if (kind == app::NodeKind::kRegion) {
      Add(app::SetRegion{1, node, item});
      return;
    }
    app::SetBox box;
    box.window = 1;
    box.node = node;
    box.item = item;
    box.container.padding_left = padding;
    box.container.padding_top = padding;
    box.container.padding_right = padding;
    box.container.padding_bottom = padding;
    Add(box);
  }

  void AddUnder(std::uint32_t node, std::uint32_t parent, app::NodeKind kind,
                int x, int y, int w, int h) {
    Node(node, parent, kind);
    Set(node, kind, x, y, w, h);
  }

  // A surface of w by h pixels, at the origin, with its size auto.
  void AddSurface(std::uint32_t node, std::uint32_t w, std::uint32_t h) {
    app::SetSurface surface;
    surface.window = 1;
    surface.node = node;
    surface.pixels.bytes = w * h * 4;
    surface.pixel_width = w;
    surface.pixel_height = h;
    surface.stride = w * 4;
    const auto pixels = std::make_shared<const std::vector<std::uint32_t>>(
        std::size_t{w} * h, 0U);
    Expect(trees_.Apply(std::move(surface), pixels).has_value());
  }

  [[nodiscard]] Layout Laid() {
    (void)trees_.Commit();
    const auto &tree = trees_.Committed(1)->tree;
    return LayOut(tree, SizeD{200, 100});
  }

  template <typename Message>
  void Add(Message message) {
    Expect(trees_.Apply(std::move(message)).has_value());
  }

 private:
  SceneTrees trees_;
};

bool Is(const Layout &layout, std::uint32_t node, RectF want) {
  const auto box = layout.Box(node);
  return box && box->x == want.x && box->y == want.y &&
         box->width == want.width && box->height == want.height;
}

void TestTheRootIsTheContentBoxWhateverItsOwnSize() {
  Fixture fixture;
  fixture.Set(0, app::NodeKind::kBox, 7, 8, 9, 10);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 0, {0, 0, 200, 100}));
}

void TestAChildIsAtItsPlaceFromItsParentsTopLeftAtItsSize() {
  Fixture fixture;
  fixture.Place(5, app::NodeKind::kBox, 10, 20, 50, 40);
  fixture.AddUnder(6, 5, app::NodeKind::kRegion, 3, 4, 20, 10);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 5, {10, 20, 50, 40}));
  Expect(Is(layout, 6, {13, 24, 20, 10}));
}

void TestAChildIsPlacedInsideItsParentsPadding() {
  Fixture fixture;
  fixture.Place(5, app::NodeKind::kBox, 10, 20, 50, 40, "6");
  fixture.AddUnder(6, 5, app::NodeKind::kRegion, 3, 4, 20, 10);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 6, {19, 30, 20, 10}));
}

void TestAnAutoSizeIsTheFurthestEdgesOfTheChildrenPlusPadding() {
  Fixture fixture;
  fixture.Place(5, app::NodeKind::kBox, 10, 20, -1, -1, "2");
  fixture.AddUnder(6, 5, app::NodeKind::kRegion, 3, 4, 20, 10);
  fixture.AddUnder(7, 5, app::NodeKind::kRegion, 30, 1, 5, 50);
  const Layout layout = fixture.Laid();
  // Right edge 35 and bottom edge 51, plus padding of 2 on all four sides.
  Expect(Is(layout, 5, {10, 20, 39, 55}));
}

void TestAnAutoSizeOfABoxWithoutChildrenIsItsPaddingAlone() {
  Fixture fixture;
  fixture.Place(5, app::NodeKind::kBox, 0, 0, -1, -1, "4");
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 5, {0, 0, 8, 8}));
}

void TestAnExplicitSizeWinsOverTheContentSize() {
  Fixture fixture;
  fixture.Place(5, app::NodeKind::kBox, 0, 0, 12, -1);
  fixture.AddUnder(6, 5, app::NodeKind::kRegion, 0, 0, 30, 9);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 5, {0, 0, 12, 9}));
}

void TestARegionIsZeroByZeroAndASurfaceItsPixelsInUnits() {
  Fixture fixture;
  fixture.Place(5, app::NodeKind::kRegion, 4, 5, -1, -1);
  fixture.Node(6, 0, app::NodeKind::kSurface);
  fixture.AddSurface(6, 3, 2);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 5, {4, 5, 0, 0}));
  Expect(Is(layout, 6, {0, 0, 3, 2}));
}

void TestEveryNodeOfATreeHasABoxAndAMissingOneHasNone() {
  Fixture fixture;
  fixture.Place(5, app::NodeKind::kBox, 1, 1, 5, 5);
  const Layout layout = fixture.Laid();
  Expect(layout.Ids().size() == 2);
  Expect(!layout.Box(9).has_value());
}

void TestADeepTreeAccumulatesItsParentsPlaces() {
  Fixture fixture;
  fixture.Place(1, app::NodeKind::kBox, 1, 2, 100, 50);
  fixture.AddUnder(2, 1, app::NodeKind::kBox, 3, 4, 60, 30);
  fixture.AddUnder(3, 2, app::NodeKind::kBox, 5, 6, 20, 10);
  fixture.AddUnder(4, 3, app::NodeKind::kRegion, 7, 8, 2, 2);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 4, {16, 20, 2, 2}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheRootIsTheContentBoxWhateverItsOwnSize();
  TestAChildIsAtItsPlaceFromItsParentsTopLeftAtItsSize();
  TestAChildIsPlacedInsideItsParentsPadding();
  TestAnAutoSizeIsTheFurthestEdgesOfTheChildrenPlusPadding();
  TestAnAutoSizeOfABoxWithoutChildrenIsItsPaddingAlone();
  TestAnExplicitSizeWinsOverTheContentSize();
  TestARegionIsZeroByZeroAndASurfaceItsPixelsInUnits();
  TestEveryNodeOfATreeHasABoxAndAMissingOneHasNone();
  TestADeepTreeAccumulatesItsParentsPlaces();
  return check_status();
}
