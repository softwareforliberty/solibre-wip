// Covers: scene-workers R25, R26, R36, toolkit-demo R14, R15, R24, R28, R29,
// R40, R72; system-settings R11, R20, R28
//
// A window's resolved frame as a draw list: the background, each kind of
// node, the order they draw in, the clips of boxes that clip, and only the
// nodes that meet the damage.
#include "core/scene_draw.h"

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
#include "core/text_layout.h"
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

// The numbers are the cases' boxes, scales and colours.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Colour;
using solibre::display::ColourRole;
using solibre::display::DrawFrame;
using solibre::display::DrawGlyphs;
using solibre::display::DrawImage;
using solibre::display::DrawList;
using solibre::display::FillRect;
using solibre::display::FillRoundedRect;
using solibre::display::FrameInputs;
using solibre::display::PixelRect;
using solibre::display::Region;
using solibre::display::ResolvedFrame;
using solibre::display::ResolvedNode;
using solibre::display::SceneTrees;
using solibre::display::StrokeRoundedRect;
using solibre::display::TextLayouter;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::protocol::app::NodeKind;
using solibre::display::testing::Added;
using solibre::display::testing::ColourToken;
using solibre::display::testing::FakeShaper;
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
  explicit Scene(int width = 100) : trees_(1) {
    Expect(trees_.Apply(app::CreateWindow{1, "t", width, 80, 64, 64, false})
               .has_value());
  }

  void Add(std::uint32_t node, std::uint32_t parent, NodeKind kind) {
    Expect(trees_.Apply(app::NodeAdd{1, node, parent, kind, 0, 0}).has_value());
  }
  void Box(std::uint32_t node, int x, int y, int w, int h,
           const std::string &fill = "", const std::string &border = "",
           std::uint8_t border_width = 0, bool clip = false,
           const std::string &radius = "") {
    auto box = Placed<app::SetBox>(node, x, y, w, h);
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
    const solibre::display::Layout layout = solibre::display::LayOut(
        tree,
        {static_cast<double>(tree.Width()), static_cast<double>(tree.Height())},
        theme, layouter);
    ResolvedFrame frame;
    // jscpd:ignore-end
    solibre::display::ResolveFrame(
        FrameInputs{&tree, &layout, &theme, variant, &layouter}, frame);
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
        {static_cast<double>(tree.Width()), static_cast<double>(tree.Height())},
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
  Expect(At<FillRoundedRect>(list, 1).colour == (Colour{17, 34, 51, 255}));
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
  Expect(At<FillRoundedRect>(list, 1).clip == (PixelRect{0, 0, 100, 80}));
  Expect(At<FillRoundedRect>(list, 2).clip == (PixelRect{10, 10, 20, 20}));
  // The next sibling is outside it.
  Expect(At<FillRoundedRect>(list, 3).clip == (PixelRect{0, 0, 100, 80}));
}

void TestABoxThatDoesNotClipLeavesItsChildrenUnclipped() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Add(6, 5, NodeKind::kBox);
  scene.Box(5, 10, 10, 20, 20, ColourToken(1));
  scene.Box(6, 5, 5, 50, 50, ColourToken(2));
  Expect(At<FillRoundedRect>(scene.Draw(), 2).clip ==
         (PixelRect{0, 0, 100, 80}));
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
         (PixelRect{15, 15, 15, 15}));
  // At 1.5 the outer box is (15, 15, 30, 30) and the inner (22.5, 22.5, 75,
  // 75), each edge rounded to the nearest pixel before they meet.
  Expect(At<FillRoundedRect>(scene.Draw(1.5), 1).clip ==
         (PixelRect{23, 23, 22, 22}));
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
  Expect(glyphs.clip == (PixelRect{5, 6, 40, 20}));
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
  Expect(At<DrawGlyphs>(scene.Draw(), 1).clip == (PixelRect{5, 5, 5, 5}));
}

