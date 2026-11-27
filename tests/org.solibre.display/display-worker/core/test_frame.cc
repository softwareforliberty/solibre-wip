// Covers: toolkit-demo R11, R14, R15, R20, R24, R28, R29, R33, R43, R68, R38,
// R40, R42, R72
//
// A window resolved into the frame that is drawn and diffed: boxes in device
// pixels with each edge rounded to the nearest pixel, clips, opacity, offsets
// in both forms, text laid out once and shared, a node outside its clip not
// drawn, the frame's storage reused, the damage of one frame against the
// last, and the saturating conversion that keeps a very large layout from
// overflowing.
#include "core/frame.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "core/layout.h"
#include "core/motion.h"
#include "core/scene_tree.h"
#include "core/text_layout.h"
#include "core/tokens.h"
#include "drawing/colour.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "rule_unicode.h"

// The numbers are the cases' boxes and scales.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Colour;
using solibre::display::Diff;
using solibre::display::FrameInputs;
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::display::Layout;
using solibre::display::PixelRect;
using solibre::display::Region;
using solibre::display::ResolvedFrame;
using solibre::display::ResolvedNode;
using solibre::display::SceneTrees;
using solibre::display::TextLayouter;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::protocol::app::NodeKind;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::RuleUnicode;
using solibre::display::testing::SampleTheme;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
// jscpd:ignore-end

// A window 1 of 200 by 100, its tree, and the frame resolved from it at a
// scale.
class Scene {
 public:
  explicit Scene(double scale = 1)
      : trees_(scale),
        shaper_(scale),
        layouter_(shaper_, unicode_, scale),
        theme_(SampleTheme()) {
    Expect(trees_.Apply(app::CreateWindow{1, "t", 200, 100, 64, 64, false})
               .has_value());
  }

  // A box (node 0 is the root) at its place, with the fill and opacity.
  void Box(std::uint32_t node, std::uint32_t parent, int x, int y, int w, int h,
           const std::string &fill = "", std::uint8_t opacity = 255,
           bool clip = false) {
    if (node != 0 && !added_.contains(node)) {
      Add(node, parent, NodeKind::kBox);
    }
    // jscpd:ignore-start (cases repeat their setup so each reads alone)
    app::SetBox box;
    box.window = 1;
    box.node = node;
    box.item.x = x;
    box.item.y = y;
    box.item.width = w;
    box.item.height = h;
    box.item.opacity = opacity;
    // jscpd:ignore-end
    box.container.fill = fill;
    box.container.clip = clip;
    Expect(trees_.Apply(box).has_value());
  }

  void Add(std::uint32_t node, std::uint32_t parent, NodeKind kind,
           std::uint32_t row = 0) {
    Expect(
        trees_.Apply(app::NodeAdd{1, node, parent, kind, row, 0}).has_value());
    added_.insert(node);
  }

  void Text(std::uint32_t node, std::uint32_t parent, int x, int y, int w,
            int h, const std::string &text) {
    Add(node, parent, NodeKind::kText);
    app::SetText set;
    set.window = 1;
    set.node = node;
    set.item.x = x;
    set.item.y = y;
    set.item.width = w;
    set.item.height = h;
    set.text = text;
    set.colour = "button.text";
    Expect(trees_.Apply(set).has_value());
  }

  // A button of the fill role "button.fill", its text role "button.text".
  void Button(std::uint32_t node, std::uint32_t parent, int x, int y, int w,
              int h, bool enabled = true) {
    if (!added_.contains(node)) {
      // jscpd:ignore-start (cases repeat their setup so each reads alone)
      Add(node, parent, NodeKind::kButton);
    }
    app::SetButton button;
    button.window = 1;
    button.node = node;
    button.item.x = x;
    button.item.y = y;
    button.item.width = w;
    button.item.height = h;
    button.container.fill = "button.fill";
    // jscpd:ignore-end
    button.container.radius = "button.radius";
    button.enabled = enabled;
    Expect(trees_.Apply(button).has_value());
  }

  // A field of the fill role "field.fill" and the border "field.border".
  void Field(std::uint32_t node, std::uint32_t parent, int x, int y, int w,
             int h, bool enabled = true) {
    if (!added_.contains(node)) {
      // jscpd:ignore-start (cases repeat their setup so each reads alone)
      Add(node, parent, NodeKind::kField);
    }
    app::SetField field;
    field.window = 1;
    field.node = node;
    field.item.x = x;
    field.item.y = y;
    field.item.width = w;
    field.item.height = h;
    field.container.fill = "field.fill";
    // jscpd:ignore-end
    field.container.border = "field.border";
    field.container.border_width = 1;
    field.max_length = 10;
    field.enabled = enabled;
    Expect(trees_.Apply(field).has_value());
  }

  // A field of text, 100 by 30 at (20, 10), and what its editor shows from now
  // on, which is none until it is told.
  void TextField(const std::string &text, bool enabled = true) {
    if (!added_.contains(1)) {
      Add(1, 0, NodeKind::kField);
    }
    app::SetField field;
    field.window = 1;
    field.node = 1;
    field.item.x = 20;
    field.item.y = 10;
    field.item.width = 100;
    field.item.height = 30;
    field.container.fill = "field.fill";
    field.colour = "text.body";
    field.text = text;
    field.max_length = 50;
    field.enabled = enabled;
    Expect(trees_.Apply(field).has_value());
  }

  void Shows(solibre::display::FieldsOf f) { fields_ = std::move(f); }

  // Where the scrolls and lists show their content from now on.
  void Scrolls(solibre::display::ScrollsOf f) { scrolls_ = std::move(f); }

  // The states the controls are in from now on.
  void States(solibre::display::StatesOf f) { states_ = std::move(f); }

  // The committed tree resolved at `now`, its states' colours moved by the
  // animator this scene keeps.
  // jscpd:ignore-start (cases repeat their setup so each reads alone)
  [[nodiscard]] ResolvedFrame ResolvedAt(std::int64_t now) {
    (void)trees_.Commit();
    const auto &tree = trees_.Committed(1)->tree;
    layout_ = solibre::display::LayOut(
        tree,
        {static_cast<double>(tree.Width()), static_cast<double>(tree.Height())},
        theme_, layouter_);
    ResolvedFrame frame;
    solibre::display::ResolveFrame(
        FrameInputs{&tree, &layout_, &theme_, Variant::kLight, &layouter_,
                    // jscpd:ignore-end
                    &motion_, now, &states_, &fields_, &scrolls_},
        frame);
    return frame;
  }

  [[nodiscard]] SceneTrees &Trees() { return trees_; }
  [[nodiscard]] FakeShaper &Shaper() { return shaper_; }

