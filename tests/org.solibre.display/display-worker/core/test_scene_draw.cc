// Covers: scene-workers R25, R26, R36
//
// A window's tree as a draw list: the background, each kind of node, the
// order they draw in, the clips of boxes that clip, and the device pixels a
// node can touch.
#include "core/scene_draw.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../../drawing/fixtures.h"
#include "../../expect.h"
#include "core/scene_tree.h"
#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "protocol/app.h"

// The numbers are the cases' boxes, scales and colours.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Colour;
using solibre::display::ColourRole;
using solibre::display::DrawGlyphs;
using solibre::display::DrawImage;
using solibre::display::DrawList;
using solibre::display::DrawWindow;
using solibre::display::FillRect;
using solibre::display::FillRoundedRect;
using solibre::display::PixelRect;
using solibre::display::SceneTrees;
using solibre::display::StrokeRoundedRect;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::protocol::app::NodeKind;
using solibre::display::testing::Expect;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::kSampleBodyId;
using solibre::display::testing::kSampleTitleId;
using solibre::display::testing::SampleColour;
using solibre::display::testing::SampleTheme;
namespace app = solibre::display::protocol::app;

// The sample theme's colour token for index i, in the light variant, which
// the role of the same index also names.
std::string Token(int index) { return "c" + std::to_string(index); }
Colour LightToken(int index) {
  return {static_cast<std::uint8_t>(10 + index),
          static_cast<std::uint8_t>(20 + index),
          static_cast<std::uint8_t>(30 + index), 255};
}

// A window of trees: window 1, 100 by 80, shown.
struct Scene {
  Scene() : trees_(1) {
    Expect(trees_.Apply(app::CreateWindow{1, "t", 100, 80}).has_value());
  }

  void Add(std::uint32_t node, std::uint32_t parent, NodeKind kind) {
    Expect(trees_.Apply(app::NodeAdd{1, node, parent, kind}).has_value());
  }
  void Box(std::uint32_t node, int x, int y, int w, int h,
           const std::string &fill = "", const std::string &border = "",
           std::uint8_t border_width = 0, bool clip = false,
           const std::string &radius = "") {
    app::SetBox box;
    box.window = 1;
    box.node = node;
    box.x = x;
    box.y = y;
    box.width = w;
    box.height = h;
    box.fill = fill;
    box.border = border;
    box.border_width = border_width;
    box.clip = clip;
    box.radius = radius;
    Expect(trees_.Apply(box).has_value());
  }
  void Text(std::uint32_t node, int x, int y, int w, int h, std::string text,
            const std::string &font, const std::string &colour,
            app::TextAlign align = app::TextAlign::kStart) {
    app::SetText message;
    message.window = 1;
    message.node = node;
    message.x = x;
    message.y = y;
    message.width = w;
    message.height = h;
    message.text = std::move(text);
    message.font = font;
    message.colour = colour;
    message.align = align;
    Expect(trees_.Apply(message).has_value());
  }

  const solibre::display::Tree &Tree() {
    (void)trees_.Commit();
    return trees_.Committed(1)->tree;
  }

  DrawList Draw(double scale = 1, Variant variant = Variant::kLight,
                const Theme &theme = SampleTheme()) {
    FakeShaper shaper(scale);
    DrawList list;
    DrawWindow(list, Tree(), theme, variant, shaper, scale);
    return list;
  }

  /// The trees, for a message the helpers don't make.
  SceneTrees &Trees() { return trees_; }

 private:
  SceneTrees trees_;
};

template <typename Command>
const Command &At(const DrawList &list, std::size_t index) {
  static const Command kNone{};
  const Command *found =
      index < list.size() ? std::get_if<Command>(&list.at(index)) : nullptr;
  return found == nullptr ? kNone : *found;
}