void TestOnlyTheNodesThatMeetTheDamageAreDrawn() {
  Scene scene;
  scene.Add(5, 0, NodeKind::kBox);
  scene.Box(5, 10, 10, 5, 5, ColourToken(1));
  scene.Add(7, 0, NodeKind::kBox);
  scene.Box(7, 70, 60, 3, 3, ColourToken(2));
  const DrawList near = scene.Draw(1, Variant::kLight, SampleTheme(),
                                   Region(PixelRect{0, 0, 20, 20}));
  Expect(near.size() == 2);
  Expect(At<FillRoundedRect>(near, 1).colour == LightToken(1));
  const DrawList both = scene.Draw(1, Variant::kLight, SampleTheme(),
                                   Region(PixelRect{14, 14, 58, 47}));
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
  Expect(image.dest == (PixelRect{10, 10, 16, 8}));
  Expect(image.clip == (PixelRect{0, 0, 100, 80}));
  // At 1.5 its edges round to pixels: 15 to 39, 15 to 27.
  Expect(At<DrawImage>(scene.Draw(1.5), 1).dest == (PixelRect{15, 15, 24, 12}));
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
         (PixelRect{10, 20, 30, 40}));
  // Node 6 is at (11, 21), 1 by 1: 16.5 to 18 across at 1.5, 31.5 to 33 down.
  Expect(DeviceBounds(layout.Box(6).value_or(solibre::display::RectF{}), 1.5) ==
         (PixelRect{16, 31, 2, 2}));
  Expect(!layout.Box(99).has_value());
}

void TestTheRootsBoundsAreTheBuffer() {
  Scene scene;
  const auto &tree = scene.Tree();
  Expect(solibre::display::BufferSize(tree, 1) == (PixelRect{0, 0, 100, 80}));
  Expect(solibre::display::BufferSize(tree, 1.5) ==
         (PixelRect{0, 0, 150, 120}));
  Expect(solibre::display::BufferSize(tree, 2) == (PixelRect{0, 0, 200, 160}));
}