  // The committed tree laid out and resolved into `frame`.
  void Resolve(ResolvedFrame &frame, Variant variant = Variant::kLight) {
    (void)trees_.Commit();
    const auto &tree = trees_.Committed(1)->tree;
    layout_ = solibre::display::LayOut(
        tree,
        {static_cast<double>(tree.Width()), static_cast<double>(tree.Height())},
        theme_, layouter_);
    solibre::display::ResolveFrame(
        FrameInputs{&tree, &layout_, &theme_, variant, &layouter_, nullptr, 0,
                    &states_, &fields_, &scrolls_},
        frame);
  }

  [[nodiscard]] ResolvedFrame Resolved(Variant variant = Variant::kLight) {
    ResolvedFrame frame;
    Resolve(frame, variant);
    return frame;
  }

 private:
  SceneTrees trees_;
  FakeShaper shaper_;
  RuleUnicode unicode_;
  TextLayouter layouter_;
  Theme theme_;
  Layout layout_;
  solibre::display::Animator motion_;
  solibre::display::StatesOf states_;
  solibre::display::FieldsOf fields_;
  solibre::display::ScrollsOf scrolls_;
  std::set<std::uint32_t> added_;
};

const ResolvedNode &Node(const ResolvedFrame &frame, std::uint32_t id) {
  static const ResolvedNode kNone{};
  for (const ResolvedNode &node : frame.nodes) {
    if (node.id == id) {
      return node;
    }
  }
  return kNone;
}

bool Is(const PixelRect &rect, PixelRect want) { return rect == want; }

void TestEveryNodeIsInTreeOrderWithItsBufferAndBackground() {
  Scene scene;
  scene.Box(1, 0, 0, 0, 10, 10);
  scene.Box(3, 1, 0, 0, 5, 5);
  scene.Box(2, 0, 0, 0, 10, 10);
  const ResolvedFrame frame = scene.Resolved();
  Expect(frame.content == (PixelRect{0, 0, 200, 100}));
  Expect(frame.background.alpha == 255);
  Expect(frame.nodes.size() == 4);
  Expect(frame.nodes.at(0).id == 0);
  Expect(frame.nodes.at(1).id == 1);
  Expect(frame.nodes.at(2).id == 3);
  Expect(frame.nodes.at(2).parent == 1);
  Expect(frame.nodes.at(3).id == 2);
  Expect(frame.nodes.at(3).parent == 0);
}

void TestTouchingBoxesNeitherOverlapNorLeaveAGapAtScaleTwo() {
  Scene scene(2);
  // Three growing boxes of 200/3 units: 133.33, 266.67 and 400 pixels.
  app::SetBox row;
  row.window = 1;
  row.node = 0;
  row.direction = app::Direction::kRow;
  row.align = app::Align::kStretch;
  Expect(scene.Trees().Apply(row).has_value());
  for (std::uint32_t i = 1; i <= 3; ++i) {
    scene.Add(i, 0, NodeKind::kBox);
    app::SetBox box;
    box.window = 1;
    box.node = i;
    box.item.grow = 1;
    box.item.width = 0;
    Expect(scene.Trees().Apply(box).has_value());
  }
  const ResolvedFrame frame = scene.Resolved();
  Expect(Is(Node(frame, 1).device, {0, 0, 133, 200}));
  Expect(Is(Node(frame, 2).device, {133, 0, 134, 200}));
  Expect(Is(Node(frame, 3).device, {267, 0, 133, 200}));
}

void TestEdgesRoundHalvesUp() {
  Scene scene(1.5);
  scene.Box(1, 0, 1, 1, 1, 1);
  scene.Box(2, 0, 3, 3, 1, 1);
  const ResolvedFrame frame = scene.Resolved();
  // 1.5 to 3 rounds to 2 to 3; 4.5 to 6 rounds to 5 to 6.
  Expect(Is(Node(frame, 1).device, {2, 2, 1, 1}));
  Expect(Is(Node(frame, 2).device, {5, 5, 1, 1}));
  Expect(frame.content == (PixelRect{0, 0, 300, 150}));
}

void TestAnOffsetMovesANodeAndItsChildrenAfterLayout() {
  Scene scene;
  scene.Box(1, 0, 10, 10, 50, 50);
  scene.Box(2, 1, 5, 5, 10, 10);
  scene.Box(3, 0, 10, 10, 50, 50);
  app::SetBox moved;
  moved.window = 1;
  moved.node = 1;
  moved.item.x = 10;
  moved.item.y = 10;
  moved.item.width = 50;
  moved.item.height = 50;
  moved.item.offset_x = "20";
  moved.item.offset_y = "-5";
  Expect(scene.Trees().Apply(moved).has_value());
  const ResolvedFrame frame = scene.Resolved();
  Expect(Is(Node(frame, 1).device, {30, 5, 50, 50}));
  Expect(Is(Node(frame, 2).device, {35, 10, 10, 10}));
  Expect(Is(Node(frame, 3).device, {10, 10, 50, 50}));
  Expect(Node(frame, 1).box.x == 30);
}

void TestAPercentageOffsetIsAShareOfTheParentsBoxLessItsPadding() {
  Scene scene;
  app::SetBox parent;
  parent.window = 1;
  parent.node = 1;
  parent.item.width = 100;
  parent.item.height = 60;
  parent.container.padding_left = "10";
  parent.container.padding_right = "10";
  parent.container.padding_top = "10";
  parent.container.padding_bottom = "10";
  scene.Add(1, 0, NodeKind::kBox);
  Expect(scene.Trees().Apply(parent).has_value());
  scene.Add(2, 1, NodeKind::kBox);
  app::SetBox child;
  child.window = 1;
  child.node = 2;
  child.item.width = 10;
  child.item.height = 10;
  child.item.offset_x = "50%";
  child.item.offset_y = "25%";
  Expect(scene.Trees().Apply(child).has_value());
  const ResolvedFrame frame = scene.Resolved();
  // The inside is 80 by 40: 40 across and 10 down.
  Expect(Node(frame, 2).box.x == 50);
  Expect(Node(frame, 2).box.y == 20);
}

void TestOpacityMultipliesDownAndScalesTheColours() {
  Scene scene;
  scene.Box(1, 0, 0, 0, 50, 50, "#ff0000", 128);
  scene.Box(2, 1, 0, 0, 10, 10, "#00ff00", 128);
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).opacity == 128);
  Expect(Node(frame, 1).fill == (Colour{255, 0, 0, 128}));
  Expect(Node(frame, 2).opacity == 64);
  Expect(Node(frame, 2).fill == (Colour{0, 255, 0, 64}));
}