void TestAWindowWithNoLookIsItsBackgroundAlone() {
  Scene scene;
  const DrawList list = scene.Draw();
  Expect(list.size() == 1);
  const auto &background = At<FillRect>(list, 0);
  Expect(background.rect.x == 0);
  Expect(background.rect.y == 0);
  Expect(background.rect.width == 100);
  Expect(background.rect.height == 80);
  Expect(background.colour ==
         SampleColour(ColourRole::kWindowBackground, Variant::kLight));
  Expect(!background.clip.has_value());
}

void TestTheBackgroundIsOpaqueAndInTheVariant() {
  Scene scene;
  Theme theme = SampleTheme();
  theme.light["c14"].alpha = 10;
  Expect(At<FillRect>(scene.Draw(1, Variant::kLight, theme), 0).colour.alpha ==
         255);
  Expect(At<FillRect>(scene.Draw(1, Variant::kDark), 0).colour ==
         SampleColour(ColourRole::kWindowBackground, Variant::kDark));
}

void TestTheBackgroundCoversTheBufferAtTheScale() {
  Scene scene;
  const DrawList list = scene.Draw(1.5);
  const auto &background = At<FillRect>(list, 0);
  Expect(background.rect.width == 150);
  Expect(background.rect.height == 120);
}

void TestTheRootBoxFillsTheWholeBufferEvenAtAFractionalScale() {
  Scene scene;
  scene.Box(0, 7, 7, 7, 7, "card.fill");
  const DrawList list = scene.Draw(1.5);
  Expect(list.size() == 2);
  const auto &fill = At<FillRoundedRect>(list, 1);
  Expect(fill.rect.x == 0);
  Expect(fill.rect.width == 150);
  Expect(fill.rect.height == 120);
  Expect(fill.colour == SampleColour(ColourRole::kCardFill, Variant::kLight));
}

void TestABoxDrawsItsFillThenItsBorderInsideItsBox() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Box(5, 10, 20, 30, 40, Token(3), Token(4), 2, false, "card.radius");
  const DrawList list = scene.Draw();
  Expect(list.size() == 3);
  const auto &fill = At<FillRoundedRect>(list, 1);
  Expect(fill.rect.x == 10);
  Expect(fill.rect.y == 20);
  Expect(fill.rect.width == 30);
  Expect(fill.rect.height == 40);
  Expect(fill.radius == 12);
  Expect(fill.colour == LightToken(3));
  const auto &border = At<StrokeRoundedRect>(list, 2);
  Expect(border.rect.x == 10);
  Expect(border.radius == 12);
  Expect(border.width == 2);
  Expect(border.colour == LightToken(4));
}

void TestABoxIsDrawnAtTheScale() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Box(5, 10, 20, 30, 40, Token(3), Token(4), 2, false, "card.radius");
  const DrawList list = scene.Draw(2);
  const auto &fill = At<FillRoundedRect>(list, 1);
  Expect(fill.rect.x == 20);
  Expect(fill.rect.y == 40);
  Expect(fill.rect.width == 60);
  Expect(fill.rect.height == 80);
  Expect(fill.radius == 24);
  Expect(At<StrokeRoundedRect>(list, 2).width == 4);
}

void TestATransparentFillOrBorderOrNoBorderWidthDrawsNothing() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Box(5, 10, 20, 30, 40, "", "nothing", 3);
  Expect(scene.Draw().size() == 1);
  scene.Box(5, 10, 20, 30, 40, "#11223300", Token(4), 0);
  Expect(scene.Draw().size() == 1);
}

void TestAFillWithTheBorderOfNoWidthDrawsTheFillAlone() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Box(5, 10, 20, 30, 40, "#112233", Token(4), 0);
  const DrawList list = scene.Draw();
  Expect(list.size() == 2);
  Expect(At<FillRoundedRect>(list, 1).colour == (Colour{17, 34, 51, 255}));
}

