// Covers: scene-workers R25, R26, R36, toolkit-demo R14, R15, R24, R28, R29,
// R40, R72; system-settings R11, R20, R28
//
// A window's resolved frame as a draw list: the background, each kind of
// node, the order they draw in, the clips of boxes that clip, and only the
// nodes that meet the damage.
#include "core/scene_draw.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "core/frame.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "core/tokens.h"
#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "placed.h"
#include "protocol/app.h"
#include "rule_unicode.h"
#include "scene/text_layout.h"

// The numbers are the cases' boxes, scales and colours.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (a list of what the file uses)
using solibre::display::Colour;
using solibre::display::ColourRole;
using solibre::display::DrawFrame;
using solibre::display::DrawGlyphs;
using solibre::display::DrawImage;
using solibre::display::DrawList;
using solibre::display::FillPolygon;
using solibre::display::FillRect;
using solibre::display::FillRoundedRect;
using solibre::display::FrameInputs;
using solibre::display::PixelRect;
using solibre::display::PointF;
// jscpd:ignore-end
using solibre::display::Region;
using solibre::display::ResolvedFrame;
using solibre::display::ResolvedNode;
using solibre::display::SceneTrees;
using solibre::display::ScrollParts;
using solibre::display::StrokePolygon;
using solibre::display::StrokeRoundedRect;
using solibre::display::TextLayouter;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::protocol::app::NodeKind;
using solibre::display::testing::Added;
using solibre::display::testing::ColourToken;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::FixedWindow;
using solibre::display::testing::kSampleBodyId;
using solibre::display::testing::kSampleTitleId;
using solibre::display::testing::LightToken;
using solibre::display::testing::Placed;
using solibre::display::testing::RuleUnicode;
using solibre::display::testing::SampleColour;
using solibre::display::testing::SampleTheme;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;

// A window of trees: window 1, 100 by 80, shown.
struct Scene {
  Scene() : trees_(1) {
    Expect(trees_.Apply(FixedWindow(100, 80)).has_value());
  }