void TestAClipCutsTheChildrenToTheBoxAndNotTheBox() {
  Scene scene;
  scene.Box(1, 0, 10, 10, 20, 20, "", 255, true);
  scene.Box(2, 1, 10, 10, 50, 50);
  scene.Box(3, 1, 100, 0, 5, 5);
  const ResolvedFrame frame = scene.Resolved();
  Expect(Is(Node(frame, 1).clip, {0, 0, 200, 100}));
  Expect(Is(Node(frame, 2).clip, {10, 10, 20, 20}));
  Expect(Is(Node(frame, 2).visible, {20, 20, 10, 10}));
  // Wholly outside the box that clips it: not drawn.
  Expect(Node(frame, 3).visible.Empty());
}

void TestAScrollAListAndAFieldAlwaysClipTheirChildren() {
  Scene scene;
  scene.Add(1, 0, NodeKind::kScroll);
  app::SetScroll scroll;
  scroll.window = 1;
  scroll.node = 1;
  scroll.item.width = 50;
  scroll.item.height = 50;
  Expect(scene.Trees().Apply(scroll).has_value());
  scene.Add(2, 1, NodeKind::kBox);
  app::SetBox content;
  content.window = 1;
  content.node = 2;
  content.item.height = 400;
  Expect(scene.Trees().Apply(content).has_value());
  scene.Add(3, 2, NodeKind::kBox);
  app::SetBox far;
  far.window = 1;
  far.node = 3;
  far.item.y = 300;
  far.item.width = 5;
  far.item.height = 5;
  Expect(scene.Trees().Apply(far).has_value());
  const ResolvedFrame frame = scene.Resolved();
  Expect(Is(Node(frame, 1).child_clip, {0, 0, 50, 50}));
  Expect(Node(frame, 3).visible.Empty());
}

void TestANodeWhollyOutsideTheContentBoxIsNotDrawnAndItsTextIsNotLaidOut() {
  Scene scene;
  scene.Text(1, 0, 500, 500, 50, 20, "outside");
  scene.Text(2, 0, 10, 10, 50, 20, "inside");
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).visible.Empty());
  Expect(Node(frame, 1).text == nullptr);
  Expect(Node(frame, 2).text != nullptr);
  Expect(!Node(frame, 2).visible.Empty());
  // Only the text drawn is shaped: the fake's run calls name it.
  Expect(scene.Shaper().RunCalls().size() == 1);
}

void TestATextIsLaidOutAtItsBoxAndCentredOnItsHeight() {
  Scene scene;
  scene.Text(1, 0, 10, 10, 100, 40, "abc");
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &text = Node(frame, 1);
  Expect(text.text != nullptr);
  Expect(text.text->lines.size() == 1);
  Expect(text.text_origin.x == 10);
  // A 16-high line centred in 40.
  Expect(text.text_origin.y == 10 + 12);
}

void TestATextHigherThanItsBoxStartsAtItsTop() {
  Scene scene;
  scene.Text(1, 0, 10, 10, 100, 20, "a\nb");
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).text_origin.y == 10);
}

void TestAnEmptyFieldShowsItsPlaceholderInThePlaceholderColour() {
  Scene scene;
  scene.Add(1, 0, NodeKind::kField);
  app::SetField field;
  field.window = 1;
  field.node = 1;
  field.item.width = 100;
  field.item.height = 30;
  field.placeholder = "name";
  field.colour = "button.text";
  field.max_length = 10;
  field.enabled = true;
  Expect(scene.Trees().Apply(field).has_value());
  const ResolvedFrame empty = scene.Resolved();
  Expect(Node(empty, 1).text != nullptr);
  Expect(Node(empty, 1).text->width == 40);
  Expect(Node(empty, 1).colour ==
         solibre::display::testing::SampleColour(
             solibre::display::ColourRole::kFieldPlaceholder, Variant::kLight));
  field.text = "ab";
  Expect(scene.Trees().Apply(field).has_value());
  const ResolvedFrame filled = scene.Resolved();
  Expect(Node(filled, 1).text->width == 20);
  Expect(Node(filled, 1).colour ==
         solibre::display::testing::SampleColour(
             solibre::display::ColourRole::kButtonText, Variant::kLight));
}

// A list, node 1, of `rows` rows of 20 units in a box of 100 by 60, with the
// rows `held` built as texts.
void AddList(Scene &scene, std::uint32_t rows,
             const std::set<std::uint32_t> &held) {
  scene.Add(1, 0, NodeKind::kList);
  app::SetList list;
  list.window = 1;
  list.node = 1;
  list.item.width = 100;
  list.item.height = 60;
  list.rows = rows;
  list.row_height = 20;
  Expect(scene.Trees().Apply(list).has_value());
  for (const std::uint32_t row : held) {
    scene.Add(10 + row, 1, NodeKind::kText, row);
  }
}

// Covers: toolkit-demo R42: a row the worker does not hold is a box in the
// placeholder colour, for the rows the list shows only.
void TestAListShowsEachRowItDoesNotHoldAsAPlaceholderBox() {
  Scene scene;
  AddList(scene, 10, {0});
  // jscpd:ignore-start (cases repeat their setup so each reads alone)
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &list = Node(frame, 1);
  Expect(list.placeholders.size() == 2);
  Expect(Is(list.placeholders.at(0), {0, 20, 100, 20}));
  Expect(Is(list.placeholders.at(1), {0, 40, 100, 20}));
  Expect(
      // jscpd:ignore-end
      list.placeholder ==
      solibre::display::testing::SampleColour(
          solibre::display::ColourRole::kListRowPlaceholder, Variant::kLight));
}

void TestPlaceholdersAreInDevicePixelsAndEndWithTheRows() {
  Scene scene(2);
  AddList(scene, 2, {});
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &list = Node(frame, 1);
  Expect(list.placeholders.size() == 2);
  Expect(Is(list.placeholders.at(1), {0, 40, 200, 40}));
}

void TestAListThatHoldsItsShownRowsHasNoPlaceholders() {
  Scene scene;
  AddList(scene, 10, {0, 1, 2});
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).placeholders.empty());
}

void TestARowTheAppBuildsTakesItsPlaceholderAway() {
  Scene scene;
  AddList(scene, 10, {});
  ResolvedFrame before;
  scene.Resolve(before);
  scene.Add(11, 1, NodeKind::kText, 1);
  ResolvedFrame after;
  scene.Resolve(after);
  Expect(Node(before, 1).placeholders.size() == 3);
  Expect(Node(after, 1).placeholders.size() == 2);
  Expect(!Diff(before, after).Empty());
}

// A scroll, node 1, of 100 by 50 at (10, 10), over a box, node 2, of
// `content` units, and a small box, node 3, 300 units down in it.
void AddScroll(Scene &scene, int content) {
  // jscpd:ignore-start (cases repeat their setup so each reads alone)
  scene.Add(1, 0, NodeKind::kScroll);
  app::SetScroll scroll;
  scroll.window = 1;
  scroll.node = 1;
  scroll.item.x = 10;
  scroll.item.y = 10;
  scroll.item.width = 100;
  scroll.item.height = 50;
  Expect(scene.Trees().Apply(scroll).has_value());
  scene.Box(2, 1, 0, 0, 100, content);
  // jscpd:ignore-end
  scene.Box(3, 2, 0, 300, 5, 5);
}