void TestParentsDrawBeforeTheirChildrenAndSiblingsInOrder() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Add(6, 5, NodeKind::kBox);
  scene.Add(7, 0, NodeKind::kBox);
  scene.Add(8, 5, NodeKind::kBox);
  scene.Box(5, 0, 0, 50, 50, Token(1));
  scene.Box(6, 1, 1, 5, 5, Token(2));
  scene.Box(7, 0, 0, 50, 50, Token(3));
  scene.Box(8, 2, 2, 5, 5, Token(4));
  const DrawList list = scene.Draw();
  Expect(list.size() == 5);
  // 5, then its children 6 and 8, then 7.
  Expect(At<FillRoundedRect>(list, 1).colour == LightToken(1));
  Expect(At<FillRoundedRect>(list, 2).colour == LightToken(2));
  Expect(At<FillRoundedRect>(list, 3).colour == LightToken(4));
  Expect(At<FillRoundedRect>(list, 4).colour == LightToken(3));
}

void TestABoxThatClipsClipsItsChildrenToItsBoxAndNotItself() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Add(6, 5, NodeKind::kBox);
  scene.Add(7, 0, NodeKind::kBox);
  scene.Box(5, 10, 10, 20, 20, Token(1), "", 0, true);
  scene.Box(6, 5, 5, 50, 50, Token(2));
  scene.Box(7, 0, 0, 5, 5, Token(3));
  const DrawList list = scene.Draw();
  Expect(!At<FillRoundedRect>(list, 1).clip.has_value());
  Expect(At<FillRoundedRect>(list, 2).clip == (PixelRect{10, 10, 20, 20}));
  // The next sibling is outside it.
  Expect(!At<FillRoundedRect>(list, 3).clip.has_value());
}

void TestABoxThatDoesNotClipLeavesItsChildrenUnclipped() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Add(6, 5, NodeKind::kBox);
  scene.Box(5, 10, 10, 20, 20, Token(1));
  scene.Box(6, 5, 5, 50, 50, Token(2));
  Expect(!At<FillRoundedRect>(scene.Draw(), 2).clip.has_value());
}

void TestNestedClipsMeetInTheirIntersectionAtTheScale() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Add(6, 5, NodeKind::kBox);
  scene.Add(7, 6, NodeKind::kBox);
  scene.Box(5, 10, 10, 20, 20, "", "", 0, true);
  scene.Box(6, 5, 5, 50, 50, "", "", 0, true);
  scene.Box(7, 0, 0, 100, 100, Token(2));
  Expect(At<FillRoundedRect>(scene.Draw(), 1).clip ==
         (PixelRect{15, 15, 15, 15}));
  // At 1.5 the outer box is (15, 15, 30, 30) and the inner (22.5, 22.5, 75,
  // 75), each rounded out before they meet.
  Expect(At<FillRoundedRect>(scene.Draw(1.5), 1).clip ==
         (PixelRect{22, 22, 23, 23}));
}

void TestATextIsOneLineInItsBoxAtItsFontAndColour() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kText);
  scene.Text(5, 5, 6, 40, 20, "hi", "font.title", Token(1));
  FakeShaper shaper;
  DrawList list;
  solibre::display::DrawWindow(list, scene.Tree(), SampleTheme(),
                               Variant::kLight, shaper, 1);
  const auto &glyphs = At<DrawGlyphs>(list, 1);
  Expect(shaper.Calls().size() == 1);
  Expect(shaper.Calls().at(0).first == kSampleTitleId);
  Expect(shaper.Calls().at(0).second == "hi");
  Expect(glyphs.colour == LightToken(1));
  // The line is 20 high in a box 20 high: the baseline is the ascender down.
  Expect(glyphs.origin.x == 5);
  Expect(glyphs.origin.y == 6 + 16);
  Expect(glyphs.clip == (PixelRect{5, 6, 40, 20}));
}