  void Add(std::uint32_t node, std::uint32_t parent, NodeKind kind) {
    Expect(trees_
               .Apply(app::NodeAdd{.window = 1,
                                   .node = node,
                                   .parent = parent,
                                   .kind = kind,
                                   .row = 0,
                                   .before = 0})
               .has_value());
  }
  void Box(std::uint32_t node, int x, int y, int w, int h,
           const std::string &fill = "", const std::string &border = "",
           std::uint8_t border_width = 0, bool clip = false,
           const std::string &radius = "", std::uint8_t corners = 15,
           std::uint8_t edges = 15) {
    auto box = Placed<app::SetBox>(node, x, y, w, h);
    box.container.radius_corners = corners;
    box.container.border_edges = edges;
    box.container.fill = fill;
    box.container.border = border;
    box.container.border_width = border_width;
    box.container.clip = clip;
    box.container.radius = radius;
    Expect(trees_.Apply(box).has_value());
  }
  void Text(std::uint32_t node, int x, int y, int w, int h, std::string text,
            const std::string &font, const std::string &colour,
            app::TextAlign align = app::TextAlign::kStart) {
    auto message = Placed<app::SetText>(node, x, y, w, h);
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

  /// The frame resolved at the scale, over `layouter`.
  ResolvedFrame Resolved(double scale, Variant variant, const Theme &theme,
                         TextLayouter &layouter) {
    // jscpd:ignore-start (each test lays out its own tree)
    const auto &tree = Tree();
    const solibre::display::Layout layout =
        solibre::display::LayOut(tree,
                                 {.width = static_cast<double>(tree.Width()),
                                  .height = static_cast<double>(tree.Height())},
                                 theme, layouter);
    ResolvedFrame frame;
    // jscpd:ignore-end
    solibre::display::ResolveFrame(FrameInputs{.tree = &tree,
                                               .layout = &layout,
                                               .theme = &theme,
                                               .variant = variant,
                                               .text = &layouter},
                                   frame);
    (void)scale;
    return frame;
  }

  /// The commands that draw the whole window, or only what meets `damage`.
  DrawList Draw(double scale = 1, Variant variant = Variant::kLight,
                const Theme &theme = SampleTheme(),
                std::optional<Region> damage = std::nullopt) {
    FakeShaper shaper(scale);
    RuleUnicode unicode;
    TextLayouter layouter(shaper, unicode, scale);
    const ResolvedFrame frame = Resolved(scale, variant, theme, layouter);
    DrawList list;
    DrawFrame(list, frame, damage ? *damage : Region(frame.content));
    return list;
  }

  /// The committed tree's layout at scale 1.
  solibre::display::Layout Laid() {
    const auto &tree = Tree();
    FakeShaper shaper;
    RuleUnicode unicode;
    TextLayouter layouter(shaper, unicode, 1);
    return solibre::display::LayOut(
        tree,
        {.width = static_cast<double>(tree.Width()),
         .height = static_cast<double>(tree.Height())},
        SampleTheme(), layouter);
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

// Box 5 at (10, 20) of 30 by 40, filled with token 3 and bordered with token 4
// 2 wide, with the card's radius.
void AddBorderedBox(Scene &scene) {
  scene.Add(5, 0, NodeKind::kBox);
  scene.Box(5, 10, 20, 30, 40, ColourToken(3), ColourToken(4), 2, false,
            "card.radius");
}

// Boxes 5 and 7 under the root, and box 6 under 5.
void AddNestedBoxes(Scene &scene) {
  scene.Add(5, 0, NodeKind::kBox);
  scene.Add(6, 5, NodeKind::kBox);
  scene.Add(7, 0, NodeKind::kBox);
}

void TestABoxDrawsItsFillThenItsBorderInsideItsBox() {
  Scene scene;
  AddBorderedBox(scene);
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

// Box 5 as `AddBorderedBox` makes it, with the wire's bits for the corners
// that are rounded and the edges that carry the border.
void AddShapedBox(Scene &scene, std::uint8_t corners, std::uint8_t edges) {
  scene.Add(5, 0, NodeKind::kBox);
  scene.Box(5, 10, 20, 30, 40, ColourToken(3), ColourToken(4), 2, false,
            "card.radius", corners, edges);
}

// jscpd:ignore-start (a short search of the points, as other tests make)
bool HasPoint(const std::vector<PointF> &points, double x, double y) {
  return std::ranges::any_of(points, [&](const PointF &point) {
    return std::abs(point.x - x) < 1e-6 && std::abs(point.y - y) < 1e-6;
  });
}
// jscpd:ignore-end

void TestABoxWithACornerOffFillsAPolygonWithThatCornerSquare() {
  // Covers: toolkit-polish R53, Q1
  Scene scene;
  constexpr std::uint8_t kAllButTopRight = 13;
  AddShapedBox(scene, kAllButTopRight, 15);

  const DrawList list = scene.Draw();

  const auto &fill = At<FillPolygon>(list, 1);
  Expect(fill.colour == LightToken(3));
  Expect(HasPoint(fill.points, 40, 20));
  Expect(!HasPoint(fill.points, 10, 20));
}

void TestABoxWithAnEdgeOffBordersOnlyTheEdgesThatAreOn() {
  // Covers: toolkit-polish R53, Q1
  Scene scene;
  constexpr std::uint8_t kTopOnly = 1;
  AddShapedBox(scene, 0, kTopOnly);

  const DrawList list = scene.Draw();

  Expect(list.size() == 3);
  Expect(At<FillPolygon>(list, 1).colour == LightToken(3));
  const auto &border = At<FillPolygon>(list, 2);
  Expect(border.colour == LightToken(4));
  Expect(HasPoint(border.points, 10, 20));
  Expect(HasPoint(border.points, 40, 22));
}

void TestABoxWithEveryCornerAndEdgeOnKeepsItsRoundedRectangles() {
  // Covers: toolkit-polish R53
  Scene scene;
  AddShapedBox(scene, 15, 15);

  const DrawList list = scene.Draw();

  Expect(list.size() == 3);
  Expect(At<FillRoundedRect>(list, 1).radius == 12);
  Expect(At<StrokeRoundedRect>(list, 2).radius == 12);
}

void TestABoxIsDrawnAtTheScale() {
  Scene scene;
  AddBorderedBox(scene);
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
  scene.Box(5, 10, 20, 30, 40, "#11223300", ColourToken(4), 0);
  Expect(scene.Draw().size() == 1);
}

void TestAFillWithTheBorderOfNoWidthDrawsTheFillAlone() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Box(5, 10, 20, 30, 40, "#112233", ColourToken(4), 0);
  const DrawList list = scene.Draw();
  Expect(list.size() == 2);
  Expect(At<FillRoundedRect>(list, 1).colour ==
         (Colour{.red = 17, .green = 34, .blue = 51, .alpha = 255}));
}

void TestParentsDrawBeforeTheirChildrenAndSiblingsInOrder() {
  Scene scene;
  AddNestedBoxes(scene);
  scene.Add(8, 5, NodeKind::kBox);
  scene.Box(5, 0, 0, 50, 50, ColourToken(1));
  scene.Box(6, 1, 1, 5, 5, ColourToken(2));
  scene.Box(7, 0, 0, 50, 50, ColourToken(3));
  scene.Box(8, 2, 2, 5, 5, ColourToken(4));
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
  AddNestedBoxes(scene);
  scene.Box(5, 10, 10, 20, 20, ColourToken(1), "", 0, true);
  scene.Box(6, 5, 5, 50, 50, ColourToken(2));
  scene.Box(7, 0, 0, 5, 5, ColourToken(3));
  const DrawList list = scene.Draw();
  Expect(At<FillRoundedRect>(list, 1).clip ==
         (PixelRect{.x = 0, .y = 0, .width = 100, .height = 80}));
  Expect(At<FillRoundedRect>(list, 2).clip ==
         (PixelRect{.x = 10, .y = 10, .width = 20, .height = 20}));
  // The next sibling is outside it.
  Expect(At<FillRoundedRect>(list, 3).clip ==
         (PixelRect{.x = 0, .y = 0, .width = 100, .height = 80}));
}

void TestABoxThatDoesNotClipLeavesItsChildrenUnclipped() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Add(6, 5, NodeKind::kBox);
  scene.Box(5, 10, 10, 20, 20, ColourToken(1));
  scene.Box(6, 5, 5, 50, 50, ColourToken(2));
  Expect(At<FillRoundedRect>(scene.Draw(), 2).clip ==
         (PixelRect{.x = 0, .y = 0, .width = 100, .height = 80}));
}

void TestNestedClipsMeetInTheirIntersectionAtTheScale() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Add(6, 5, NodeKind::kBox);
  scene.Add(7, 6, NodeKind::kBox);
  scene.Box(5, 10, 10, 20, 20, "", "", 0, true);
  scene.Box(6, 5, 5, 50, 50, "", "", 0, true);
  scene.Box(7, 0, 0, 100, 100, ColourToken(2));
  Expect(At<FillRoundedRect>(scene.Draw(), 1).clip ==
         (PixelRect{.x = 15, .y = 15, .width = 15, .height = 15}));
  // At 1.5 the outer box is (15, 15, 30, 30) and the inner (22.5, 22.5, 75,
  // 75), each edge rounded to the nearest pixel before they meet.
  Expect(At<FillRoundedRect>(scene.Draw(1.5), 1).clip ==
         (PixelRect{.x = 23, .y = 23, .width = 22, .height = 22}));
}

// What `scene` draws at scale 1 in the sample theme, its texts shaped by
// `shaper`.
DrawList DrawShaping(Scene &scene, FakeShaper &shaper) {
  RuleUnicode unicode;
  TextLayouter layouter(shaper, unicode, 1);
  const ResolvedFrame frame =
      scene.Resolved(1, Variant::kLight, SampleTheme(), layouter);
  DrawList list;
  DrawFrame(list, frame, Region(frame.content));
  return list;
}

void TestATextIsOneLineInItsBoxAtItsFontAndColour() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kText);
  scene.Text(5, 5, 6, 40, 20, "hi", "font.title", ColourToken(1));
  FakeShaper shaper;
  const DrawList list = DrawShaping(scene, shaper);
  const auto &glyphs = At<DrawGlyphs>(list, 1);
  Expect(shaper.RunCalls().size() == 1);
  Expect(shaper.RunCalls().at(0).face.token == kSampleTitleId);
  Expect(shaper.RunCalls().at(0).text == "hi");
  Expect(glyphs.colour == LightToken(1));
  // The line is 20 high in a box 20 high: the baseline is the ascender down.
  Expect(glyphs.origin.x == 5);
  Expect(glyphs.origin.y == 6 + 16);
  Expect(glyphs.clip == (PixelRect{.x = 5, .y = 6, .width = 40, .height = 20}));
}

void TestACentredTextCentresItsAdvanceInItsBox() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kText);
  scene.Text(5, 5, 6, 40, 20, "hi", "font.body", ColourToken(1),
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
  scene.Text(5, 0, 0, 40, 20, "a", "window-title", ColourToken(1));
  scene.Text(6, 0, 20, 40, 20, "b", "no such font", ColourToken(1));
  FakeShaper shaper;
  const DrawList list = DrawShaping(scene, shaper);
  Expect(shaper.RunCalls().size() == 2);
  Expect(shaper.RunCalls().at(0).face.token == 2);
  Expect(shaper.RunCalls().at(1).face.token == kSampleBodyId);
}

void TestATextWithNothingToShowOrNoColourDrawsNothing() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kText);
  scene.Add(6, 0, NodeKind::kText);
  scene.Text(5, 0, 0, 40, 20, "", "font.body", ColourToken(1));
  scene.Text(6, 0, 20, 40, 20, "x", "font.body", "nothing");
  Expect(scene.Draw().size() == 1);
}