// What a scroller shows: node 1 is moved by `offset` and shows `indicator`.
solibre::display::ScrollsOf ScrollOne(double offset, double indicator = 0) {
  return [offset, indicator](std::uint32_t node) {
    return node == 1
               ? std::optional(solibre::display::ScrollShown{offset, indicator})
               : std::nullopt;
  };
}

// Covers: toolkit-demo R38, R40: the content of a scroll is moved up by its
// offset, and the scroll's own box stays.
void TestAScrollsContentIsMovedUpByItsOffsetAndItsBoxStays() {
  Scene scene;
  AddScroll(scene, 400);
  scene.Scrolls(ScrollOne(280));
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).box.y == 10);
  Expect(Is(Node(frame, 1).visible, {10, 10, 100, 50}));
  Expect(Node(frame, 2).box.y == -270);
  Expect(Node(frame, 3).box.y == 30);
  Expect(Is(Node(frame, 3).device, {10, 30, 5, 5}));
  Expect(Is(Node(frame, 3).visible, {10, 30, 5, 5}));
  // The content is cut to the scroll's box wherever it is moved.
  Expect(Is(Node(frame, 2).visible, {10, 10, 100, 50}));
}

void TestAScrollShowsItsContentFromTheTopWhenNoOffsetIsGiven() {
  Scene scene;
  AddScroll(scene, 400);
  Expect(Node(scene.Resolved(), 3).visible.Empty());
  scene.Scrolls([](std::uint32_t) { return std::nullopt; });
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 2).box.y == 10);
  Expect(Node(frame, 3).visible.Empty());
}

void TestNestedScrollsAddTheirOffsets() {
  Scene scene;
  AddScroll(scene, 400);
  scene.Add(4, 2, NodeKind::kScroll);
  app::SetScroll inner;
  inner.window = 1;
  inner.node = 4;
  inner.item.y = 30;
  inner.item.width = 50;
  inner.item.height = 20;
  Expect(scene.Trees().Apply(inner).has_value());
  scene.Box(5, 4, 0, 0, 5, 5);
  scene.Scrolls(
      [](std::uint32_t node) -> std::optional<solibre::display::ScrollShown> {
        if (node == 1) {
          return solibre::display::ScrollShown{10, 0};
        }
        return node == 4 ? std::optional(solibre::display::ScrollShown{20, 0})
                         : std::nullopt;
      });
  const ResolvedFrame frame = scene.Resolved();
  // The inner scroll is moved by the outer one; its content by its own.
  Expect(Node(frame, 4).box.y == 10 - 10 + 30);
  Expect(Node(frame, 5).box.y == 30 - 20);
}

// Covers: toolkit-demo R38, R42: the rows a list shows follow its offset, and
// so do the placeholders of the ones its app has not built.
void TestAListsRowsAndPlaceholdersFollowItsOffset() {
  Scene scene;
  AddList(scene, 10, {2});
  scene.Scrolls(ScrollOne(40));
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 12).box.y == 0);
  const ResolvedNode &list = Node(frame, 1);
  Expect(list.placeholders.size() == 2);
  Expect(Is(list.placeholders.at(0), {0, 20, 100, 20}));
  Expect(Is(list.placeholders.at(1), {0, 40, 100, 20}));
  Expect(Is(Node(frame, 1).visible, {0, 0, 100, 60}));
}

// Covers: toolkit-demo R40: the indicator's thumb is 4 units wide and 2 units
// in from the node's right edge, in `scroll.indicator`.
void TestTheIndicatorIsTheThumbOfTheOffsetInTheNodesColourFaded() {
  Scene scene;
  AddScroll(scene, 200);
  scene.Scrolls(ScrollOne(30, 1));
  const ResolvedFrame shown = scene.Resolved();
  const ResolvedNode &node = Node(shown, 1);
  // 24 units long (the least), 5.2 below the top: (50 - 24) * 30 / 150.
  Expect(Is(node.indicator, {104, 15, 4, 24}));
  Expect(node.indicator_colour ==
         solibre::display::testing::SampleColour(
             solibre::display::ColourRole::kScrollIndicator, Variant::kLight));
  Scene half;
  AddScroll(half, 200);
  half.Scrolls(ScrollOne(30, 0.5));
  const ResolvedFrame faded = half.Resolved();
  const ResolvedNode &fading = Node(faded, 1);
  Expect(Is(fading.indicator, {104, 15, 4, 24}));
  Expect(fading.indicator_colour.alpha == 128);
  Expect(fading.indicator_colour.red == node.indicator_colour.red);
}

void TestTheIndicatorIsInDevicePixelsAtScaleTwo() {
  Scene scene(2);
  AddScroll(scene, 200);
  scene.Scrolls(ScrollOne(30, 1));
  Expect(Is(Node(scene.Resolved(), 1).indicator, {208, 30, 8, 48}));
}

void TestNoIndicatorShowsFadedOutOrOverContentThatFits() {
  Scene gone;
  AddScroll(gone, 200);
  gone.Scrolls(ScrollOne(30, 0));
  Expect(Node(gone.Resolved(), 1).indicator.Empty());
  Scene fits;
  AddScroll(fits, 50);
  fits.Scrolls(ScrollOne(0, 1));
  Expect(Node(fits.Resolved(), 1).indicator.Empty());
  Scene none;
  AddScroll(none, 200);
  Expect(Node(none.Resolved(), 1).indicator.Empty());
}

void TestAMovedScrollDamagesItsBoxAndAFadedIndicatorDoesToo() {
  Scene scene;
  AddScroll(scene, 400);
  scene.Scrolls(ScrollOne(0));
  const ResolvedFrame before = scene.Resolved();
  scene.Scrolls(ScrollOne(100));
  const ResolvedFrame after = scene.Resolved();
  const Region moved = Diff(before, after);
  Expect(moved.Covers({10, 10, 100, 50}));
  scene.Scrolls(ScrollOne(100, 1));
  const Region shown = Diff(after, scene.Resolved());
  Expect(!shown.Empty());
  Expect(shown.Covers({104, 10, 4, 24}));
}

// What a scroller shows with its scroll bar: node 1 moved by `offset`, the bar
// `bar` shown, and its thumb in the given state.
solibre::display::ScrollsOf BarOne(double offset, double bar,
                                   bool hover = false, bool pressed = false) {
  return [=](std::uint32_t node) {
    return node == 1 ? std::optional(solibre::display::ScrollShown{
                           offset, 0.7, bar, hover, pressed})
                     : std::nullopt;
  };
}