void TestACentredTextCentresItsAdvanceInItsBox() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kText);
  scene.Text(5, 5, 6, 40, 20, "hi", "font.body", Token(1),
             app::TextAlign::kCentre);
  const DrawList list = scene.Draw();
  const auto &glyphs = At<DrawGlyphs>(list, 1);
  // Two glyphs of 10 pixels in a box 40 wide.
  Expect(glyphs.origin.x == 5 + 10);
}

void TestATextOfAnyFontTokenAndAnUnknownOneIsShapedInTheBodyFont() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kText);
  scene.Add(6, 0, NodeKind::kText);
  scene.Text(5, 0, 0, 40, 20, "a", "window-title", Token(1));
  scene.Text(6, 0, 20, 40, 20, "b", "no such font", Token(1));
  FakeShaper shaper;
  DrawList list;
  DrawWindow(list, scene.Tree(), SampleTheme(), Variant::kLight, shaper, 1);
  Expect(shaper.Calls().size() == 2);
  Expect(shaper.Calls().at(0).first == 2);
  Expect(shaper.Calls().at(1).first == kSampleBodyId);
}

void TestATextWithNothingToShowOrNoColourDrawsNothing() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kText);
  scene.Add(6, 0, NodeKind::kText);
  scene.Text(5, 0, 0, 40, 20, "", "font.body", Token(1));
  scene.Text(6, 0, 20, 40, 20, "x", "font.body", "nothing");
  Expect(scene.Draw().size() == 1);
}

void TestATextInAClippingBoxIsCutToTheBoxAndTheClip() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Add(6, 5, NodeKind::kText);
  scene.Box(5, 0, 0, 10, 10, "", "", 0, true);
  scene.Text(6, 5, 5, 40, 20, "hi", "font.body", Token(1));
  Expect(At<DrawGlyphs>(scene.Draw(), 1).clip == (PixelRect{5, 5, 5, 5}));
}

void TestASurfaceIsItsPixelsScaledToItsBox() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kSurface);
  const auto pixels =
      std::make_shared<const std::vector<std::uint32_t>>(8, 0xAB);
  app::SetSurface message;
  message.window = 1;
  message.node = 5;
  message.x = 10;
  message.y = 10;
  message.width = 16;
  message.height = 8;
  message.pixels.bytes = 32;
  message.pixel_width = 4;
  message.pixel_height = 2;
  message.stride = 16;
  Expect(scene.Trees().Apply(std::move(message), pixels).has_value());
  const DrawList list = scene.Draw();
  const auto &image = At<DrawImage>(list, 1);
  Expect(image.source.width == 4);
  Expect(image.source.height == 2);
  Expect(image.source.stride == 4);
  Expect(image.source.pixels.data() == pixels->data());
  Expect(image.dest == (PixelRect{10, 10, 16, 8}));
  Expect(!image.clip.has_value());
  // At 1.5 its edges round to pixels: 15 to 39, 15 to 27.
  Expect(At<DrawImage>(scene.Draw(1.5), 1).dest == (PixelRect{15, 15, 24, 12}));
}

void TestASurfaceWithNoPixelsAndARegionDrawNothing() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kSurface);
  scene.Add(6, 0, NodeKind::kRegion);
  Expect(scene.Draw().size() == 1);
}

void TestTheBoundsOfANodeAreItsBoxRoundedOutInDevicePixels() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Box(5, 10, 20, 30, 40);
  scene.Add(6, 5, NodeKind::kBox);
  scene.Box(6, 1, 1, 1, 1);
  const auto &tree = scene.Tree();
  Expect(solibre::display::NodeBounds(tree, 5, 1) ==
         (PixelRect{10, 20, 30, 40}));
  // Node 6 is at (11, 21), 1 by 1: 16.5 to 18 across at 1.5, 31.5 to 33 down.
  Expect(solibre::display::NodeBounds(tree, 6, 1.5) ==
         (PixelRect{16, 31, 2, 2}));
  Expect(solibre::display::NodeBounds(tree, 99, 1).Empty());
}