void TestATextInAClippingBoxIsCutToTheBoxAndTheClip() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Add(6, 5, NodeKind::kText);
  scene.Box(5, 0, 0, 10, 10, "", "", 0, true);
  scene.Text(6, 5, 5, 40, 20, "hi", "font.body", ColourToken(1));
  Expect(At<DrawGlyphs>(scene.Draw(), 1).clip ==
         (PixelRect{.x = 5, .y = 5, .width = 5, .height = 5}));
}

void TestOnlyTheNodesThatMeetTheDamageAreDrawn() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Box(5, 10, 10, 5, 5, ColourToken(1));
  scene.Add(7, 0, NodeKind::kBox);
  scene.Box(7, 70, 60, 3, 3, ColourToken(2));
  const DrawList near =
      scene.Draw(1, Variant::kLight, SampleTheme(),
                 Region(PixelRect{.x = 0, .y = 0, .width = 20, .height = 20}));
  Expect(near.size() == 2);
  Expect(At<FillRoundedRect>(near, 1).colour == LightToken(1));
  const DrawList both = scene.Draw(
      1, Variant::kLight, SampleTheme(),
      Region(PixelRect{.x = 14, .y = 14, .width = 58, .height = 47}));
  Expect(both.size() == 3);
  // Whatever the damage, the background is drawn: the renderer clips to it.
  Expect(scene.Draw(1, Variant::kLight, SampleTheme(), Region()).size() == 1);
}

// A `set-surface` of node 5 with pixels 4 by 2 shown in a box of 16 by 8 at
// 10, 10.
app::SetSurface FourByTwoSurface() {
  auto message = Placed<app::SetSurface>(5, 10, 10, 16, 8);
  message.pixels.bytes = 32;
  message.pixel_width = 4;
  message.pixel_height = 2;
  message.stride = 16;
  return message;
}

void TestASurfaceIsItsPixelsScaledToItsBox() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kSurface);
  const auto pixels =
      std::make_shared<const std::vector<std::uint32_t>>(8, 0xAB);
  auto message = FourByTwoSurface();
  Expect(scene.Trees().Apply(std::move(message), pixels).has_value());
  const DrawList list = scene.Draw();
  const auto &image = At<DrawImage>(list, 1);
  Expect(image.source.width == 4);
  Expect(image.source.height == 2);
  Expect(image.source.stride == 4);
  Expect(image.source.pixels.data() == pixels->data());
  Expect(image.dest == (PixelRect{.x = 10, .y = 10, .width = 16, .height = 8}));
  Expect(image.clip == (PixelRect{.x = 0, .y = 0, .width = 100, .height = 80}));
  // At 1.5 its edges round to pixels: 15 to 39, 15 to 27.
  Expect(At<DrawImage>(scene.Draw(1.5), 1).dest ==
         (PixelRect{.x = 15, .y = 15, .width = 24, .height = 12}));
}

// Covers: desktop R41: a surface with `alpha` is drawn as premultiplied
// ARGB8888 pixels, and one without as XRGB8888.
void TestASurfaceWithAlphaIsDrawnAsPremultipliedPixels() {
  for (const bool alpha : {false, true}) {
    Scene scene;
    scene.Add(5, 0, NodeKind::kSurface);
    auto message = FourByTwoSurface();
    message.alpha = alpha;
    Expect(scene.Trees()
               .Apply(std::move(message),
                      std::make_shared<const std::vector<std::uint32_t>>(
                          8, 0x80402010U))
               .has_value());
    Expect(At<DrawImage>(scene.Draw(), 1).source.premultiplied == alpha);
  }
}

void TestASurfaceWithNoPixelsAndARegionDrawNothing() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kSurface);
  scene.Add(6, 0, NodeKind::kRegion);
  Expect(scene.Draw().size() == 1);
}

void TestTheBoundsOfANodeAreItsBoxRoundedOutInDevicePixels() {
  using solibre::display::DeviceBounds;
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Box(5, 10, 20, 30, 40);
  scene.Add(6, 5, NodeKind::kBox);
  scene.Box(6, 1, 1, 1, 1);
  const solibre::display::Layout layout = scene.Laid();
  Expect(DeviceBounds(layout.Box(5).value_or(solibre::display::RectF{}), 1) ==
         (PixelRect{.x = 10, .y = 20, .width = 30, .height = 40}));
  // Node 6 is at (11, 21), 1 by 1: 16.5 to 18 across at 1.5, 31.5 to 33 down.
  Expect(DeviceBounds(layout.Box(6).value_or(solibre::display::RectF{}), 1.5) ==
         (PixelRect{.x = 16, .y = 31, .width = 2, .height = 2}));
  Expect(!layout.Box(99).has_value());
}

void TestTheRootsBoundsAreTheBuffer() {
  Scene scene;
  const auto &tree = scene.Tree();
  Expect(solibre::display::BufferSize(tree, 1) ==
         (PixelRect{.x = 0, .y = 0, .width = 100, .height = 80}));
  Expect(solibre::display::BufferSize(tree, 1.5) ==
         (PixelRect{.x = 0, .y = 0, .width = 150, .height = 120}));
  Expect(solibre::display::BufferSize(tree, 2) ==
         (PixelRect{.x = 0, .y = 0, .width = 200, .height = 160}));
}

void TestTheDeviceBoundsOfABoxAreItsScaledBoxRoundedOut() {
  using solibre::display::DeviceBounds;
  Expect(DeviceBounds({.x = 1, .y = 1, .width = 1, .height = 1}, 1.5) ==
         (PixelRect{.x = 1, .y = 1, .width = 2, .height = 2}));
  Expect(DeviceBounds({.x = 10, .y = 20, .width = 30, .height = 40}, 2) ==
         (PixelRect{.x = 20, .y = 40, .width = 60, .height = 80}));
  Expect(DeviceBounds({}, 2).Empty());
}

// Covers: toolkit-demo R42: a list draws its fill, then a box in the
// placeholder colour for each shown row its app has not built.
void TestAListDrawsAPlaceholderForEachShownRowItDoesNotHold() {
  Scene scene;
  scene.Add(1, 0, NodeKind::kList);
  auto list = Placed<app::SetList>(1, 0, 0, 100, 50);
  list.rows = 10;
  list.row_height = 20;
  list.container.fill = "card.fill";
  Expect(scene.Trees().Apply(list).has_value());
  Expect(scene.Trees().Apply(Added(2, NodeKind::kBox, 1, 1)).has_value());
  const DrawList drawn = scene.Draw();
  // The background, the list's fill, and rows 0 and 2 of the three shown.
  Expect(drawn.size() == 4);
  Expect(At<FillRoundedRect>(drawn, 1).colour ==
         SampleColour(ColourRole::kCardFill, Variant::kLight));
  const auto &first = At<FillRoundedRect>(drawn, 2);
  Expect(first.rect.y == 0 && first.rect.height == 20 &&
         first.rect.width == 100);
  Expect(first.colour ==
         SampleColour(ColourRole::kListRowPlaceholder, Variant::kLight));
  Expect(first.radius == 0);
  Expect(first.clip.has_value() && first.clip->height == 50);
  Expect(At<FillRoundedRect>(drawn, 3).rect.y == 40);
}