// Covers: toolkit-demo R72, R73: the band is the node's full height and the
// bar's width at its right edge, and the thumb is 4 less than it and 2 in.
void TestTheBandAndThumbAreTheBarsWidthAtTheRightEdgeWhetherTheBarShowsOrNot() {
  Scene scene;
  AddScroll(scene, 200);
  scene.Scrolls(BarOne(30, 0));
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &node = Node(frame, 1);
  Expect(Is(node.band, {98, 10, 12, 50}));
  Expect(Is(node.thumb, {100, 15, 8, 24}));
  // Hidden: no track and no colours, and the indicator waits for the bar.
  Expect(node.thumb_radius == 0);
  Expect(!node.indicator.Empty());
}

void TestTheBandAndThumbAreInDevicePixelsAndHaveRoundedEnds() {
  Scene scene(2);
  AddScroll(scene, 200);
  scene.Scrolls(BarOne(30, 1));
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &node = Node(frame, 1);
  Expect(Is(node.band, {196, 20, 24, 100}));
  Expect(Is(node.thumb, {200, 30, 16, 48}));
  // Half its width, 8 units, as device pixels.
  Expect(node.thumb_radius == 8);
}

void TestAShownBarHasTheColoursOfItsTrackAndItsThumbInItsState() {
  using solibre::display::ColourRole;
  using solibre::display::testing::SampleColour;
  const auto thumb_in = [](bool hover, bool pressed) {
    Scene scene;
    AddScroll(scene, 200);
    scene.Scrolls(BarOne(30, 1, hover, pressed));
    const ResolvedFrame frame = scene.Resolved();
    return Node(frame, 1).thumb_colour;
  };
  Scene scene;
  AddScroll(scene, 200);
  scene.Scrolls(BarOne(30, 1));
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).track_colour ==
         SampleColour(ColourRole::kScrollBarTrack, Variant::kLight));
  Expect(thumb_in(false, false) ==
         SampleColour(ColourRole::kScrollBarThumb, Variant::kLight));
  Expect(thumb_in(true, false) ==
         SampleColour(ColourRole::kScrollBarThumbHover, Variant::kLight));
  Expect(thumb_in(false, true) ==
         SampleColour(ColourRole::kScrollBarThumbPressed, Variant::kLight));
  Expect(thumb_in(true, true) ==
         SampleColour(ColourRole::kScrollBarThumbPressed, Variant::kLight));
}

void TestAFadingBarFadesItsTrackAndThumbAndTheBarReplacesTheIndicator() {
  Scene scene;
  AddScroll(scene, 200);
  scene.Scrolls(BarOne(30, 0.5));
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).track_colour.alpha == 128);
  Expect(Node(frame, 1).thumb_colour.alpha == 128);
  // The indicator was given as shown, and is not drawn while the bar is.
  Expect(Node(frame, 1).indicator.Empty());
  Scene gone;
  AddScroll(gone, 200);
  gone.Scrolls(BarOne(30, 0));
  const ResolvedFrame hidden = gone.Resolved();
  Expect(Node(hidden, 1).track_colour.alpha == 0);
  Expect(Node(hidden, 1).thumb_colour.alpha == 0);
  Expect(!Node(hidden, 1).indicator.Empty());
}

void TestContentThatFitsHasNoBandNoThumbAndNoBar() {
  Scene scene;
  AddScroll(scene, 50);
  scene.Scrolls(BarOne(0, 1));
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).band.Empty());
  Expect(Node(frame, 1).thumb.Empty());
  Expect(Node(frame, 1).track_colour.alpha == 0);
}

void TestTheBandIsCutToTheScrollsClip() {
  Scene scene;
  scene.Box(7, 0, 0, 0, 105, 100, "", 255, true);
  scene.Add(1, 7, NodeKind::kScroll);
  app::SetScroll scroll;
  scroll.window = 1;
  scroll.node = 1;
  scroll.item.x = 10;
  scroll.item.y = 10;
  scroll.item.width = 100;
  scroll.item.height = 50;
  Expect(scene.Trees().Apply(scroll).has_value());
  scene.Box(2, 1, 0, 0, 100, 200);
  scene.Scrolls(BarOne(30, 1));
  const ResolvedFrame frame = scene.Resolved();
  // The box that clips ends at 105: the band is 98 to 110, the thumb 100 to
  // 108.
  Expect(Is(Node(frame, 1).band, {98, 10, 7, 50}));
  Expect(Is(Node(frame, 1).thumb, {100, 15, 5, 24}));
}

void TestResolvingAgainKeepsTheFramesStorageAndSharesTheTexts() {
  Scene scene;
  scene.Text(1, 0, 10, 10, 100, 20, "abc");
  scene.Box(2, 0, 0, 0, 5, 5);
  ResolvedFrame frame;
  scene.Resolve(frame);
  const auto *storage = frame.nodes.data();
  const auto first_text = Node(frame, 1).text;
  scene.Resolve(frame);
  Expect(frame.nodes.data() == storage);
  Expect(frame.nodes.size() == 3);
  Expect(Node(frame, 1).text == first_text);
}

void TestTwoFramesOfTheSameTreeHaveNoDamage() {
  Scene scene;
  scene.Text(1, 0, 10, 10, 100, 20, "abc");
  scene.Box(2, 0, 0, 0, 5, 5, "#123456");
  const ResolvedFrame first = scene.Resolved();
  const ResolvedFrame second = scene.Resolved();
  Expect(Diff(first, second).Empty());
}

// jscpd:ignore-start (cases repeat their setup so each reads alone)
void TestAChangedNodeIsDamagedWhereItWasAndWhereItIs() {
  Scene scene;
  scene.Box(1, 0, 10, 10, 20, 20, "#ff0000");
  scene.Box(2, 0, 100, 10, 20, 20, "#0000ff");
  const ResolvedFrame before = scene.Resolved();
  scene.Box(1, 0, 40, 10, 20, 20, "#ff0000");
  // jscpd:ignore-end
  const ResolvedFrame after = scene.Resolved();
  const Region damage = Diff(before, after);
  Expect(damage.Covers({10, 10, 20, 20}));
  Expect(damage.Covers({40, 10, 20, 20}));
  Expect(!damage.Covers({100, 10, 20, 20}));
  Expect(damage.Area() == std::int64_t{2} * 20 * 20);
}

void TestAColourChangeDamagesOnlyTheNodesBox() {
  Scene scene;
  scene.Box(1, 0, 10, 10, 20, 20, "#ff0000");
  scene.Box(2, 0, 100, 10, 20, 20, "#0000ff");
  const ResolvedFrame before = scene.Resolved();
  scene.Box(2, 0, 100, 10, 20, 20, "#00ff00");
  const Region damage = Diff(before, scene.Resolved());
  Expect(damage.Area() == std::int64_t{20} * 20);
  Expect(damage.Covers({100, 10, 20, 20}));
}