void TestTheDamageOfAChangeIsEachNodesOldAndNewBoxRoundedOut() {
  using solibre::display::ChangeDamage;
  using solibre::display::ChangedWindow;
  using solibre::display::NodeChange;
  ChangedWindow changed;
  changed.nodes.push_back({5, {10, 10, 5, 5}, {30, 10, 5, 5}});
  // A node that is new has no old box, and a removed one no new box.
  changed.nodes.push_back({6, {}, {50, 50, 2, 2}});
  changed.nodes.push_back({7, {70, 70, 3, 3}, {}});
  const solibre::display::Region damage = ChangeDamage(changed, 1);
  Expect(damage.Rects().size() == 4);
  Expect(damage.Covers(PixelRect{10, 10, 5, 5}));
  Expect(damage.Covers(PixelRect{30, 10, 5, 5}));
  Expect(damage.Covers(PixelRect{50, 50, 2, 2}));
  Expect(damage.Covers(PixelRect{70, 70, 3, 3}));
  Expect(damage.Area() == 25 + 25 + 4 + 9);
  Expect(ChangeDamage(changed, 2).Covers(PixelRect{20, 20, 10, 10}));
  Expect(ChangeDamage(ChangedWindow{}, 1).Empty());
}

void TestTheRootsBoundsAreTheBuffer() {
  Scene scene;
  const auto &tree = scene.Tree();
  Expect(solibre::display::NodeBounds(tree, 0, 1) ==
         (PixelRect{0, 0, 100, 80}));
  Expect(solibre::display::NodeBounds(tree, 0, 1.5) ==
         (PixelRect{0, 0, 150, 120}));
  Expect(solibre::display::BufferSize(tree, 2) == (PixelRect{0, 0, 200, 160}));
}

void TestTheDeviceBoundsOfABoxAreItsScaledBoxRoundedOut() {
  using solibre::display::DeviceBounds;
  Expect(DeviceBounds({1, 1, 1, 1}, 1.5) == (PixelRect{1, 1, 2, 2}));
  Expect(DeviceBounds({10, 20, 30, 40}, 2) == (PixelRect{20, 40, 60, 80}));
  Expect(DeviceBounds({}, 2).Empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAWindowWithNoLookIsItsBackgroundAlone();
  TestTheBackgroundIsOpaqueAndInTheVariant();
  TestTheBackgroundCoversTheBufferAtTheScale();
  TestTheRootBoxFillsTheWholeBufferEvenAtAFractionalScale();
  TestABoxDrawsItsFillThenItsBorderInsideItsBox();
  TestABoxIsDrawnAtTheScale();
  TestATransparentFillOrBorderOrNoBorderWidthDrawsNothing();
  TestAFillWithTheBorderOfNoWidthDrawsTheFillAlone();
  TestParentsDrawBeforeTheirChildrenAndSiblingsInOrder();
  TestABoxThatClipsClipsItsChildrenToItsBoxAndNotItself();
  TestABoxThatDoesNotClipLeavesItsChildrenUnclipped();
  TestNestedClipsMeetInTheirIntersectionAtTheScale();
  TestATextIsOneLineInItsBoxAtItsFontAndColour();
  TestACentredTextCentresItsAdvanceInItsBox();
  TestATextOfAnyFontTokenAndAnUnknownOneIsShapedInTheBodyFont();
  TestATextWithNothingToShowOrNoColourDrawsNothing();
  TestATextInAClippingBoxIsCutToTheBoxAndTheClip();
  TestASurfaceIsItsPixelsScaledToItsBox();
  TestASurfaceWithNoPixelsAndARegionDrawNothing();
  TestTheBoundsOfANodeAreItsBoxRoundedOutInDevicePixels();
  TestTheDamageOfAChangeIsEachNodesOldAndNewBoxRoundedOut();
  TestTheRootsBoundsAreTheBuffer();
  TestTheDeviceBoundsOfABoxAreItsScaledBoxRoundedOut();
  return check_status();
}