// A frame of a 100 by 80 window holding a button at (20, 20) of 40 by 20 that
// has a ring.
ResolvedFrame FrameWithARing(double scale) {
  ResolvedFrame frame;
  frame.scale = scale;
  frame.content = {.x = 0,
                   .y = 0,
                   .width = static_cast<int>(100 * scale),
                   .height = static_cast<int>(80 * scale)};
  ResolvedNode button;
  button.id = 1;
  button.kind = NodeKind::kButton;
  button.device = {.x = static_cast<int>(20 * scale),
                   .y = static_cast<int>(20 * scale),
                   .width = static_cast<int>(40 * scale),
                   .height = static_cast<int>(20 * scale)};
  button.clip = frame.content;
  button.visible = button.device;
  button.fill = LightToken(3);
  button.radius = 8 * scale;
  button.ring = {.x = static_cast<int>(18 * scale),
                 .y = static_cast<int>(18 * scale),
                 .width = static_cast<int>(44 * scale),
                 .height = static_cast<int>(24 * scale)};
  button.ring_colour = LightToken(7);
  button.ring_radius = 10 * scale;
  frame.nodes = {button};
  return frame;
}

void TestAFocusRingIsAStrokeTwoUnitsWideOutsideTheBoxDrawnAfterIt() {
  const ResolvedFrame frame = FrameWithARing(2);
  DrawList list;
  DrawFrame(list, frame, Region(frame.content));
  Expect(list.size() == 3);
  Expect(At<FillRoundedRect>(list, 1).colour == LightToken(3));
  const auto &ring = At<StrokeRoundedRect>(list, 2);
  Expect(ring.rect.x == 36 && ring.rect.y == 36);
  Expect(ring.rect.width == 88 && ring.rect.height == 48);
  Expect(ring.width == 4);
  Expect(ring.radius == 20);
  Expect(ring.colour == LightToken(7));
  Expect(ring.clip == frame.content);
}

void TestAFocusRingIsSquareAtACornerThatIsOff() {
  // Covers: toolkit-polish R53, Q1
  ResolvedFrame frame = FrameWithARing(2);
  frame.nodes.front().corners.top_left = false;
  DrawList list;
  DrawFrame(list, frame, Region(frame.content));

  const auto &ring = At<StrokePolygon>(list, 2);
  Expect(ring.width == 4);
  Expect(ring.colour == LightToken(7));
  // The ring's centre line is 2 device pixels inside its outer edge: square
  // at the top-left, rounded (radius 20 - 2) at the top-right.
  Expect(HasPoint(ring.points, 38, 38));
  Expect(HasPoint(ring.points, 38 + 84 - 18, 38));
  Expect(!HasPoint(ring.points, 38 + 84, 38));
}

// ----- The ring above its window's content (toolkit-polish R52).

// A filled box with the given id at (x, 30) of 30 by 20, cut to the content.
ResolvedNode FilledBox(std::uint32_t id, int x, int token,
                       const ResolvedFrame &frame) {
  ResolvedNode box;
  box.id = id;
  box.kind = NodeKind::kBox;
  box.device = {.x = x, .y = 30, .width = 30, .height = 20};
  box.clip = frame.content;
  box.visible = box.device;
  box.fill = LightToken(token);
  box.radius = 4;
  return box;
}

// Covers: toolkit-polish R52: the ring is drawn after every node of the
// content, a later sibling over it included, and before an overlaid node.
void TestAFocusRingIsDrawnAfterEveryNodeButAnOverlaidOne() {
  ResolvedFrame frame = FrameWithARing(1);
  const ResolvedNode later = FilledBox(2, 50, 4, frame);
  ResolvedNode overlaid = FilledBox(3, 10, 5, frame);
  overlaid.overlay_root = 3;
  ResolvedNode inside = FilledBox(4, 12, 6, frame);
  inside.overlay_root = 3;
  frame.nodes.push_back(later);
  frame.nodes.push_back(overlaid);
  frame.nodes.push_back(inside);
  DrawList list;
  DrawFrame(list, frame, Region(frame.content));
  // The background, node 1, node 2, the ring, then nodes 3 and 4.
  Expect(list.size() == 6);
  Expect(At<FillRoundedRect>(list, 1).colour == LightToken(3));
  Expect(At<FillRoundedRect>(list, 2).colour == LightToken(4));
  Expect(At<StrokeRoundedRect>(list, 3).colour == LightToken(7));
  Expect(At<FillRoundedRect>(list, 4).colour == LightToken(5));
  Expect(At<FillRoundedRect>(list, 5).colour == LightToken(6));
}

// ----- The tooltip (toolkit-showcase R47).

// A frame of a 100 by 80 window holding a box at (10, 10) of 30 by 20 filled
// with a token, and no tooltip.
ResolvedFrame FrameWithATooltipFreeNode() {
  ResolvedFrame frame;
  frame.content = {.x = 0, .y = 0, .width = 100, .height = 80};
  ResolvedNode box;
  box.id = 1;
  box.kind = NodeKind::kBox;
  box.device = {.x = 10, .y = 10, .width = 30, .height = 20};
  box.clip = frame.content;
  box.visible = box.device;
  box.fill = LightToken(3);
  frame.nodes = {box};
  return frame;
}

// Covers: toolkit-showcase R47: the tooltip is a draw item of the frame, drawn
// after every node and ring: its box with its fill, then its border, both cut
// to the window.
void TestTheTooltipIsDrawnLastAfterTheNodesAndRings() {
  ResolvedFrame frame = FrameWithATooltipFreeNode();
  frame.nodes.at(0).ring = {.x = 8, .y = 8, .width = 34, .height = 24};
  frame.nodes.at(0).ring_colour = LightToken(7);
  solibre::display::ResolvedTooltip tooltip;
  tooltip.box = {.x = 20, .y = 40, .width = 60, .height = 24};
  tooltip.radius = 4;
  tooltip.border_width = 1;
  tooltip.fill = LightToken(8);
  tooltip.border = LightToken(9);
  frame.tooltip = tooltip;
  DrawList list;
  DrawFrame(list, frame, Region(frame.content));
  // The background, the node's fill, its ring, then the tooltip.
  Expect(list.size() == 5);
  const auto &fill = At<FillRoundedRect>(list, 3);
  Expect(fill.rect.x == 20 && fill.rect.y == 40);
  Expect(fill.rect.width == 60 && fill.rect.height == 24);
  Expect(fill.radius == 4 && fill.colour == LightToken(8));
  Expect(fill.clip == frame.content);
  const auto &border = At<StrokeRoundedRect>(list, 4);
  Expect(border.width == 1 && border.colour == LightToken(9));
}