void TestAnAddedOrRemovedNodeIsDamagedAndSoIsWhatFollowsIt() {
  Scene scene;
  scene.Box(1, 0, 10, 10, 20, 20, "#ff0000");
  const ResolvedFrame before = scene.Resolved();
  scene.Box(2, 0, 100, 10, 20, 20, "#0000ff");
  const ResolvedFrame with = scene.Resolved();
  Expect(Diff(before, with).Covers({100, 10, 20, 20}));
  Expect(Diff(before, with).Area() == std::int64_t{20} * 20);
  Expect(Diff(with, before).Covers({100, 10, 20, 20}));
}

void TestANewVariantDamagesTheWholeBuffer() {
  Scene scene;
  scene.Box(1, 0, 10, 10, 20, 20, "#ff0000");
  const ResolvedFrame light = scene.Resolved(Variant::kLight);
  const ResolvedFrame dark = scene.Resolved(Variant::kDark);
  Expect(Diff(light, dark).Covers({0, 0, 200, 100}));
}

void TestAChangeUnderAClipIsDamagedOnlyWhereItShows() {
  Scene scene;
  scene.Box(1, 0, 10, 10, 20, 20, "", 255, true);
  scene.Box(2, 1, 0, 0, 100, 100, "#ff0000");
  const ResolvedFrame before = scene.Resolved();
  scene.Box(2, 1, 0, 0, 100, 100, "#00ff00");
  const Region damage = Diff(before, scene.Resolved());
  Expect(damage.Area() == std::int64_t{20} * 20);
}

// Lists nested as deeply as the tree allows, each holding the next as its
// highest row, with the highest offsets, resolve to device pixels inside
// the conversion's clamp, which UBSan would catch a signed overflow in.
void TestListsNestedThirtyTwoDeepAtTheirHighestOffsetsResolveWithoutOverflow() {
  Scene scene(2);
  std::uint32_t parent = 0;
  for (std::uint32_t level = 1; level <= 32; ++level) {
    scene.Add(level, parent, NodeKind::kList, parent == 0 ? 0 : 999999);
    app::SetList list;
    list.window = 1;
    list.node = level;
    list.item.offset_x = "8192";
    list.item.offset_y = "8192";
    list.rows = 1000000;
    list.row_height = 1024;
    Expect(scene.Trees().Apply(list).has_value());
    parent = level;
  }
  const ResolvedFrame frame = scene.Resolved();
  Expect(frame.nodes.size() == 33);
  constexpr int kLimit = 1 << 24;
  for (const ResolvedNode &node : frame.nodes) {
    Expect(node.device.x >= -kLimit && node.device.x <= kLimit);
    Expect(node.device.y >= -kLimit && node.device.y <= kLimit);
    Expect(node.device.width >= 0 && node.device.width <= 2 * kLimit);
    Expect(node.device.height >= 0 && node.device.height <= 2 * kLimit);
  }
  Expect(Node(frame, 32).device.y == kLimit);
  Expect(Node(frame, 32).visible.Empty());
}

using solibre::display::ColourRole;
using solibre::display::ControlStates;
using solibre::display::testing::SampleColour;

Colour Light(ColourRole role) { return SampleColour(role, Variant::kLight); }

void TestAButtonsFillFollowsItsStatesInR20sOrder() {
  Scene scene;
  scene.Button(1, 0, 10, 10, 40, 20);
  scene.Text(2, 1, 0, 0, 30, 10, "ok");
  const auto fill = [&](ControlStates states) {
    scene.States([states](std::uint32_t id) {
      return id == 1 ? states : ControlStates{};
    });
    return Node(scene.Resolved(), 1).fill;
  };
  Expect(fill({}) == Light(ColourRole::kButtonFill));
  Expect(fill({false, false, true, false}) ==
         Light(ColourRole::kButtonFillHover));
  Expect(fill({false, true, true, false}) ==
         Light(ColourRole::kButtonFillPressed));
  // The theme defines no `.focus` of this role, so the focus changes nothing.
  Expect(fill({false, false, false, true}) == Light(ColourRole::kButtonFill));
  Expect(fill({true, true, true, true}) ==
         Light(ColourRole::kButtonFillDisabled));
}

void TestADisabledButtonIsDisabledWithoutBeingToldSo() {
  Scene scene;
  scene.Button(1, 0, 10, 10, 40, 20, false);
  scene.Text(2, 1, 0, 0, 30, 10, "ok");
  scene.States([](std::uint32_t) { return ControlStates{}; });
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).fill == Light(ColourRole::kButtonFillDisabled));
  Expect(Node(frame, 2).colour == Light(ColourRole::kButtonTextDisabled));
}

void TestANodeInsideAControlTakesTheControlsStates() {
  Scene scene;
  scene.Button(1, 0, 10, 10, 40, 20);
  scene.Text(2, 1, 0, 0, 30, 10, "ok");
  scene.Text(3, 0, 60, 10, 30, 10, "out");
  scene.States([](std::uint32_t id) {
    return id == 1 ? ControlStates{true, false, false, false} : ControlStates{};
  });
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 2).colour == Light(ColourRole::kButtonTextDisabled));
  // Another text, outside the button, is none of its states.
  Expect(Node(frame, 3).colour == Light(ColourRole::kButtonText));
}

// jscpd:ignore-start (cases repeat their setup so each reads alone)
void TestARoleNestedInTwoControlsFollowsTheInnermost() {
  Scene scene;
  scene.Add(1, 0, NodeKind::kList);
  app::SetList list;
  list.window = 1;
  list.node = 1;
  list.item.width = 100;
  list.item.height = 80;
  // jscpd:ignore-end
  list.rows = 2;
  list.row_height = 40;
  Expect(scene.Trees().Apply(list).has_value());
  scene.Add(2, 1, NodeKind::kButton, 0);
  scene.Button(2, 1, 0, 0, 100, 40);
  scene.Text(3, 2, 0, 0, 30, 10, "in");
  scene.Add(4, 1, NodeKind::kText, 1);
  app::SetText text;
  text.window = 1;
  text.node = 4;
  text.item.width = 30;
  text.item.height = 10;
  text.text = "row";
  text.colour = "button.text";
  Expect(scene.Trees().Apply(text).has_value());
  scene.States([](std::uint32_t id) {
    return id == 1 ? ControlStates{true, false, false, false} : ControlStates{};
  });
  const ResolvedFrame frame = scene.Resolved();
  // The text of the row follows the list; the text of the button inside the
  // list, the button.
  Expect(Node(frame, 4).colour == Light(ColourRole::kButtonTextDisabled));
  Expect(Node(frame, 3).colour == Light(ColourRole::kButtonText));
}