void TestTheDeviceBoundsOfABoxAreItsScaledBoxRoundedOut() {
  using solibre::display::DeviceBounds;
  Expect(DeviceBounds({1, 1, 1, 1}, 1.5) == (PixelRect{1, 1, 2, 2}));
  Expect(DeviceBounds({10, 20, 30, 40}, 2) == (PixelRect{20, 40, 60, 80}));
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
  frame.content = {0, 0, static_cast<int>(100 * scale),
                   static_cast<int>(80 * scale)};
  ResolvedNode button;
  button.id = 1;
  button.kind = NodeKind::kButton;
  button.device = {static_cast<int>(20 * scale), static_cast<int>(20 * scale),
                   static_cast<int>(40 * scale), static_cast<int>(20 * scale)};
  button.clip = frame.content;
  button.visible = button.device;
  button.fill = LightToken(3);
  button.radius = 8 * scale;
  button.ring = {static_cast<int>(18 * scale), static_cast<int>(18 * scale),
                 static_cast<int>(44 * scale), static_cast<int>(24 * scale)};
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

void TestARingOutsideTheBoxIsDrawnWhenOnlyItMeetsTheDamage() {
  const ResolvedFrame frame = FrameWithARing(1);
  DrawList list;
  // The damage is the strip of the ring above the box.
  DrawFrame(list, frame, Region(PixelRect{18, 18, 44, 2}));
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
  frame.content = {0, 0, 200, 100};
  ResolvedNode scroll;
  scroll.id = 1;
  scroll.kind = NodeKind::kScroll;
  scroll.device = {10, 10, 100, 50};
  scroll.clip = frame.content;
  scroll.visible = scroll.device;
  scroll.child_clip = scroll.device;
  scroll.fill = LightToken(3);
  scroll.indicator = {104, 15, 4, 24};
  scroll.indicator_colour = LightToken(8);
  ResolvedNode content;
  content.id = 2;
  content.kind = NodeKind::kBox;
  content.parent = 0;
  content.device = {10, -100, 100, 400};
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
  Expect(thumb.clip.has_value() && *thumb.clip == PixelRect{10, 10, 100, 50});
}

void TestAnIndicatorIsDrawnWhenOnlyItMeetsTheDamage() {
  const ResolvedFrame frame = FrameWithAnIndicator();
  DrawList list;
  DrawFrame(list, frame, Region(PixelRect{104, 20, 4, 4}));
  Expect(list.size() == 4);
  Expect(At<FillRect>(list, 3).colour == LightToken(8));
  DrawList away;
  DrawFrame(away, frame, Region(PixelRect{0, 70, 30, 10}));
  Expect(away.size() == 1);
}

void TestNoIndicatorIsDrawnWhenItIsEmptyOrFadedOut() {
  ResolvedFrame frame = FrameWithAnIndicator();
  frame.nodes.at(0).indicator = {};
  DrawList none;
  DrawFrame(none, frame, Region(frame.content));
  Expect(none.size() == 3);
  frame = FrameWithAnIndicator();
  frame.nodes.at(0).indicator_colour.alpha = 0;
  DrawList faded;
  DrawFrame(faded, frame, Region(frame.content));
  Expect(faded.size() == 3);
}

// The frame with an indicator, whose scroll shows a bar instead: a track of 12
// by 50 and a thumb of 8 by 24.
ResolvedFrame FrameWithAShownBar() {
  ResolvedFrame frame = FrameWithAnIndicator();
  ResolvedNode &scroll = frame.nodes.at(0);
  scroll.indicator = {};
  scroll.band = {98, 10, 12, 50};
  scroll.thumb = {100, 15, 8, 24};
  scroll.track_colour = LightToken(9);
  scroll.thumb_colour = LightToken(10);
  scroll.thumb_radius = 4;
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
  Expect(track.clip.has_value() && *track.clip == PixelRect{10, 10, 100, 50});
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
  DrawFrame(away, frame, Region(PixelRect{0, 70, 30, 10}));
  Expect(away.size() == 1);
  // Only the thumb meets the damage: the track is drawn under it still.
  DrawList thumb;
  DrawFrame(thumb, frame, Region(PixelRect{101, 16, 2, 2}));
  Expect(thumb.size() == 5);
  frame.nodes.at(0).track_colour.alpha = 0;
  frame.nodes.at(0).thumb_colour.alpha = 0;
  DrawList hidden;
  DrawFrame(hidden, frame, Region(frame.content));
  Expect(hidden.size() == 3);
}

// A field of 100 by 30 at (20, 10) with a fill, a selection of two boxes and a
// caret.
ResolvedFrame FrameWithAFieldInEdit() {
  ResolvedFrame frame;
  frame.content = {0, 0, 200, 100};
  ResolvedNode field;
  field.id = 1;
  field.kind = NodeKind::kField;
  field.device = {20, 10, 100, 30};
  field.clip = frame.content;
  field.visible = field.device;
  field.child_clip = field.device;
  field.fill = LightToken(3);
  field.selection = {{30, 15, 20, 12}, {60, 15, 10, 12}};
  field.selection_colour = LightToken(5);
  field.caret = {50, 15, 1, 12};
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
  frame.content = {0, 0, 200, 100};
  ResolvedNode area;
  area.id = 1;
  area.kind = NodeKind::kTextArea;
  area.device = {20, 10, 100, 40};
  area.clip = frame.content;
  area.visible = area.device;
  area.child_clip = area.device;
  area.fill = LightToken(3);
  area.colour = LightToken(4);
  for (const double top : {14.0, 30.0}) {
    auto layout = std::make_shared<solibre::display::TextLayout>();
    solibre::display::TextLine line;
    line.ascender = 12;
    line.height = 16;
    line.x = 2;
    line.runs.push_back({3, std::make_shared<solibre::display::GlyphRun>()});
    layout->lines.push_back(line);
    area.area_lines.push_back({layout, 0, {24, top}});
  }
  area.selection = {{30, 14, 20, 16}};
  area.selection_colour = LightToken(5);
  area.caret = {50, 14, 1, 16};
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
  set.enabled = enabled;
  Expect(scene.Trees().Apply(set).has_value());
  const auto &tree = scene.Tree();
  FakeShaper shaper(scale);
  RuleUnicode unicode;
  TextLayouter layouter(shaper, unicode, scale);
  // jscpd:ignore-start (each test lays out its own tree)
  const Theme theme = SampleTheme();
  const solibre::display::Layout layout = solibre::display::LayOut(
      tree,
      {static_cast<double>(tree.Width()), static_cast<double>(tree.Height())},
      theme, layouter);
  const solibre::display::StatesOf of = [&](solibre::display::NodeId) {
    // jscpd:ignore-end
    return states;
  };
  ResolvedFrame frame;
  solibre::display::ResolveFrame(
      FrameInputs{&tree, &layout, &theme, variant, &layouter, nullptr, 0, &of},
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

// ----- Sliders (image-editor R4, Theme additions).

// The commands that draw a slider at (10, 10) of 160 by 24 units, from 0 to
// 100 at `value`, in `states`: the background, the track, the fill, the knob
// and its border, and a ring when the focus is on it.
DrawList DrawASlider(double scale, Variant variant, int value,
                     solibre::display::ControlStates states = {},
                     bool enabled = true) {
  // jscpd:ignore-start (each test draws its own tree)
  Scene scene(200);
  scene.Add(1, 0, NodeKind::kSlider);
  auto set = Placed<app::SetSlider>(1, 10, 10, 160, 24);
  set.min = 0;
  set.max = 100;
  set.value = value;
  set.enabled = enabled;
  Expect(scene.Trees().Apply(set).has_value());
  const auto &tree = scene.Tree();
  FakeShaper shaper(scale);
  RuleUnicode unicode;
  TextLayouter layouter(shaper, unicode, scale);
  const Theme theme = SampleTheme();
  const solibre::display::Layout layout = solibre::display::LayOut(
      tree,
      {static_cast<double>(tree.Width()), static_cast<double>(tree.Height())},
      theme, layouter);
  const solibre::display::StatesOf of = [&](solibre::display::NodeId) {
    return states;
  };
  ResolvedFrame frame;
  solibre::display::ResolveFrame(
      FrameInputs{&tree, &layout, &theme, variant, &layouter, nullptr, 0, &of},
      frame);
  DrawList list;
  DrawFrame(list, frame, Region(frame.content));
  // jscpd:ignore-end
  return list;
}

// Covers: image-editor R4, Theme additions: a slider draws a track 4 units
// high of radius 2 across its middle, the fill from its start to the knob, and
// a knob of diameter 16 with a 1-unit border, centered where the value is.
void TestASliderDrawsItsTrackFillAndKnobAtTheValue() {
  const auto colour = [](ColourRole role) {
    return SampleColour(role, Variant::kLight);
  };
  const DrawList list = DrawASlider(1, Variant::kLight, 50);
  Expect(list.size() == 5);
  const auto &track = At<FillRoundedRect>(list, 1);
  Expect(track.rect.x == 10 && track.rect.y == 20);
  Expect(track.rect.width == 160 && track.rect.height == 4);
  Expect(track.radius == 2);
  Expect(track.colour == colour(ColourRole::kSliderTrack));
  const auto &fill = At<FillRoundedRect>(list, 2);
  Expect(fill.rect.x == 10 && fill.rect.y == 20);
  Expect(fill.rect.width == 80 && fill.rect.height == 4);
  Expect(fill.colour == colour(ColourRole::kSliderFill));
  const auto &knob = At<FillRoundedRect>(list, 3);
  Expect(knob.rect.x == 82 && knob.rect.y == 14);
  Expect(knob.rect.width == 16 && knob.rect.height == 16);
  Expect(knob.radius == 8);
  Expect(knob.colour == colour(ColourRole::kSliderKnob));
  const auto &border = At<StrokeRoundedRect>(list, 4);
  Expect(border.rect.x == 82 && border.rect.y == 14);
  Expect(border.rect.width == 16 && border.rect.height == 16);
  Expect(border.radius == 8 && border.width == 1);
  Expect(border.colour == colour(ColourRole::kSliderKnobBorder));
}

// Covers: image-editor R4: the knob's center runs from 8 units in from the
// start at the minimum to 8 units from the end at the maximum.
void TestTheKnobIsAtEachEndOfTheTrackAtTheMinAndTheMax() {
  const DrawList low = DrawASlider(1, Variant::kLight, 0);
  Expect(At<FillRoundedRect>(low, 2).rect.width == 8);
  Expect(At<FillRoundedRect>(low, 3).rect.x == 10);
  const DrawList high = DrawASlider(1, Variant::kLight, 100);
  Expect(At<FillRoundedRect>(high, 2).rect.width == 152);
  Expect(At<FillRoundedRect>(high, 3).rect.x == 154);
}

// Covers: image-editor R4: at a scale of 2 each is twice the pixels.
void TestASliderIsDrawnAtTheScale() {
  const DrawList list = DrawASlider(2, Variant::kLight, 50);
  const auto &track = At<FillRoundedRect>(list, 1);
  Expect(track.rect.x == 20 && track.rect.y == 40);
  Expect(track.rect.width == 320 && track.rect.height == 8);
  Expect(track.radius == 4);
  const auto &knob = At<FillRoundedRect>(list, 3);
  Expect(knob.rect.x == 164 && knob.rect.y == 28);
  Expect(knob.rect.width == 32 && knob.rect.height == 32);
  Expect(knob.radius == 16);
  Expect(At<StrokeRoundedRect>(list, 4).width == 2);
}

// Covers: image-editor R4, toolkit-demo R20: a disabled slider's track and
// fill have the disabled colours, and its knob keeps its own.
void TestADisabledSlidersTrackAndFillAreDisabled() {
  const auto colour = [](ColourRole role) {
    return SampleColour(role, Variant::kLight);
  };
  const DrawList list = DrawASlider(1, Variant::kLight, 50, {}, false);
  Expect(At<FillRoundedRect>(list, 1).colour ==
         colour(ColourRole::kSliderTrackDisabled));
  Expect(At<FillRoundedRect>(list, 2).colour ==
         colour(ColourRole::kSliderFillDisabled));
  Expect(At<FillRoundedRect>(list, 3).colour ==
         colour(ColourRole::kSliderKnob));
}

// Covers: image-editor R4, toolkit-demo R20: hover and pressed change no
// colour, as the theme has none for them.
void TestASlidersColoursHaveNoHoverOrPressedOfTheirOwn() {
  solibre::display::ControlStates hover;
  hover.hover = true;
  solibre::display::ControlStates pressed;
  pressed.pressed = true;
  pressed.hover = true;
  const DrawList plain = DrawASlider(1, Variant::kLight, 50);
  for (const auto &states : {hover, pressed}) {
    const DrawList list = DrawASlider(1, Variant::kLight, 50, states);
    Expect(list.size() == plain.size());
    for (std::size_t at = 1; at < 4; ++at) {
      Expect(At<FillRoundedRect>(list, at).colour ==
             At<FillRoundedRect>(plain, at).colour);
    }
  }
}

// Covers: image-editor R4: the dark variant draws the dark colours.
void TestADarkSliderDrawsTheDarkColours() {
  const DrawList list = DrawASlider(1, Variant::kDark, 50);
  Expect(At<FillRoundedRect>(list, 1).colour ==
         SampleColour(ColourRole::kSliderTrack, Variant::kDark));
  Expect(At<FillRoundedRect>(list, 2).colour ==
         SampleColour(ColourRole::kSliderFill, Variant::kDark));
  Expect(At<StrokeRoundedRect>(list, 4).colour ==
         SampleColour(ColourRole::kSliderKnobBorder, Variant::kDark));
}

// Covers: image-editor R4, toolkit-demo R24: the focus shows the ring around
// the slider's box.
void TestAFocusedSliderShowsTheRing() {
  solibre::display::ControlStates focused;
  focused.focus = true;
  const DrawList list = DrawASlider(1, Variant::kLight, 50, focused);
  Expect(list.size() == 6);
  const auto &ring = At<StrokeRoundedRect>(list, 5);
  Expect(ring.rect.x == 8 && ring.rect.y == 8);
  Expect(ring.rect.width == 164 && ring.rect.height == 28);
  Expect(ring.colour == SampleColour(ColourRole::kFocusRing, Variant::kLight));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestASliderDrawsItsTrackFillAndKnobAtTheValue();
  TestTheKnobIsAtEachEndOfTheTrackAtTheMinAndTheMax();
  TestASliderIsDrawnAtTheScale();
  TestADisabledSlidersTrackAndFillAreDisabled();
  TestASlidersColoursHaveNoHoverOrPressedOfTheirOwn();
  TestADarkSliderDrawsTheDarkColours();
  TestAFocusedSliderShowsTheRing();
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