// Covers: toolkit-showcase R47: a frame with no tooltip draws none.
void TestAFrameWithNoTooltipDrawsNone() {
  const ResolvedFrame frame = FrameWithATooltipFreeNode();
  DrawList list;
  DrawFrame(list, frame, Region(frame.content));
  Expect(list.size() == 2);
}

// ----- Choices (toolkit-showcase R22, R23).

// A frame of a 100 by 80 window holding a choice at (10, 10) of 80 by 20 whose
// mark box is (10, 12) of 16 by 16, with the mark and the fill given.
ResolvedFrame FrameWithAChoice(ResolvedNode::ChoiceMark mark, Colour fill) {
  ResolvedFrame frame;
  frame.content = {.x = 0, .y = 0, .width = 100, .height = 80};
  ResolvedNode choice;
  choice.id = 1;
  choice.kind = NodeKind::kChoice;
  choice.device = {.x = 10, .y = 10, .width = 80, .height = 20};
  choice.clip = frame.content;
  choice.visible = choice.device;
  choice.fill = Colour{.red = 0, .green = 0, .blue = 0, .alpha = 0};
  choice.choice_box = {.x = 10, .y = 12, .width = 16, .height = 16};
  choice.choice_radius = 4;
  choice.choice_unit = 1;
  choice.choice_fill = fill;
  choice.choice_border = LightToken(4);
  choice.choice_mark_colour = LightToken(5);
  choice.choice_mark = mark;
  frame.nodes = {choice};
  return frame;
}

DrawList DrawAChoice(const ResolvedFrame &frame) {
  DrawList list;
  DrawFrame(list, frame, Region(frame.content));
  return list;
}

// Covers: toolkit-showcase R22: a choice draws only its mark box, a fill and
// then a 1-unit border always, and no fill of its own over its text.
void TestAChoiceDrawsItsMarkBoxFilledAndBorderedAndNothingElse() {
  const DrawList list = DrawAChoice(
      FrameWithAChoice(ResolvedNode::ChoiceMark::kNone, LightToken(3)));
  Expect(list.size() == 3);
  const auto &fill = At<FillRoundedRect>(list, 1);
  Expect(fill.rect.x == 10 && fill.rect.y == 12);
  Expect(fill.rect.width == 16 && fill.rect.height == 16);
  Expect(fill.radius == 4 && fill.colour == LightToken(3));
  const auto &border = At<StrokeRoundedRect>(list, 2);
  Expect(border.rect.x == 10 && border.rect.width == 16);
  Expect(border.width == 1 && border.colour == LightToken(4));
}

// Covers: toolkit-showcase R22, Stock widgets: a clear fill (a disabled
// choice) draws no fill, and its border stays.
void TestAClearFillIsNotDrawnAndTheBorderStays() {
  const DrawList list = DrawAChoice(
      FrameWithAChoice(ResolvedNode::ChoiceMark::kNone,
                       Colour{.red = 0, .green = 0, .blue = 0, .alpha = 0}));
  Expect(list.size() == 2);
  Expect(At<StrokeRoundedRect>(list, 1).colour == LightToken(4));
}

// Covers: toolkit-showcase R22: a check is two 2-unit strokes of two points,
// not a closed polygon; a dash a 8 by 2 box; a dot 6 units across.
void TestTheMarksAreTwoStrokesADashAndADot() {
  const DrawList check = DrawAChoice(
      FrameWithAChoice(ResolvedNode::ChoiceMark::kCheck, LightToken(3)));
  Expect(check.size() == 5);
  const auto &short_stroke = At<StrokePolygon>(check, 3);
  Expect(short_stroke.points.size() == 2);
  const auto at = [](const StrokePolygon &stroke, std::size_t index) {
    return index < stroke.points.size()
               ? stroke.points[index]
               : solibre::display::PointF{.x = -1, .y = -1};
  };
  Expect(at(short_stroke, 0).x == 14 && at(short_stroke, 0).y == 20.5);
  Expect(at(short_stroke, 1).x == 17 && at(short_stroke, 1).y == 23.5);
  Expect(short_stroke.width == 2 && short_stroke.colour == LightToken(5));
  const auto &long_stroke = At<StrokePolygon>(check, 4);
  Expect(long_stroke.points.size() == 2);
  Expect(at(long_stroke, 0).x == 17 && at(long_stroke, 1).x == 22);
  const DrawList dash = DrawAChoice(
      FrameWithAChoice(ResolvedNode::ChoiceMark::kDash, LightToken(3)));
  Expect(dash.size() == 4);
  const auto &bar = At<FillRect>(dash, 3);
  Expect(bar.rect.x == 14 && bar.rect.y == 19);
  Expect(bar.rect.width == 8 && bar.rect.height == 2);
  Expect(bar.colour == LightToken(5));
  const DrawList dot = DrawAChoice(
      FrameWithAChoice(ResolvedNode::ChoiceMark::kDot, LightToken(3)));
  Expect(dot.size() == 4);
  const auto &disc = At<FillRoundedRect>(dot, 3);
  Expect(disc.rect.x == 15 && disc.rect.y == 17);
  Expect(disc.rect.width == 6 && disc.rect.height == 6 && disc.radius == 3);
  Expect(disc.colour == LightToken(5));
}

// Covers: toolkit-showcase R22: a choice's ring goes round its mark box.
void TestAChoicesRingGoesRoundItsMarkBox() {
  ResolvedFrame frame =
      FrameWithAChoice(ResolvedNode::ChoiceMark::kNone, LightToken(3));
  ResolvedNode &choice = frame.nodes.at(0);
  choice.ring = {.x = 8, .y = 10, .width = 20, .height = 20};
  choice.ring_colour = LightToken(7);
  choice.ring_radius = 6;
  const DrawList list = DrawAChoice(frame);
  Expect(list.size() == 4);
  const auto &ring = At<StrokeRoundedRect>(list, 3);
  Expect(ring.rect.x == 8 && ring.rect.y == 10);
  Expect(ring.rect.width == 20 && ring.rect.height == 20);
  Expect(ring.radius == 6 && ring.width == 2);
}

void TestARingOutsideTheBoxIsDrawnWhenOnlyItMeetsTheDamage() {
  const ResolvedFrame frame = FrameWithARing(1);
  DrawList list;
  // The damage is the strip of the ring above the box.
  DrawFrame(list, frame,
            Region(PixelRect{.x = 18, .y = 18, .width = 44, .height = 2}));
  Expect(list.size() == 2);
  Expect(At<FillRect>(list, 0).rect.width == 100);
  Expect(At<StrokeRoundedRect>(list, 1).colour == LightToken(7));
}

void TestANodeWithNoRingDrawsNoStroke() {
  ResolvedFrame frame = FrameWithARing(1);
  frame.nodes.at(0).ring = {};
  DrawList list;
  DrawFrame(list, frame, Region(frame.content));
  Expect(list.size() == 2);
}