void TestAFocusedFieldTakesItsFocusBorderAndADisabledOneItsFill() {
  Scene scene;
  scene.Field(1, 0, 10, 10, 60, 20);
  // jscpd:ignore-start (cases repeat their setup so each reads alone)
  scene.Field(2, 0, 10, 40, 60, 20, false);
  scene.States([](std::uint32_t id) {
    return id == 1 ? ControlStates{false, false, false, true} : ControlStates{};
  });
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).border == Light(ColourRole::kFieldBorderFocus));
  // jscpd:ignore-end
  Expect(Node(frame, 2).fill == Light(ColourRole::kFieldFillDisabled));
}

void TestAFocusedControlHasARingTwoUnitsOutsideInTheRingColour() {
  Scene scene;
  scene.Button(1, 0, 10, 10, 40, 20);
  scene.Button(2, 0, 100, 10, 40, 20);
  scene.States([](std::uint32_t id) {
    return id == 1 ? ControlStates{false, false, false, true} : ControlStates{};
  });
  const ResolvedFrame frame = scene.Resolved();
  Expect(Is(Node(frame, 1).ring, {8, 8, 44, 24}));
  Expect(Node(frame, 1).ring_colour == Light(ColourRole::kFocusRing));
  // The button's radius is 8, so the ring's is 10.
  Expect(Node(frame, 1).ring_radius == 10);
  Expect(Node(frame, 2).ring.Empty());
}

void TestTheRingIsTwoUnitsWideInDevicePixelsAtScaleTwoAndCutToTheClip() {
  Scene scene(2);
  scene.Button(1, 0, 0, 0, 40, 20);
  scene.States(
      [](std::uint32_t) { return ControlStates{false, false, false, true}; });
  const ResolvedFrame frame = scene.Resolved();
  // The window's content box cuts the ring where the button is at its edge.
  Expect(Is(Node(frame, 1).ring, {0, 0, 84, 44}));
  Expect(Node(frame, 1).ring_radius == 20);
}

void TestARingChangeDamagesTheRingAndNotTheWholeButton() {
  Scene scene;
  scene.Button(1, 0, 20, 20, 40, 20);
  scene.States([](std::uint32_t) { return ControlStates{}; });
  const ResolvedFrame before = scene.Resolved();
  scene.States(
      [](std::uint32_t) { return ControlStates{false, false, false, true}; });
  const Region damage = Diff(before, scene.Resolved());
  Expect(damage.Covers({18, 18, 44, 24}));
}

void TestAStateChangeMovesTheColourOverTheStateDurationEasedOut() {
  Scene scene;
  scene.Button(1, 0, 10, 10, 40, 20);
  const auto hover = [](bool on) {
    return
        [on](std::uint32_t) { return ControlStates{false, false, on, false}; };
  };
  scene.States(hover(false));
  constexpr std::int64_t kStart = 1'000'000;
  constexpr std::int64_t kMs = 1000;
  Expect(Node(scene.ResolvedAt(kStart), 1).fill ==
         Light(ColourRole::kButtonFill));
  scene.States(hover(true));
  // The first frame after the change still shows where it was.
  Expect(Node(scene.ResolvedAt(kStart + kMs), 1).fill ==
         Light(ColourRole::kButtonFill));
  const Colour from = Light(ColourRole::kButtonFill);
  const Colour to = Light(ColourRole::kButtonFillHover);
  const Colour half = Node(scene.ResolvedAt(kStart + kMs + 60 * kMs), 1).fill;
  Expect(half ==
         solibre::display::Mix(
             from, to, solibre::display::Ease(app::Easing::kEaseOut, 0.5)));
  Expect(Node(scene.ResolvedAt(kStart + kMs + 120 * kMs), 1).fill == to);
}

using solibre::display::FieldShown;

// A field of "abcd" in the focus state, whose editor shows `shown`.
ResolvedFrame FieldFrame(Scene &scene, FieldShown shown, bool focus = true) {
  scene.TextField("abcd");
  scene.States([focus](std::uint32_t) {
    return ControlStates{false, false, false, focus};
  });
  scene.Shows([shown](std::uint32_t, const solibre::display::TextLayout &,
                      double) { return std::optional(shown); });
  return scene.Resolved();
}

void TestAFocusedFieldsCaretIsOneUnitWideAndALineHighAtTheBoundaryItFollows() {
  Scene scene;
  FieldShown shown;
  shown.caret = 2;
  const ResolvedFrame frame = FieldFrame(scene, shown);
  const ResolvedNode &field = Node(frame, 1);
  // The text starts at the box's left, and each letter is 10 pixels wide.
  Expect(field.caret.x == 40);
  Expect(field.caret.width == 1);
  Expect(field.caret.height == field.text->height);
  Expect(field.caret.y == field.text_origin.y);
  Expect(field.caret_colour == Light(ColourRole::kFieldCaret));
}

void TestTheCaretIsTwoPixelsWideAtScaleTwo() {
  Scene scene(2);
  FieldShown shown;
  shown.caret = 1;
  const ResolvedFrame frame = FieldFrame(scene, shown);
  Expect(Node(frame, 1).caret.width == 2);
  Expect(Node(frame, 1).caret.x == 40 + 20);
}

void TestNoCaretWithoutTheFocusOrWithoutAnEditor() {
  Scene scene;
  FieldShown shown;
  shown.caret = 2;
  Expect(Node(FieldFrame(scene, shown, false), 1).caret.Empty());
  Scene none;
  none.TextField("abcd");
  none.States(
      [](std::uint32_t) { return ControlStates{false, false, false, true}; });
  Expect(Node(none.Resolved(), 1).caret.Empty());
}

// Covers: toolkit-demo R28: a caret in its hidden half is not in the frame,
// and the selection still is.
void TestACaretInItsHiddenHalfIsLeftOutOfTheFrame() {
  Scene scene;
  FieldShown shown;
  shown.caret = 2;
  shown.selection = std::pair<std::size_t, std::size_t>{1, 3};
  shown.caret_shown = false;
  const ResolvedFrame frame = FieldFrame(scene, shown);
  Expect(Node(frame, 1).caret.Empty());
  Expect(!Node(frame, 1).selection.empty());
}

void TestTheCaretOfAnEmptyFieldIsAtItsStartAndALineHigh() {
  Scene scene;
  scene.TextField("");
  scene.States(
      [](std::uint32_t) { return ControlStates{false, false, false, true}; });
  scene.Shows([](std::uint32_t, const solibre::display::TextLayout &, double) {
    return std::optional(FieldShown{});
  });
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).caret.x == 20);
  Expect(Node(frame, 1).caret.height > 0);
}