// A frame holding a scroll at (10, 10) of 100 by 50 with a fill and an
// indicator, and a box in it drawn after it.
ResolvedFrame FrameWithAnIndicator() {
  ResolvedFrame frame;
  frame.content = {.x = 0, .y = 0, .width = 200, .height = 100};
  ResolvedNode scroll;
  scroll.id = 1;
  scroll.kind = NodeKind::kScroll;
  scroll.device = {.x = 10, .y = 10, .width = 100, .height = 50};
  scroll.clip = frame.content;
  scroll.visible = scroll.device;
  scroll.child_clip = scroll.device;
  scroll.fill = LightToken(3);
  scroll.scroll_y.indicator = {.x = 104, .y = 15, .width = 4, .height = 24};
  scroll.scroll_y.indicator_colour = LightToken(8);
  ResolvedNode content;
  content.id = 2;
  content.kind = NodeKind::kBox;
  content.parent = 0;
  content.device = {.x = 10, .y = -100, .width = 100, .height = 400};
  content.clip = scroll.device;
  content.visible = scroll.device;
  content.fill = LightToken(4);
  frame.nodes = {scroll, content};
  return frame;
}

// Covers: toolkit-demo R40: the indicator is drawn over the content of its
// scroll, clipped to the scroll's box.
void TestAnIndicatorIsDrawnAfterTheContentOfItsScroll() {
  const ResolvedFrame frame = FrameWithAnIndicator();
  DrawList list;
  DrawFrame(list, frame, Region(frame.content));
  Expect(list.size() == 4);
  Expect(At<FillRoundedRect>(list, 1).colour == LightToken(3));
  Expect(At<FillRoundedRect>(list, 2).colour == LightToken(4));
  const auto &thumb = At<FillRect>(list, 3);
  Expect(thumb.rect.x == 104 && thumb.rect.y == 15);
  Expect(thumb.rect.width == 4 && thumb.rect.height == 24);
  Expect(thumb.colour == LightToken(8));
  Expect(thumb.clip.has_value() &&
         *thumb.clip ==
             PixelRect{.x = 10, .y = 10, .width = 100, .height = 50});
}

void TestAnIndicatorIsDrawnWhenOnlyItMeetsTheDamage() {
  const ResolvedFrame frame = FrameWithAnIndicator();
  DrawList list;
  DrawFrame(list, frame,
            Region(PixelRect{.x = 104, .y = 20, .width = 4, .height = 4}));
  Expect(list.size() == 4);
  Expect(At<FillRect>(list, 3).colour == LightToken(8));
  DrawList away;
  DrawFrame(away, frame,
            Region(PixelRect{.x = 0, .y = 70, .width = 30, .height = 10}));
  Expect(away.size() == 1);
}

void TestNoIndicatorIsDrawnWhenItIsEmptyOrFadedOut() {
  ResolvedFrame frame = FrameWithAnIndicator();
  frame.nodes.at(0).scroll_y.indicator = {};
  DrawList none;
  DrawFrame(none, frame, Region(frame.content));
  Expect(none.size() == 3);
  frame = FrameWithAnIndicator();
  frame.nodes.at(0).scroll_y.indicator_colour.alpha = 0;
  DrawList faded;
  DrawFrame(faded, frame, Region(frame.content));
  Expect(faded.size() == 3);
}

// The frame with an indicator, whose scroll shows a bar instead: a track of 12
// by 50 and a thumb of 8 by 24.
ResolvedFrame FrameWithAShownBar() {
  ResolvedFrame frame = FrameWithAnIndicator();
  ResolvedNode &scroll = frame.nodes.at(0);
  ScrollParts &parts = scroll.scroll_y;
  parts.indicator = {};
  parts.band = {.x = 98, .y = 10, .width = 12, .height = 50};
  parts.thumb = {.x = 100, .y = 15, .width = 8, .height = 24};
  parts.track_colour = LightToken(9);
  parts.thumb_colour = LightToken(10);
  parts.thumb_radius = 4;
  return frame;
}

// Covers: toolkit-demo R72: a shown scroll bar is its track over the whole
// band and its thumb over that, with rounded ends, drawn after the content.
void TestAScrollBarIsDrawnAsItsTrackAndThenItsRoundedThumb() {
  const ResolvedFrame frame = FrameWithAShownBar();
  DrawList list;
  DrawFrame(list, frame, Region(frame.content));
  Expect(list.size() == 5);
  const auto &track = At<FillRect>(list, 3);
  Expect(track.rect.x == 98 && track.rect.y == 10);
  Expect(track.rect.width == 12 && track.rect.height == 50);
  Expect(track.colour == LightToken(9));
  Expect(track.clip.has_value() &&
         *track.clip ==
             PixelRect{.x = 10, .y = 10, .width = 100, .height = 50});
  const auto &thumb = At<FillRoundedRect>(list, 4);
  Expect(thumb.rect.x == 100 && thumb.rect.y == 15);
  Expect(thumb.rect.width == 8 && thumb.rect.height == 24);
  Expect(thumb.radius == 4);
  Expect(thumb.colour == LightToken(10));
  Expect(thumb.clip == track.clip);
}

void TestABarThatIsHiddenOrWholeOutsideTheDamageIsNotDrawn() {
  ResolvedFrame frame = FrameWithAShownBar();
  DrawList away;
  DrawFrame(away, frame,
            Region(PixelRect{.x = 0, .y = 70, .width = 30, .height = 10}));
  Expect(away.size() == 1);
  // Only the thumb meets the damage: the track is drawn under it still.
  DrawList thumb;
  DrawFrame(thumb, frame,
            Region(PixelRect{.x = 101, .y = 16, .width = 2, .height = 2}));
  Expect(thumb.size() == 5);
  frame.nodes.at(0).scroll_y.track_colour.alpha = 0;
  frame.nodes.at(0).scroll_y.thumb_colour.alpha = 0;
  DrawList hidden;
  DrawFrame(hidden, frame, Region(frame.content));
  Expect(hidden.size() == 3);
}

// A field of 100 by 30 at (20, 10) with a fill, a selection of two boxes and a
// caret.
ResolvedFrame FrameWithAFieldInEdit() {
  ResolvedFrame frame;
  frame.content = {.x = 0, .y = 0, .width = 200, .height = 100};
  ResolvedNode field;
  field.id = 1;
  field.kind = NodeKind::kField;
  field.device = {.x = 20, .y = 10, .width = 100, .height = 30};
  field.clip = frame.content;
  field.visible = field.device;
  field.child_clip = field.device;
  field.fill = LightToken(3);
  field.selection = {{.x = 30, .y = 15, .width = 20, .height = 12},
                     {.x = 60, .y = 15, .width = 10, .height = 12}};
  field.selection_colour = LightToken(5);
  field.caret = {.x = 50, .y = 15, .width = 1, .height = 12};
  field.caret_colour = LightToken(6);
  frame.nodes = {field};
  return frame;
}

void TestAFieldDrawsItsSelectionBehindItsTextAndItsCaretAfterIt() {
  const ResolvedFrame frame = FrameWithAFieldInEdit();
  DrawList list;
  DrawFrame(list, frame, Region(frame.content));
  Expect(list.size() == 5);
  Expect(At<FillRoundedRect>(list, 1).colour == LightToken(3));
  const auto &first = At<FillRect>(list, 2);
  Expect(first.rect.x == 30 && first.rect.width == 20);
  Expect(first.colour == LightToken(5));
  Expect(first.clip == frame.nodes.at(0).device);
  Expect(At<FillRect>(list, 3).rect.x == 60);
  const auto &caret = At<FillRect>(list, 4);
  Expect(caret.rect.x == 50 && caret.rect.width == 1 &&
         caret.rect.height == 12);
  Expect(caret.colour == LightToken(6));
}

// How many things the frame draws once its first node has no selection and no
// caret.
std::size_t DrawnCountWithoutSelectionOrCaret(ResolvedFrame frame) {
  frame.nodes.at(0).selection.clear();
  frame.nodes.at(0).caret = {};
  DrawList list;
  DrawFrame(list, frame, Region(frame.content));
  return list.size();
}

void TestAFieldWithNoSelectionOrCaretDrawsNeither() {
  Expect(DrawnCountWithoutSelectionOrCaret(FrameWithAFieldInEdit()) == 2);
}

// A text area of 100 by 40 at (20, 10) with a fill, two shown lines of one
// run each, a selection box and a caret.
ResolvedFrame FrameWithATextArea() {
  ResolvedFrame frame;
  frame.content = {.x = 0, .y = 0, .width = 200, .height = 100};
  ResolvedNode area;
  area.id = 1;
  area.kind = NodeKind::kTextArea;
  area.device = {.x = 20, .y = 10, .width = 100, .height = 40};
  area.clip = frame.content;
  area.visible = area.device;
  area.child_clip = area.device;
  area.fill = LightToken(3);
  area.colour = LightToken(4);
  for (const double top : {14.0, 30.0}) {
    const auto layout = std::make_shared<solibre::display::TextLayout>();
    solibre::display::TextLine line;
    line.ascender = 12;
    line.height = 16;
    line.x = 2;
    line.runs.push_back(
        {.x = 3, .run = std::make_shared<solibre::display::GlyphRun>()});
    layout->lines.push_back(line);
    area.area_lines.push_back(
        {.layout = layout, .index = 0, .origin = {.x = 24, .y = top}});
  }
  area.selection = {{.x = 30, .y = 14, .width = 20, .height = 16}};
  area.selection_colour = LightToken(5);
  area.caret = {.x = 50, .y = 14, .width = 1, .height = 16};
  area.caret_colour = LightToken(6);
  frame.nodes = {area};
  return frame;
}

// Covers: text-editor R2, R28, R29
void TestATextAreaDrawsItsBoxSelectionLinesAndCaretInThatOrder() {
  const ResolvedFrame frame = FrameWithATextArea();
  DrawList list;
  DrawFrame(list, frame, Region(frame.content));
  Expect(list.size() == 6);
  Expect(At<FillRoundedRect>(list, 1).colour == LightToken(3));
  Expect(At<FillRect>(list, 2).colour == LightToken(5));
  const auto &first = At<DrawGlyphs>(list, 3);
  // The line's left and the run's, from the place of the line, and the
  // baseline the ascender below its top.
  Expect(first.origin.x == 24 + 2 + 3);
  Expect(first.origin.y == 14 + 12);
  Expect(first.colour == LightToken(4));
  Expect(first.clip == frame.nodes.at(0).child_clip);
  Expect(At<DrawGlyphs>(list, 4).origin.y == 30 + 12);
  Expect(At<FillRect>(list, 5).colour == LightToken(6));
}

void TestATextAreaWithNoLinesSelectionOrCaretDrawsItsBoxAlone() {
  ResolvedFrame frame = FrameWithATextArea();
  frame.nodes.at(0).area_lines.clear();
  Expect(DrawnCountWithoutSelectionOrCaret(frame) == 2);
}

// ----- Switches (system-settings R11).

// The commands that draw a switch at (10, 10) of 40 by 24 units in `states`,
// in the sample theme: the background, the track, the knob and a ring when the
// focus is on it.
DrawList DrawASwitch(double scale, Variant variant, bool on,
                     solibre::display::ControlStates states = {},
                     bool enabled = true) {
  Scene scene;
  scene.Add(1, 0, NodeKind::kSwitch);
  auto set = Placed<app::SetSwitch>(1, 10, 10, 40, 24);
  set.on = on;
  set.item.enabled = enabled;
  Expect(scene.Trees().Apply(set).has_value());
  const auto &tree = scene.Tree();
  FakeShaper shaper(scale);
  RuleUnicode unicode;
  TextLayouter layouter(shaper, unicode, scale);
  // jscpd:ignore-start (each test lays out its own tree)
  const Theme theme = SampleTheme();
  const solibre::display::Layout layout =
      solibre::display::LayOut(tree,
                               {.width = static_cast<double>(tree.Width()),
                                .height = static_cast<double>(tree.Height())},
                               theme, layouter);
  const solibre::display::StatesOf of = [&](solibre::display::NodeId) {
    // jscpd:ignore-end
    return states;
  };
  ResolvedFrame frame;
  solibre::display::ResolveFrame(FrameInputs{.tree = &tree,
                                             .layout = &layout,
                                             .theme = &theme,
                                             .variant = variant,
                                             .text = &layouter,
                                             .motion = nullptr,
                                             .now = 0,
                                             .states = &of},
                                 frame);
  DrawList list;
  DrawFrame(list, frame, Region(frame.content));
  return list;
}

// Covers: system-settings R11, R28: a switch draws a track filling its box,
// of radius half its height, and a knob of its height less 4, inset 2, at the
// track's start while off and its end while on.
void TestASwitchDrawsItsTrackAndItsKnobAtTheStartWhileOff() {
  const DrawList list = DrawASwitch(1, Variant::kLight, false);
  Expect(list.size() == 3);
  const auto &track = At<FillRoundedRect>(list, 1);
  Expect(track.rect.x == 10 && track.rect.y == 10);
  Expect(track.rect.width == 40 && track.rect.height == 24);
  Expect(track.radius == 12);
  Expect(track.colour ==
         SampleColour(ColourRole::kSwitchTrack, Variant::kLight));
  const auto &knob = At<FillRoundedRect>(list, 2);
  Expect(knob.rect.x == 12 && knob.rect.y == 12);
  Expect(knob.rect.width == 20 && knob.rect.height == 20);
  Expect(knob.radius == 10);
  Expect(knob.colour == SampleColour(ColourRole::kSwitchKnob, Variant::kLight));
}

// Covers: system-settings R11
void TestAnOnSwitchHasTheOnTrackAndTheKnobAtTheEnd() {
  const DrawList list = DrawASwitch(1, Variant::kLight, true);
  Expect(list.size() == 3);
  Expect(At<FillRoundedRect>(list, 1).colour ==
         SampleColour(ColourRole::kSwitchTrackOn, Variant::kLight));
  const auto &knob = At<FillRoundedRect>(list, 2);
  Expect(knob.rect.x == 28 && knob.rect.y == 12);
  Expect(knob.rect.width == 20 && knob.rect.height == 20);
}