void TestASelectionIsDrawnBehindTheTextAsOneBoxAcrossItsGraphemes() {
  Scene scene;
  FieldShown shown;
  shown.caret = 3;
  shown.selection = std::pair<std::size_t, std::size_t>{1, 3};
  const ResolvedFrame frame = FieldFrame(scene, shown);
  const ResolvedNode &field = Node(frame, 1);
  Expect(field.selection.size() == 1);
  Expect(field.selection.at(0).x == 30);
  Expect(field.selection.at(0).width == 20);
  Expect(field.selection.at(0).y == field.text_origin.y);
  Expect(field.selection.at(0).height == field.text->height);
  Expect(field.selection_colour == Light(ColourRole::kFieldSelection));
}

void TestASelectionShowsWithoutTheFocusButIsCutToTheFieldsBox() {
  Scene scene;
  FieldShown shown;
  shown.caret = 4;
  shown.selection = std::pair<std::size_t, std::size_t>{0, 4};
  shown.scroll = 25;
  const ResolvedFrame frame = FieldFrame(scene, shown, false);
  const ResolvedNode &field = Node(frame, 1);
  Expect(field.caret.Empty());
  Expect(field.selection.size() == 1);
  // The text is scrolled 25 left, so its first 25 pixels are outside the box.
  Expect(field.selection.at(0).x == 20);
  Expect(field.selection.at(0).width == 15);
}

void TestTheScrollMovesTheTextLeftByItsPixels() {
  Scene scene;
  FieldShown shown;
  shown.scroll = 15;
  const ResolvedFrame frame = FieldFrame(scene, shown);
  Expect(Node(frame, 1).text_origin.x == 20 - 15);
}

void TestTheEditorIsToldTheLayoutAndTheWidthBetweenThePaddings() {
  Scene scene;
  scene.TextField("abcd");
  double width = 0;
  std::size_t stops = 0;
  scene.Shows([&](std::uint32_t id, const solibre::display::TextLayout &layout,
                  double inner) {
    Expect(id == 1);
    width = inner;
    stops = layout.stops.size();
    return std::optional<FieldShown>{};
  });
  (void)scene.Resolved();
  Expect(width == 100);
  Expect(stops == 5);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEveryNodeIsInTreeOrderWithItsBufferAndBackground();
  TestTouchingBoxesNeitherOverlapNorLeaveAGapAtScaleTwo();
  TestEdgesRoundHalvesUp();
  TestAnOffsetMovesANodeAndItsChildrenAfterLayout();
  TestAPercentageOffsetIsAShareOfTheParentsBoxLessItsPadding();
  TestOpacityMultipliesDownAndScalesTheColours();
  TestAClipCutsTheChildrenToTheBoxAndNotTheBox();
  TestAScrollAListAndAFieldAlwaysClipTheirChildren();
  TestANodeWhollyOutsideTheContentBoxIsNotDrawnAndItsTextIsNotLaidOut();
  TestATextIsLaidOutAtItsBoxAndCentredOnItsHeight();
  TestATextHigherThanItsBoxStartsAtItsTop();
  TestAnEmptyFieldShowsItsPlaceholderInThePlaceholderColour();
  TestAListShowsEachRowItDoesNotHoldAsAPlaceholderBox();
  TestPlaceholdersAreInDevicePixelsAndEndWithTheRows();
  TestAListThatHoldsItsShownRowsHasNoPlaceholders();
  TestARowTheAppBuildsTakesItsPlaceholderAway();
  TestAScrollsContentIsMovedUpByItsOffsetAndItsBoxStays();
  TestAScrollShowsItsContentFromTheTopWhenNoOffsetIsGiven();
  TestNestedScrollsAddTheirOffsets();
  TestAListsRowsAndPlaceholdersFollowItsOffset();
  TestTheIndicatorIsTheThumbOfTheOffsetInTheNodesColourFaded();
  TestTheIndicatorIsInDevicePixelsAtScaleTwo();
  TestNoIndicatorShowsFadedOutOrOverContentThatFits();
  TestAMovedScrollDamagesItsBoxAndAFadedIndicatorDoesToo();
  TestTheBandAndThumbAreTheBarsWidthAtTheRightEdgeWhetherTheBarShowsOrNot();
  TestTheBandAndThumbAreInDevicePixelsAndHaveRoundedEnds();
  TestAShownBarHasTheColoursOfItsTrackAndItsThumbInItsState();
  TestAFadingBarFadesItsTrackAndThumbAndTheBarReplacesTheIndicator();
  TestContentThatFitsHasNoBandNoThumbAndNoBar();
  TestTheBandIsCutToTheScrollsClip();
  TestResolvingAgainKeepsTheFramesStorageAndSharesTheTexts();
  TestTwoFramesOfTheSameTreeHaveNoDamage();
  TestAChangedNodeIsDamagedWhereItWasAndWhereItIs();
  TestAColourChangeDamagesOnlyTheNodesBox();
  TestAnAddedOrRemovedNodeIsDamagedAndSoIsWhatFollowsIt();
  TestANewVariantDamagesTheWholeBuffer();
  TestAChangeUnderAClipIsDamagedOnlyWhereItShows();
  TestListsNestedThirtyTwoDeepAtTheirHighestOffsetsResolveWithoutOverflow();
  TestAButtonsFillFollowsItsStatesInR20sOrder();
  TestADisabledButtonIsDisabledWithoutBeingToldSo();
  TestANodeInsideAControlTakesTheControlsStates();
  TestARoleNestedInTwoControlsFollowsTheInnermost();
  TestAFocusedFieldTakesItsFocusBorderAndADisabledOneItsFill();
  TestAFocusedControlHasARingTwoUnitsOutsideInTheRingColour();
  TestTheRingIsTwoUnitsWideInDevicePixelsAtScaleTwoAndCutToTheClip();
  TestARingChangeDamagesTheRingAndNotTheWholeButton();
  TestAStateChangeMovesTheColourOverTheStateDurationEasedOut();
  TestAFocusedFieldsCaretIsOneUnitWideAndALineHighAtTheBoundaryItFollows();
  TestTheCaretIsTwoPixelsWideAtScaleTwo();
  TestNoCaretWithoutTheFocusOrWithoutAnEditor();
  TestACaretInItsHiddenHalfIsLeftOutOfTheFrame();
  TestTheCaretOfAnEmptyFieldIsAtItsStartAndALineHigh();
  TestASelectionIsDrawnBehindTheTextAsOneBoxAcrossItsGraphemes();
  TestASelectionShowsWithoutTheFocusButIsCutToTheFieldsBox();
  TestTheScrollMovesTheTextLeftByItsPixels();
  TestTheEditorIsToldTheLayoutAndTheWidthBetweenThePaddings();
  return check_status();
}