// Covers: system-settings R11: the colours resolve through the states as a
// button's do, and a switch's knob has a disabled colour alone.
void TestASwitchsColoursFollowItsStates() {
  using solibre::display::ControlStates;
  const auto track = [](bool on, ControlStates states, bool enabled = true) {
    return At<FillRoundedRect>(
               DrawASwitch(1, Variant::kLight, on, states, enabled), 1)
        .colour;
  };
  const auto colour = [](ColourRole role) {
    return SampleColour(role, Variant::kLight);
  };
  ControlStates hover;
  hover.hover = true;
  ControlStates pressed;
  pressed.pressed = true;
  pressed.hover = true;
  Expect(track(false, hover) == colour(ColourRole::kSwitchTrackHover));
  Expect(track(false, pressed) == colour(ColourRole::kSwitchTrackPressed));
  Expect(track(true, hover) == colour(ColourRole::kSwitchTrackOnHover));
  Expect(track(true, pressed) == colour(ColourRole::kSwitchTrackOnPressed));
  Expect(track(false, {}, false) == colour(ColourRole::kSwitchTrackDisabled));
  Expect(track(true, {}, false) == colour(ColourRole::kSwitchTrackOnDisabled));
  const auto knob = [](ControlStates states, bool enabled = true) {
    return At<FillRoundedRect>(
               DrawASwitch(1, Variant::kLight, false, states, enabled), 2)
        .colour;
  };
  Expect(knob(hover) == colour(ColourRole::kSwitchKnob));
  Expect(knob(pressed) == colour(ColourRole::kSwitchKnob));
  Expect(knob({}, false) == colour(ColourRole::kSwitchKnobDisabled));
}

// Covers: system-settings R11: the dark variant draws the dark colours.
void TestADarkSwitchDrawsTheDarkColours() {
  const DrawList list = DrawASwitch(1, Variant::kDark, true);
  Expect(At<FillRoundedRect>(list, 1).colour ==
         SampleColour(ColourRole::kSwitchTrackOn, Variant::kDark));
  Expect(At<FillRoundedRect>(list, 2).colour ==
         SampleColour(ColourRole::kSwitchKnob, Variant::kDark));
}

// Covers: system-settings R11: at a scale of 2 the track and the knob are
// twice the pixels.
void TestASwitchIsDrawnAtTheScale() {
  const DrawList list = DrawASwitch(2, Variant::kLight, false);
  const auto &track = At<FillRoundedRect>(list, 1);
  Expect(track.rect.x == 20 && track.rect.y == 20);
  Expect(track.rect.width == 80 && track.rect.height == 48);
  Expect(track.radius == 24);
  const auto &knob = At<FillRoundedRect>(list, 2);
  Expect(knob.rect.x == 24 && knob.rect.y == 24);
  Expect(knob.rect.width == 40 && knob.rect.height == 40);
  Expect(knob.radius == 20);
}

// Covers: system-settings R11, R12: the focus changes no colour of the switch,
// and shows the ring around the track.
void TestAFocusedSwitchShowsTheRingAndChangesNoColour() {
  solibre::display::ControlStates focused;
  focused.focus = true;
  const DrawList list = DrawASwitch(1, Variant::kLight, false, focused);
  Expect(list.size() == 4);
  Expect(At<FillRoundedRect>(list, 1).colour ==
         SampleColour(ColourRole::kSwitchTrack, Variant::kLight));
  Expect(At<FillRoundedRect>(list, 2).colour ==
         SampleColour(ColourRole::kSwitchKnob, Variant::kLight));
  const auto &ring = At<StrokeRoundedRect>(list, 3);
  Expect(ring.rect.x == 8 && ring.rect.y == 8);
  Expect(ring.rect.width == 44 && ring.rect.height == 28);
  Expect(ring.radius == 14);
  Expect(ring.colour == SampleColour(ColourRole::kFocusRing, Variant::kLight));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestASwitchDrawsItsTrackAndItsKnobAtTheStartWhileOff();
  TestAnOnSwitchHasTheOnTrackAndTheKnobAtTheEnd();
  TestASwitchsColoursFollowItsStates();
  TestADarkSwitchDrawsTheDarkColours();
  TestASwitchIsDrawnAtTheScale();
  TestAFocusedSwitchShowsTheRingAndChangesNoColour();
  TestATextAreaDrawsItsBoxSelectionLinesAndCaretInThatOrder();
  TestATextAreaWithNoLinesSelectionOrCaretDrawsItsBoxAlone();
  TestAListDrawsAPlaceholderForEachShownRowItDoesNotHold();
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
  TestASurfaceWithAlphaIsDrawnAsPremultipliedPixels();
  TestASurfaceWithNoPixelsAndARegionDrawNothing();
  TestTheBoundsOfANodeAreItsBoxRoundedOutInDevicePixels();
  TestTheRootsBoundsAreTheBuffer();
  TestTheDeviceBoundsOfABoxAreItsScaledBoxRoundedOut();
  TestOnlyTheNodesThatMeetTheDamageAreDrawn();
  TestAFocusRingIsAStrokeTwoUnitsWideOutsideTheBoxDrawnAfterIt();
  TestAFocusRingIsSquareAtACornerThatIsOff();
  TestAFocusRingIsDrawnAfterEveryNodeButAnOverlaidOne();
  TestABoxWithACornerOffFillsAPolygonWithThatCornerSquare();
  TestABoxWithAnEdgeOffBordersOnlyTheEdgesThatAreOn();
  TestABoxWithEveryCornerAndEdgeOnKeepsItsRoundedRectangles();
  TestAChoiceDrawsItsMarkBoxFilledAndBorderedAndNothingElse();
  TestAClearFillIsNotDrawnAndTheBorderStays();
  TestTheMarksAreTwoStrokesADashAndADot();
  TestAChoicesRingGoesRoundItsMarkBox();
  TestTheTooltipIsDrawnLastAfterTheNodesAndRings();
  TestAFrameWithNoTooltipDrawsNone();
  TestARingOutsideTheBoxIsDrawnWhenOnlyItMeetsTheDamage();
  TestANodeWithNoRingDrawsNoStroke();
  TestAnIndicatorIsDrawnAfterTheContentOfItsScroll();
  TestAnIndicatorIsDrawnWhenOnlyItMeetsTheDamage();
  TestNoIndicatorIsDrawnWhenItIsEmptyOrFadedOut();
  TestAScrollBarIsDrawnAsItsTrackAndThenItsRoundedThumb();
  TestABarThatIsHiddenOrWholeOutsideTheDamageIsNotDrawn();
  TestAFieldDrawsItsSelectionBehindItsTextAndItsCaretAfterIt();
  TestAFieldWithNoSelectionOrCaretDrawsNeither();
  return check_status();
}
