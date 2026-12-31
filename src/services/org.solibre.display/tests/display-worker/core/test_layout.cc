// Covers: toolkit-demo R11, R12, R13, R69, R38; toolkit-parts R70
//
// The layout of a tree: CSS flexbox for `row` and `column` (justify, align,
// align-self, gap, padding, grow, shrink, min and max), R12's `none`
// placement, R13's content sizes (text through the layouter), a scroll's
// content and a list's rows, the share an offset's percentage is of, and
// the work a pass does, counted.
#include "core/layout.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "core/scene_tree.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "rule_unicode.h"
#include "scene/text_layout.h"

// The numbers are the cases' boxes. The fake shaper gives each code point 10
// pixels of advance and a line 16 high.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Layout;
using solibre::display::LayOut;
using solibre::display::RectF;
using solibre::display::ResolveOffset;
using solibre::display::SceneTrees;
using solibre::display::SizeD;
using solibre::display::TextLayouter;
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::display::Theme;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::RuleUnicode;
using solibre::display::testing::SampleTheme;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
// jscpd:ignore-end

// What a box or button case sets besides its place.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that each case fills in.
struct Look {
  app::Direction direction = app::Direction::kNone;
  app::Justify justify = app::Justify::kStart;
  app::Align align = app::Align::kStart;
  std::string gap = "0";
  std::string padding = "0";
  int x = 0;
  int y = 0;
  int width = -1;
  int height = -1;
  int min_width = 0;
  int min_height = 0;
  int max_width = -1;
  int max_height = -1;
  int grow = 0;
  int shrink = 1;
  app::AlignSelf self = app::AlignSelf::kAuto;
  bool hidden = false;
  app::Overlay overlay = app::Overlay::kNone;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

app::Item ItemOf(const Look &look) {
  app::Item item;
  item.x = look.x;
  item.y = look.y;
  item.width = look.width;
  item.height = look.height;
  item.min_width = look.min_width;
  item.min_height = look.min_height;
  item.max_width = look.max_width;
  item.max_height = look.max_height;
  item.grow = static_cast<std::uint16_t>(look.grow);
  item.shrink = static_cast<std::uint16_t>(look.shrink);
  item.align_self = look.self;
  item.overlay = look.overlay;
  return item;
}

app::Container ContainerOf(const Look &look) {
  app::Container container;
  container.padding_left = look.padding;
  container.padding_top = look.padding;
  container.padding_right = look.padding;
  container.padding_bottom = look.padding;
  return container;
}

// The fixture's window 1, of 200 by 100, which cannot be resized.
app::CreateWindow Window1() {
  return {.window = 1,
          .title = "t",
          .width = 200,
          .height = 100,
          .min_width = 64,
          .min_height = 64,
          .resizable = false};
}

// A window 1 of 200 by 100 and the layout of what the app made of it.
class Fixture {
 public:
  explicit Fixture(std::size_t cache = 512, double scale = 1)
      : trees_(1),
        layouter_(shaper_, unicode_, scale, cache),
        theme_(SampleTheme()) {
    Add(Window1());
  }

  void Node(std::uint32_t node, std::uint32_t parent, app::NodeKind kind,
            std::uint32_t row = 0) {
    Add(app::NodeAdd{.window = 1,
                     .node = node,
                     .parent = parent,
                     .kind = kind,
                     .row = row,
                     .before = 0});
  }

  // A box (or the root, node 0) under `parent`, as row `row` of a list.
  void Box(std::uint32_t node, std::uint32_t parent, const Look &look,
           std::uint32_t row = 0) {
    if (node != 0) {
      Node(node, parent, app::NodeKind::kBox, row);
    }
    app::SetBox box;
    box.window = 1;
    box.node = node;
    box.item = ItemOf(look);
    box.container = ContainerOf(look);
    box.direction = look.direction;
    box.justify = look.justify;
    box.align = look.align;
    box.gap = look.gap;
    box.hidden = look.hidden;
    Add(box);
  }

  // A checkbox, which lays its children out as a box does.
  void Choice(std::uint32_t node, std::uint32_t parent, const Look &look) {
    Node(node, parent, app::NodeKind::kChoice);
    app::SetChoice choice;
    choice.window = 1;
    choice.node = node;
    choice.item = ItemOf(look);
    choice.container = ContainerOf(look);
    choice.direction = look.direction;
    choice.justify = look.justify;
    choice.align = look.align;
    choice.gap = look.gap;
    choice.item.enabled = true;
    Add(choice);
  }

  // A divider 1 unit wide of `pane`, a sibling box, set to `width`.
  void Divider(std::uint32_t node, std::uint32_t parent, std::uint32_t pane,
               int width) {
    Node(node, parent, app::NodeKind::kDivider);
    app::SetDivider divider;
    divider.window = 1;
    divider.node = node;
    Look thin;
    thin.width = 1;
    thin.height = 50;
    divider.item = ItemOf(thin);
    divider.pane = pane;
    divider.width = width;
    divider.min = 0;
    divider.max = 400;
    divider.item.enabled = true;
    Add(divider);
  }

  void Region(std::uint32_t node, std::uint32_t parent, const Look &look) {
    Node(node, parent, app::NodeKind::kRegion);
    Add(app::SetRegion{.window = 1, .node = node, .item = ItemOf(look)});
  }

  void Text(std::uint32_t node, std::uint32_t parent, const std::string &text,
            app::TextWrap wrap = app::TextWrap::kNone, const Look &look = {}) {
    Node(node, parent, app::NodeKind::kText);
    app::SetText set;
    set.window = 1;
    set.node = node;
    set.item = ItemOf(look);
    set.text = text;
    set.wrap = wrap;
    Add(set);
  }

  void Field(std::uint32_t node, std::uint32_t parent,
             const std::string &placeholder, const Look &look = {}) {
    Node(node, parent, app::NodeKind::kField);
    app::SetField set;
    set.window = 1;
    set.node = node;
    set.item = ItemOf(look);
    set.container = ContainerOf(look);
    set.placeholder = placeholder;
    set.max_length = 10;
    Add(set);
  }

  void Scroll(std::uint32_t node, std::uint32_t parent, const Look &look,
              app::ScrollAxes axes = app::ScrollAxes::kVertical) {
    Node(node, parent, app::NodeKind::kScroll);
    Add(app::SetScroll{.window = 1,
                       .node = node,
                       .item = ItemOf(look),
                       .container = ContainerOf(look),
                       .axes = axes});
  }

  void List(std::uint32_t node, std::uint32_t parent, std::uint32_t rows,
            int row_height, const Look &look) {
    Node(node, parent, app::NodeKind::kList);
    Add(app::SetList{.window = 1,
                     .node = node,
                     .item = ItemOf(look),
                     .container = ContainerOf(look),
                     .rows = rows,
                     .row_height = row_height});
  }

  // A surface of w by h pixels, with its size auto.
  void Surface(std::uint32_t node, std::uint32_t w, std::uint32_t h) {
    Node(node, 0, app::NodeKind::kSurface);
    app::SetSurface surface;
    surface.window = 1;
    surface.node = node;
    surface.pixels.bytes = std::uint64_t{w} * h * 4;
    surface.pixel_width = w;
    surface.pixel_height = h;
    surface.stride = w * 4;
    const auto pixels = std::make_shared<const std::vector<std::uint32_t>>(
        std::size_t{w} * h, 0U);
    Expect(trees_.Apply(std::move(surface), pixels).has_value());
  }

  [[nodiscard]] Layout Laid(SizeD size = {.width = 200, .height = 100}) {
    (void)trees_.Commit();
    return LayOut(trees_.Committed(1)->tree, size, theme_, layouter_);
  }

  [[nodiscard]] FakeShaper &Shaper() { return shaper_; }

  // The committed node's item as the app set it.
  [[nodiscard]] const solibre::display::Item &ItemAt(std::uint32_t node) const {
    return trees_.Committed(1)->tree.Find(node)->item;
  }

  template <typename Message>
  void Add(Message message) {
    Expect(trees_.Apply(std::move(message)).has_value());
  }

 private:
  SceneTrees trees_;
  FakeShaper shaper_;
  RuleUnicode unicode_;
  TextLayouter layouter_;
  Theme theme_;
};

bool Is(const Layout &layout, std::uint32_t node, RectF want) {
  const auto box = layout.Box(node);
  return box && box->x == want.x && box->y == want.y &&
         box->width == want.width && box->height == want.height;
}

Look Fixed(int width, int height) {
  Look look;
  look.width = width;
  look.height = height;
  return look;
}

Look Row() {
  Look look;
  look.direction = app::Direction::kRow;
  return look;
}

Look Column() {
  Look look;
  look.direction = app::Direction::kColumn;
  return look;
}

// ----- `none`, as version 1.

void TestTheRootIsTheContentBoxWhateverItsOwnSize() {
  Fixture fixture;
  Look look = Fixed(9, 10);
  look.x = 7;
  look.y = 8;
  fixture.Box(0, 0, look);
  Expect(Is(fixture.Laid(), 0, {.x = 0, .y = 0, .width = 200, .height = 100}));
}

void TestANoneChildIsAtItsPlaceInsideItsParentsPaddingAtItsSize() {
  Fixture fixture;
  Look outer = Fixed(50, 40);
  outer.x = 10;
  outer.y = 20;
  outer.padding = "6";
  fixture.Box(5, 0, outer);
  Look inner = Fixed(20, 10);
  inner.x = 3;
  inner.y = 4;
  fixture.Region(6, 5, inner);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 5, {.x = 10, .y = 20, .width = 50, .height = 40}));
  // Only a scroll or a list makes a frame, so the child is from the content
  // box's top-left.
  Expect(Is(layout, 6, {.x = 19, .y = 30, .width = 20, .height = 10}));
}

// Covers: toolkit-showcase R19, R20
void TestAGrowingNoneChildTakesTheInnerWidthAndAStretchedOneTheInnerHeight() {
  Fixture fixture;
  Look outer = Fixed(100, 60);
  outer.padding = "5";
  fixture.Box(5, 0, outer);
  Look layer = Fixed(10, 10);
  layer.grow = 1;
  layer.self = app::AlignSelf::kStretch;
  layer.x = 2;
  fixture.Box(6, 5, layer);
  Look wide = Fixed(10, 10);
  wide.grow = 1;
  fixture.Box(7, 5, wide);
  Look tall = Fixed(10, 10);
  tall.self = app::AlignSelf::kStretch;
  fixture.Box(8, 5, tall);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 6, {.x = 7, .y = 5, .width = 90, .height = 50}));
  Expect(Is(layout, 7, {.x = 5, .y = 5, .width = 90, .height = 10}));
  Expect(Is(layout, 8, {.x = 5, .y = 5, .width = 10, .height = 50}));
}

// Covers: toolkit-showcase R22: a choice is a flex container, so its text sits
// after its mark's space by the gap, as in a row of a box.
void TestAChoiceLaysItsChildrenOutAsARow() {
  Fixture fixture;
  Look choice = Fixed(100, 20);
  choice.direction = app::Direction::kRow;
  choice.gap = "4";
  choice.padding = "2";
  fixture.Choice(5, 0, choice);
  fixture.Box(6, 5, Fixed(10, 10));
  fixture.Box(7, 5, Fixed(20, 10));
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 6, {.x = 2, .y = 2, .width = 10, .height = 10}));
  Expect(Is(layout, 7, {.x = 16, .y = 2, .width = 20, .height = 10}));
}

// Covers: toolkit-showcase R22: a choice of no set size is as wide as its
// padding and its children, in a row, so it is not left with its padding alone.
void TestAChoiceOfNoSizeIsItsPaddingAndItsChildren() {
  Fixture fixture;
  Look choice;
  choice.direction = app::Direction::kRow;
  choice.padding = "2";
  fixture.Choice(5, 0, choice);
  fixture.Box(6, 5, Fixed(10, 10));
  fixture.Box(7, 5, Fixed(20, 12));
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 5, {.x = 0, .y = 0, .width = 34, .height = 16}));
}

// Covers: toolkit-showcase R9: a divider's pane takes the divider's width,
// whatever its own item says, and the content beside it takes the rest.
void TestADividersPaneTakesTheDividersWidthWhateverItsItemSays() {
  Fixture fixture;
  Look row = Fixed(200, 50);
  row.direction = app::Direction::kRow;
  fixture.Box(4, 0, row);
  Look pane = Fixed(50, 50);
  pane.min_width = 30;
  pane.max_width = 60;
  fixture.Box(5, 4, pane);
  fixture.Divider(6, 4, 5, 120);
  Look content = Fixed(-1, 50);
  content.grow = 1;
  fixture.Box(7, 4, content);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 5, {.x = 0, .y = 0, .width = 120, .height = 50}));
  Expect(Is(layout, 6, {.x = 120, .y = 0, .width = 1, .height = 50}));
  Expect(Is(layout, 7, {.x = 121, .y = 0, .width = 79, .height = 50}));
}

// Covers: toolkit-showcase R9: the override is the layout's alone: the tree's
// pane keeps its own item, and a pane that no divider names is as its item
// says.
void TestTheOverrideLeavesTheTreeAsItWas() {
  Fixture fixture;
  Look row = Fixed(200, 50);
  row.direction = app::Direction::kRow;
  fixture.Box(4, 0, row);
  fixture.Box(5, 4, Fixed(50, 50));
  fixture.Divider(6, 4, 5, 120);
  fixture.Box(7, 4, Fixed(30, 50));
  fixture.Box(8, 0, Fixed(40, 10));
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 7, {.x = 121, .y = 0, .width = 30, .height = 50}));
  Expect(Is(layout, 8, {.x = 0, .y = 0, .width = 40, .height = 10}));
  Expect(fixture.ItemAt(5).width == 50);
}

// Covers: toolkit-showcase R9: a pane in a `none` box takes the divider's
// width too.
void TestAPaneOfANoneBoxTakesTheDividersWidth() {
  Fixture fixture;
  fixture.Box(4, 0, Fixed(200, 50));
  fixture.Box(5, 4, Fixed(50, 50));
  fixture.Divider(6, 4, 5, 90);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 5, {.x = 0, .y = 0, .width = 90, .height = 50}));
}

void TestANoneBoxsAutoSizeIsItsChildrensFurthestEdgesPlusPadding() {
  Fixture fixture;
  Look box;
  box.x = 10;
  box.y = 20;
  box.padding = "2";
  fixture.Box(5, 0, box);
  Look first = Fixed(20, 10);
  first.x = 3;
  first.y = 4;
  fixture.Region(6, 5, first);
  Look second = Fixed(5, 50);
  second.x = 30;
  second.y = 1;
  fixture.Region(7, 5, second);
  // Right edge 35 and bottom edge 51, plus padding of 2 on all four sides.
  Expect(Is(fixture.Laid(), 5, {.x = 10, .y = 20, .width = 39, .height = 55}));
}

void TestARegionIsZeroByZeroAndASurfaceItsPixelsInUnits() {
  Fixture fixture;
  Look region;
  region.x = 4;
  region.y = 5;
  fixture.Region(5, 0, region);
  fixture.Surface(6, 3, 2);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 5, {.x = 4, .y = 5, .width = 0, .height = 0}));
  Expect(Is(layout, 6, {.x = 0, .y = 0, .width = 3, .height = 2}));
  Expect(layout.Ids().size() == 3);
  Expect(!layout.Box(9).has_value());
}

// ----- Flexbox.

void TestARowPlacesItsChildrenOneAfterAnotherWithTheGap() {
  Fixture fixture;
  Look row = Row();
  row.gap = "5";
  fixture.Box(0, 0, row);
  fixture.Region(1, 0, Fixed(30, 20));
  fixture.Region(2, 0, Fixed(40, 20));
  fixture.Region(3, 0, Fixed(50, 20));
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 1, {.x = 0, .y = 0, .width = 30, .height = 20}));
  Expect(Is(layout, 2, {.x = 35, .y = 0, .width = 40, .height = 20}));
  Expect(Is(layout, 3, {.x = 80, .y = 0, .width = 50, .height = 20}));
}

// Covers: toolkit-parts R70
void TestAHiddenBoxAndItsContentTakeNoSpaceInARow() {
  Fixture fixture;
  Look row = Row();
  row.gap = "5";
  fixture.Box(0, 0, row);
  fixture.Region(1, 0, Fixed(30, 20));
  Look hidden = Fixed(40, 20);
  hidden.hidden = true;
  fixture.Box(2, 0, hidden);
  fixture.Region(3, 2, Fixed(5, 5));
  fixture.Region(4, 0, Fixed(50, 20));
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 1, {.x = 0, .y = 0, .width = 30, .height = 20}));
  Expect(!layout.Box(2).has_value());
  Expect(!layout.Box(3).has_value());
  Expect(Is(layout, 4, {.x = 35, .y = 0, .width = 50, .height = 20}));
}

// Covers: toolkit-parts R70
void TestAHiddenBoxIsNoPartOfItsParentsContentSize() {
  Fixture fixture;
  fixture.Box(0, 0, {});
  const Look parent = {};
  fixture.Box(1, 0, parent);
  fixture.Region(2, 1, Fixed(30, 20));
  Look hidden = Fixed(150, 90);
  hidden.hidden = true;
  fixture.Box(3, 1, hidden);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 1, {.x = 0, .y = 0, .width = 30, .height = 20}));
  Expect(!layout.Box(3).has_value());
}

// Covers: toolkit-parts R70
void TestAHiddenBoxShownAgainIsLaidOutAgain() {
  Fixture fixture;
  const Look column = Column();
  fixture.Box(0, 0, column);
  Look hidden = Fixed(40, 20);
  hidden.hidden = true;
  fixture.Box(1, 0, hidden);
  fixture.Region(2, 0, Fixed(30, 10));
  Expect(Is(fixture.Laid(), 2, {.x = 0, .y = 0, .width = 30, .height = 10}));
  app::SetBox shown;
  shown.window = 1;
  shown.node = 1;
  shown.item = ItemOf(hidden);
  fixture.Add(shown);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 1, {.x = 0, .y = 0, .width = 40, .height = 20}));
  Expect(Is(layout, 2, {.x = 0, .y = 20, .width = 30, .height = 10}));
}

void TestAColumnPlacesItsChildrenOneBelowAnotherInsideItsPadding() {
  Fixture fixture;
  Look column = Column();
  column.padding = "10";
  column.gap = "4";
  fixture.Box(0, 0, column);
  fixture.Region(1, 0, Fixed(30, 20));
  fixture.Region(2, 0, Fixed(40, 25));
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 1, {.x = 10, .y = 10, .width = 30, .height = 20}));
  Expect(Is(layout, 2, {.x = 10, .y = 34, .width = 40, .height = 25}));
}

void TestAGapAndPaddingMayNameTheThemesTokens() {
  Fixture fixture;
  Look row = Row();
  row.gap = "card.gap";
  row.padding = "card.padding";
  fixture.Box(0, 0, row);
  fixture.Region(1, 0, Fixed(10, 10));
  fixture.Region(2, 0, Fixed(10, 10));
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 1, {.x = 24, .y = 24, .width = 10, .height = 10}));
  Expect(Is(layout, 2, {.x = 42, .y = 24, .width = 10, .height = 10}));
}

void TestJustifyPlacesTheChildrenAlongTheMainAxis() {
  const auto laid = [](app::Justify justify) {
    Fixture fixture;
    Look row = Row();
    row.justify = justify;
    fixture.Box(0, 0, row);
    fixture.Region(1, 0, Fixed(20, 10));
    fixture.Region(2, 0, Fixed(20, 10));
    return fixture.Laid();
  };
  const Layout centre = laid(app::Justify::kCentre);
  Expect(Is(centre, 1, {.x = 80, .y = 0, .width = 20, .height = 10}));
  Expect(Is(centre, 2, {.x = 100, .y = 0, .width = 20, .height = 10}));
  const Layout end = laid(app::Justify::kEnd);
  Expect(Is(end, 1, {.x = 160, .y = 0, .width = 20, .height = 10}));
  Expect(Is(end, 2, {.x = 180, .y = 0, .width = 20, .height = 10}));
  const Layout between = laid(app::Justify::kSpaceBetween);
  Expect(Is(between, 1, {.x = 0, .y = 0, .width = 20, .height = 10}));
  Expect(Is(between, 2, {.x = 180, .y = 0, .width = 20, .height = 10}));
  const Layout start = laid(app::Justify::kStart);
  Expect(Is(start, 2, {.x = 20, .y = 0, .width = 20, .height = 10}));
}

void TestSpaceBetweenWithOneChildStartsIt() {
  Fixture one;
  Look row = Row();
  row.justify = app::Justify::kSpaceBetween;
  one.Box(0, 0, row);
  one.Region(1, 0, Fixed(20, 10));
  Expect(Is(one.Laid(), 1, {.x = 0, .y = 0, .width = 20, .height = 10}));
}

void TestAlignPlacesTheChildrenAcrossTheMainAxis() {
  const auto laid = [](app::Align align) {
    Fixture fixture;
    Look row = Row();
    row.align = align;
    fixture.Box(0, 0, row);
    fixture.Region(1, 0, Fixed(20, 20));
    Look stretched;
    stretched.width = 20;
    fixture.Box(2, 0, stretched);
    return fixture.Laid();
  };
  const Layout start = laid(app::Align::kStart);
  Expect(Is(start, 1, {.x = 0, .y = 0, .width = 20, .height = 20}));
  Expect(Is(start, 2, {.x = 20, .y = 0, .width = 20, .height = 0}));
  const Layout centre = laid(app::Align::kCentre);
  Expect(Is(centre, 1, {.x = 0, .y = 40, .width = 20, .height = 20}));
  const Layout end = laid(app::Align::kEnd);
  Expect(Is(end, 1, {.x = 0, .y = 80, .width = 20, .height = 20}));
  const Layout stretch = laid(app::Align::kStretch);
  Expect(Is(stretch, 1, {.x = 0, .y = 0, .width = 20, .height = 20}));
  Expect(Is(stretch, 2, {.x = 20, .y = 0, .width = 20, .height = 100}));
}

void TestAlignSelfOverridesTheContainersAlign() {
  Fixture fixture;
  fixture.Box(0, 0, Row());
  Look end = Fixed(20, 20);
  end.self = app::AlignSelf::kEnd;
  fixture.Region(1, 0, end);
  Look centre = Fixed(20, 20);
  centre.self = app::AlignSelf::kCentre;
  fixture.Region(2, 0, centre);
  Look stretched;
  stretched.width = 20;
  stretched.self = app::AlignSelf::kStretch;
  fixture.Box(3, 0, stretched);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 1, {.x = 0, .y = 80, .width = 20, .height = 20}));
  Expect(Is(layout, 2, {.x = 20, .y = 40, .width = 20, .height = 20}));
  Expect(Is(layout, 3, {.x = 40, .y = 0, .width = 20, .height = 100}));
}

void TestAColumnsStretchGivesTheChildrenItsWidth() {
  Fixture fixture;
  Look column = Column();
  column.align = app::Align::kStretch;
  column.padding = "10";
  fixture.Box(0, 0, column);
  Look child;
  child.height = 20;
  fixture.Box(1, 0, child);
  Expect(Is(fixture.Laid(), 1, {.x = 10, .y = 10, .width = 180, .height = 20}));
}

void TestGrowSharesTheFreeSpaceByTheFactors() {
  Fixture fixture;
  fixture.Box(0, 0, Row());
  Look first = Fixed(20, 10);
  first.grow = 1;
  fixture.Region(1, 0, first);
  Look second = Fixed(20, 10);
  second.grow = 3;
  fixture.Region(2, 0, second);
  fixture.Region(3, 0, Fixed(20, 10));
  const Layout layout = fixture.Laid();
  // 140 free: 35 to the first, 105 to the second.
  Expect(Is(layout, 1, {.x = 0, .y = 0, .width = 55, .height = 10}));
  Expect(Is(layout, 2, {.x = 55, .y = 0, .width = 125, .height = 10}));
  Expect(Is(layout, 3, {.x = 180, .y = 0, .width = 20, .height = 10}));
}

void TestShrinkTakesFromTheChildrenByFactorAndSize() {
  Fixture fixture;
  fixture.Box(0, 0, Row());
  fixture.Region(1, 0, Fixed(150, 10));
  Look second = Fixed(150, 10);
  second.shrink = 3;
  fixture.Region(2, 0, second);
  const Layout layout = fixture.Laid();
  // 100 over: 25 from the first, 75 from the second.
  Expect(Is(layout, 1, {.x = 0, .y = 0, .width = 125, .height = 10}));
  Expect(Is(layout, 2, {.x = 125, .y = 0, .width = 75, .height = 10}));
}

void TestAChildThatMayNotShrinkKeepsItsSize() {
  Fixture fixture;
  fixture.Box(0, 0, Row());
  Look first = Fixed(150, 10);
  first.shrink = 0;
  fixture.Region(1, 0, first);
  fixture.Region(2, 0, Fixed(150, 10));
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 1, {.x = 0, .y = 0, .width = 150, .height = 10}));
  Expect(Is(layout, 2, {.x = 150, .y = 0, .width = 50, .height = 10}));
}

void TestMaxAndMinBoundWhatGrowAndShrinkGive() {
  Fixture grows;
  grows.Box(0, 0, Row());
  Look capped = Fixed(20, 10);
  capped.grow = 1;
  capped.max_width = 50;
  grows.Region(1, 0, capped);
  Look free = Fixed(20, 10);
  free.grow = 1;
  grows.Region(2, 0, free);
  const Layout grown = grows.Laid();
  Expect(Is(grown, 1, {.x = 0, .y = 0, .width = 50, .height = 10}));
  Expect(Is(grown, 2, {.x = 50, .y = 0, .width = 150, .height = 10}));

  Fixture shrinks;
  shrinks.Box(0, 0, Row());
  Look held = Fixed(150, 10);
  held.min_width = 120;
  shrinks.Region(1, 0, held);
  shrinks.Region(2, 0, Fixed(150, 10));
  const Layout shrunk = shrinks.Laid();
  Expect(Is(shrunk, 1, {.x = 0, .y = 0, .width = 120, .height = 10}));
  Expect(Is(shrunk, 2, {.x = 120, .y = 0, .width = 80, .height = 10}));
}

void TestAMaximumOfZeroHoldsAGrowingChildAtZero() {
  Fixture fixture;
  fixture.Box(0, 0, Row());
  Look none = Fixed(20, 10);
  none.grow = 1;
  none.max_width = 0;
  fixture.Region(1, 0, none);
  Look free = Fixed(20, 10);
  free.grow = 1;
  fixture.Region(2, 0, free);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 1, {.x = 0, .y = 0, .width = 0, .height = 10}));
  Expect(Is(layout, 2, {.x = 0, .y = 0, .width = 200, .height = 10}));
}

void TestALengthOfZeroIsALengthAndNotAuto() {
  // A text of 100 by 16 whose width and height are 0 is 0 by 0, in a row and
  // in a column, though auto would give its content's size.
  Fixture in_row;
  in_row.Box(0, 0, Row());
  in_row.Text(1, 0, "0123456789", app::TextWrap::kNone, Fixed(0, 0));
  const Layout row = in_row.Laid();
  Expect(Is(row, 1, {.x = 0, .y = 0, .width = 0, .height = 0}));

  Fixture in_column;
  in_column.Box(0, 0, Column());
  in_column.Text(1, 0, "0123456789", app::TextWrap::kNone, Fixed(0, 0));
  const Layout column = in_column.Laid();
  Expect(Is(column, 1, {.x = 0, .y = 0, .width = 0, .height = 0}));
}

void TestAMinimumDefaultsToZeroSoAnAutoChildShrinksBelowItsContent() {
  Fixture fixture;
  fixture.Box(0, 0, Row());
  fixture.Text(1, 0, "0123456789");
  fixture.Text(2, 0, "abcdefghij");
  // Two texts of 100 do not fit 150: each gives up 25.
  const Layout layout = fixture.Laid({.width = 150, .height = 100});
  Expect(Is(layout, 1, {.x = 0, .y = 0, .width = 75, .height = 16}));
  Expect(Is(layout, 2, {.x = 75, .y = 0, .width = 75, .height = 16}));
}

void TestMinAndMaxHeightBoundAStretchedChild() {
  Fixture fixture;
  Look row = Row();
  row.align = app::Align::kStretch;
  fixture.Box(0, 0, row);
  Look capped;
  capped.width = 20;
  capped.max_height = 30;
  fixture.Box(1, 0, capped);
  Expect(Is(fixture.Laid(), 1, {.x = 0, .y = 0, .width = 20, .height = 30}));
}

void TestARowsAutoSizeIsItsChildrenSideBySidePlusGapsAndPadding() {
  Fixture fixture;
  Look row = Row();
  row.gap = "5";
  row.padding = "2";
  fixture.Box(1, 0, row);
  fixture.Region(2, 1, Fixed(30, 20));
  fixture.Region(3, 1, Fixed(40, 25));
  // 30 + 5 + 40 and 4 of padding wide; the higher child and 4 high.
  Expect(Is(fixture.Laid(), 1, {.x = 0, .y = 0, .width = 79, .height = 29}));
}

void TestAColumnsAutoSizeIsItsChildrenStackedPlusGapsAndPadding() {
  Fixture fixture;
  Look column = Column();
  column.gap = "5";
  column.padding = "2";
  fixture.Box(1, 0, column);
  fixture.Region(2, 1, Fixed(30, 20));
  fixture.Region(3, 1, Fixed(40, 25));
  Expect(Is(fixture.Laid(), 1, {.x = 0, .y = 0, .width = 44, .height = 54}));
}

void TestAScrollAndAListsAutoSizeIsItsPaddingAlone() {
  Fixture fixture;
  Look padded;
  padded.padding = "3";
  fixture.Scroll(1, 0, padded);
  fixture.List(2, 0, 10, 20, padded);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 1, {.x = 0, .y = 0, .width = 6, .height = 6}));
  Expect(Is(layout, 2, {.x = 0, .y = 0, .width = 6, .height = 6}));
}

// ----- Content sizes of text and fields.

void TestATextsAutoSizeIsItsWidestLineByItsLinesHeight() {
  Fixture fixture;
  fixture.Box(0, 0, Row());
  fixture.Text(1, 0, "abc");
  fixture.Text(2, 0, "");
  fixture.Text(3, 0, "ab\ncdef");
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 1, {.x = 0, .y = 0, .width = 30, .height = 16}));
  Expect(Is(layout, 2, {.x = 30, .y = 0, .width = 0, .height = 16}));
  Expect(Is(layout, 3, {.x = 30, .y = 0, .width = 40, .height = 32}));
}

// A stretched column holding a 50 high spacer and the wrapping text "aaa bbb
// ccc" as node 2.
void AddWrappedTextInAColumn(Fixture &fixture) {
  Look column = Column();
  column.align = app::Align::kStretch;
  fixture.Box(0, 0, column);
  fixture.Box(1, 0, Fixed(-1, 50));
  fixture.Text(2, 0, "aaa bbb ccc", app::TextWrap::kWords);
}

void TestAWrappedTextsHeightFollowsTheWidthItIsGiven() {
  Fixture fixture;
  AddWrappedTextInAColumn(fixture);
  // At 70 wide "aaa bbb" fits a line and "ccc" is the next; at 110, one line.
  const Layout narrow = fixture.Laid({.width = 70, .height = 100});
  Expect(Is(narrow, 2, {.x = 0, .y = 50, .width = 70, .height = 32}));
  const Layout wide = fixture.Laid({.width = 110, .height = 100});
  Expect(Is(wide, 2, {.x = 0, .y = 50, .width = 110, .height = 16}));
}

void TestAFieldsAutoSizeIsItsPlaceholderPlusPadding() {
  Fixture fixture;
  Look padded;
  padded.padding = "4";
  fixture.Field(1, 0, "name", padded);
  Expect(Is(fixture.Laid(), 1, {.x = 0, .y = 0, .width = 48, .height = 24}));
}

// Covers: text-editor R4: a text area's box is a field's.
void TestATextAreasAutoSizeIsALineOfItsFontPlusPadding() {
  Fixture fixture;
  Look padded;
  padded.padding = "4";
  fixture.Node(1, 0, app::NodeKind::kTextArea);
  app::SetTextArea set;
  set.window = 1;
  set.node = 1;
  set.container = ContainerOf(padded);
  set.font = "font.body";
  fixture.Add(set);
  // No text to measure: the padding and one line of the font, 16 high.
  Expect(Is(fixture.Laid(), 1, {.x = 0, .y = 0, .width = 8, .height = 24}));
}

// Covers: system-settings R11, Scene nodes: a switch's auto width is 40 units
// and its auto height 24, at any scale, and a length it is given wins.
void TestASwitchsAutoSizeIs40By24Units() {
  for (const double scale : {1.0, 2.0}) {
    Fixture fixture(512, scale);
    fixture.Node(1, 0, app::NodeKind::kSwitch);
    fixture.Add(app::SetSwitch{
        .window = 1, .node = 1, .item = app::Item{}, .on = false, .seen = 0});
    Expect(Is(fixture.Laid(), 1, {.x = 0, .y = 0, .width = 40, .height = 24}));
  }
  Fixture fixture;
  fixture.Node(1, 0, app::NodeKind::kSwitch);
  app::SetSwitch given{
      .window = 1, .node = 1, .item = app::Item{}, .on = false, .seen = 0};
  given.item.width = 60;
  fixture.Add(given);
  Expect(Is(fixture.Laid(), 1, {.x = 0, .y = 0, .width = 60, .height = 24}));
}

// Covers: toolkit-demo R13, text-editor R4
void TestContentSizesAreInUnitsWhenTheScaleIsNotOne() {
  Fixture fixture(512, 2);
  fixture.Box(0, 0, Row());
  Look padded;
  padded.padding = "4";
  fixture.Field(1, 0, "name", padded);
  fixture.Text(2, 0, "abc");
  fixture.Node(3, 0, app::NodeKind::kTextArea);
  app::SetTextArea set;
  set.window = 1;
  set.node = 3;
  set.container = ContainerOf(padded);
  set.font = "font.body";
  fixture.Add(set);
  // The shaper's pixels, 40 and 30 wide and 16 high, are half as many units.
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 1, {.x = 0, .y = 0, .width = 28, .height = 16}));
  Expect(Is(layout, 2, {.x = 28, .y = 0, .width = 15, .height = 8}));
  Expect(Is(layout, 3, {.x = 43, .y = 0, .width = 8, .height = 16}));
}

void TestAWrappedTextIsLaidOutInDevicePixelsAndSizedInUnits() {
  Fixture fixture(512, 2);
  AddWrappedTextInAColumn(fixture);
  // 45 units are 90 pixels: "aaa bbb" is 70 and fits a line, "ccc" is the next.
  Expect(Is(fixture.Laid({.width = 45, .height = 100}), 2,
            {.x = 0, .y = 50, .width = 45, .height = 16}));
}

// ----- Frames: a scroll's content, a list's rows, offsets.

// Node 1 is `scroll`, holding a column, node 2, of two regions, nodes 3 and 4,
// of 10 by 40 each.
void ScrollOfTwoTallRegions(Fixture &fixture, const Look &scroll) {
  fixture.Scroll(1, 0, scroll);
  fixture.Box(2, 1, Column());
  fixture.Region(3, 2, Fixed(10, 40));
  fixture.Region(4, 2, Fixed(10, 40));
}

void TestAScrollsContentIsAtItsWidthAndItsContentsHeight() {
  Fixture fixture;
  Look scroll = Fixed(100, 50);
  scroll.x = 10;
  scroll.y = 20;
  scroll.padding = "5";
  ScrollOfTwoTallRegions(fixture, scroll);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 1, {.x = 10, .y = 20, .width = 100, .height = 50}));
  // From the scroll's top-left, at its width less padding, as high as it is.
  Expect(Is(layout, 2, {.x = 5, .y = 5, .width = 90, .height = 80}));
  Expect(Is(layout, 3, {.x = 5, .y = 5, .width = 10, .height = 40}));
  Expect(Is(layout, 4, {.x = 5, .y = 45, .width = 10, .height = 40}));
}

void TestAListsRowsAreAtItsWidthAndRowHeight() {
  Fixture fixture;
  Look list = Fixed(100, 60);
  list.x = 10;
  list.y = 10;
  list.padding = "4";
  fixture.List(1, 0, 100, 20, list);
  fixture.Box(2, 1, Fixed(5, 5), 0);
  fixture.Box(3, 1, Fixed(5, 5), 3);
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 2, {.x = 4, .y = 4, .width = 92, .height = 20}));
  Expect(Is(layout, 3, {.x = 4, .y = 64, .width = 92, .height = 20}));
}

// A two-way view of 100 by 50 with 5 of padding, at node 1, holding `child`.
void TwoWayView(Fixture &fixture, const Look &child) {
  Look view = Fixed(100, 50);
  view.padding = "5";
  fixture.Scroll(1, 0, view, app::ScrollAxes::kBoth);
  fixture.Region(2, 1, child);
}

// Covers: canvas-slider R20: a two-way view's content is laid out at its own
// width and height.
void TestATwoWayViewsContentIsAtItsOwnSize() {
  Fixture fixture;
  TwoWayView(fixture, Fixed(300, 80));
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 2, {.x = 5, .y = 5, .width = 300, .height = 80}));
  Expect(layout.ContentWidth(1) == std::optional<double>(310));
  Expect(layout.ContentHeight(1) == std::optional<double>(90));
}

// Covers: canvas-slider R20: a two-way view's content is at least as large as
// the view on each axis, so an app can center a smaller picture in it.
void TestATwoWayViewsSmallContentFillsTheView() {
  Fixture fixture;
  TwoWayView(fixture, Fixed(10, 10));
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 2, {.x = 5, .y = 5, .width = 90, .height = 40}));
  Expect(layout.ContentWidth(1) == std::optional<double>(100));
  Expect(layout.ContentHeight(1) == std::optional<double>(50));
}

// Covers: canvas-slider R20: a two-way view with nothing in it has the view's
// size, and no other node has a content width.
void TestOnlyATwoWayViewHasAContentWidth() {
  Fixture fixture;
  Look padded = Fixed(100, 50);
  padded.padding = "6";
  fixture.Scroll(1, 0, padded, app::ScrollAxes::kBoth);
  fixture.Scroll(2, 0, padded);
  fixture.List(3, 0, 10, 20, padded);
  const Layout layout = fixture.Laid();
  Expect(layout.ContentWidth(1) == std::optional<double>(100));
  Expect(layout.ContentHeight(1) == std::optional<double>(50));
  Expect(!layout.ContentWidth(2).has_value());
  Expect(!layout.ContentWidth(3).has_value());
  Expect(!layout.ContentWidth(99).has_value());
}

// Covers: toolkit-demo R38: a scroll's content is as tall as its child and
// its padding, a list's as its rows and its padding.
void TestAScrollOrListHasAContentHeightThatTheOffsetIsHeldWithin() {
  Fixture fixture;
  Look scroll = Fixed(100, 50);
  scroll.padding = "5";
  ScrollOfTwoTallRegions(fixture, scroll);
  Look list = Fixed(100, 60);
  list.padding = "4";
  fixture.List(5, 0, 100, 20, list);
  fixture.Box(6, 5, Fixed(5, 5), 0);
  fixture.Scroll(7, 0, Fixed(100, 50));
  // A list whose app has built none of its rows is as tall as all of them.
  fixture.List(8, 0, 30, 20, Fixed(100, 60));
  const Layout layout = fixture.Laid();
  Expect(layout.ContentHeight(8) == std::optional<double>(600));
  Expect(layout.ContentHeight(1) == std::optional<double>(90));
  Expect(layout.ContentHeight(5) == std::optional<double>(2008));
  // A scroll with no content has the height of its padding alone.
  Expect(layout.ContentHeight(7) == std::optional<double>(0));
  // Nodes that do not scroll, and nodes not laid out, have none.
  Expect(!layout.ContentHeight(0).has_value());
  Expect(!layout.ContentHeight(2).has_value());
  Expect(!layout.ContentHeight(99).has_value());
}

void TestAScrollWithNoContentHasItsPaddingAndAListWithNoRowsBuiltAllItsRows() {
  Fixture fixture;
  Look padded = Fixed(100, 50);
  padded.padding = "6";
  fixture.Scroll(1, 0, padded);
  fixture.List(2, 0, 10, 20, padded);
  const Layout layout = fixture.Laid();
  Expect(layout.ContentHeight(1) == std::optional<double>(12));
  // The list's ten rows of 20 units, built or not, and its padding.
  Expect(layout.ContentHeight(2) == std::optional<double>(212));
}

void TestAPercentageOffsetIsAShareOfTheParentsBoxLessItsPadding() {
  Expect(ResolveOffset({.amount = 12.5, .percent = false}, 80) == 12.5);
  Expect(ResolveOffset({.amount = 50, .percent = true}, 80) == 40);
  Expect(ResolveOffset({.amount = -25, .percent = true}, 80) == -20);
  Fixture fixture;
  Look parent = Fixed(100, 60);
  parent.padding = "10";
  fixture.Box(1, 0, parent);
  fixture.Region(2, 1, {});
  const Layout layout = fixture.Laid();
  const auto &entries = layout.Entries();
  Expect(entries.size() == 3);
  Expect(entries.at(0).id == 0);
  Expect(entries.at(0).basis.width == 200);
  Expect(entries.at(1).id == 1);
  Expect(entries.at(1).parent == 0);
  Expect(entries.at(1).basis.width == 200);
  Expect(entries.at(2).id == 2);
  Expect(entries.at(2).parent == 1);
  Expect(entries.at(2).basis.width == 80);
  Expect(entries.at(2).basis.height == 40);
}

// The ids of the layout's entries, in order.
std::vector<std::uint32_t> EntryIds(const Layout &layout) {
  std::vector<std::uint32_t> ids;
  for (const auto &entry : layout.Entries()) {
    ids.push_back(entry.id);
  }
  return ids;
}

void TestTheEntriesComeInTreeOrder() {
  Fixture fixture;
  fixture.Box(1, 0, {});
  fixture.Region(3, 1, {});
  fixture.Box(2, 0, {});
  fixture.Region(4, 2, {});
  Expect(EntryIds(fixture.Laid()) == std::vector<std::uint32_t>{0, 1, 3, 2, 4});
}

void TestTheNodesWhoseBoxChangedAreReported() {
  Fixture fixture;
  Look row = Row();
  row.justify = app::Justify::kEnd;
  fixture.Box(1, 0, row);
  fixture.Region(2, 1, Fixed(20, 10));
  fixture.Region(3, 0, Fixed(5, 5));
  const Layout before = fixture.Laid({.width = 200, .height = 100});
  const Layout same = fixture.Laid({.width = 200, .height = 100});
  Expect(same.ChangedFrom(before).empty());
  const Layout after = fixture.Laid({.width = 300, .height = 100});
  // The root grew; the row, with no width of its own, stays as wide as its
  // child, so only the root changed.
  Expect(after.ChangedFrom(before) == std::vector<std::uint32_t>{0});
}

// ----- An overlay (toolkit-polish R27).

Look Overlaid() {
  Look look;
  look.overlay = app::Overlay::kBottomStart;
  return look;
}

// Covers: toolkit-polish R27: an overlaid child takes no room in the flow.
void TestAnOverlayTakesNoRoomInItsParentsFlow() {
  Fixture fixture;
  Look row = Row();
  row.width = 100;
  row.height = 40;
  row.gap = "5";
  fixture.Box(1, 0, row);
  Look overlay = Fixed(30, 10);
  overlay.overlay = app::Overlay::kBottomStart;
  fixture.Region(2, 1, overlay);
  fixture.Region(3, 1, Fixed(20, 10));
  fixture.Region(4, 1, Fixed(20, 10));
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 3, {.x = 0, .y = 0, .width = 20, .height = 10}));
  Expect(Is(layout, 4, {.x = 25, .y = 0, .width = 20, .height = 10}));
}

// Covers: toolkit-polish R27: it sits on its parent's bottom leading corner,
// padding or not, in a flow or a `none` parent.
void TestAnOverlaySitsAtItsParentsBottomLeadingCorner() {
  Fixture fixture;
  Look none = Fixed(100, 60);
  none.x = 10;
  none.y = 20;
  none.padding = "6";
  fixture.Box(1, 0, none);
  Look overlay = Fixed(30, 10);
  overlay.overlay = app::Overlay::kBottomStart;
  fixture.Region(2, 1, overlay);
  Look row = Row();
  row.width = 80;
  row.height = 40;
  row.x = 10;
  row.y = 90;
  fixture.Box(3, 0, row);
  fixture.Region(4, 3, overlay);
  const Layout layout = fixture.Laid({.width = 200, .height = 200});
  Expect(Is(layout, 2, {.x = 10, .y = 70, .width = 30, .height = 10}));
  Expect(Is(layout, 4, {.x = 10, .y = 120, .width = 30, .height = 10}));
}

// Covers: toolkit-polish R27: it sizes to its content, up to half its parent's
// width.
void TestAnOverlaySizesToItsContentUpToHalfItsParentsWidth() {
  Fixture fixture;
  fixture.Box(1, 0, Fixed(100, 60));
  fixture.Text(2, 1, "abc", app::TextWrap::kNone, Overlaid());
  fixture.Box(3, 0, Fixed(100, 60));
  fixture.Text(4, 3, "abcdefghijklmnopqrst", app::TextWrap::kNone, Overlaid());
  const Layout layout = fixture.Laid();
  Expect(Is(layout, 2, {.x = 0, .y = 44, .width = 30, .height = 16}));
  Expect(Is(layout, 4, {.x = 0, .y = 44, .width = 50, .height = 16}));
}

// Covers: toolkit-polish R27: it is placed after its siblings, so it is drawn
// and hit after them.
void TestAnOverlayIsPlacedAfterItsSiblings() {
  Fixture fixture;
  fixture.Box(1, 0, Fixed(100, 60));
  Look overlay = Fixed(30, 10);
  overlay.overlay = app::Overlay::kBottomStart;
  fixture.Region(2, 1, overlay);
  fixture.Box(3, 1, Fixed(20, 10));
  fixture.Region(4, 3, {});
  Expect(EntryIds(fixture.Laid()) == std::vector<std::uint32_t>{0, 1, 3, 4, 2});
}

// ----- Work done.

void TestAColumnOfAThousandAutoTextsShapesEachOnce() {
  Fixture fixture(1);
  fixture.Scroll(1, 0, Fixed(200, 100));
  fixture.Box(2, 1, Column());
  for (std::uint32_t i = 0; i < 1000; ++i) {
    fixture.Text(10 + i, 2, "row " + std::to_string(i));
  }
  const Layout layout = fixture.Laid();
  Expect(layout.Ids().size() == 1003);
  Expect(Is(layout, 2, {.x = 0, .y = 0, .width = 200, .height = 16000}));
  Expect(
      Is(layout, 1009, {.x = 0, .y = 16.0 * 999, .width = 70, .height = 16}));
  Expect(fixture.Shaper().RunCalls().size() == 1000);
}

void TestADeepNestOfAutoRowsIsLaidOutInTimeLinearInItsDepth() {
  Fixture fixture(1);
  std::uint32_t parent = 0;
  std::uint32_t node = 1;
  for (int level = 0; level < 16; ++level) {
    fixture.Box(node, parent, Row());
    fixture.Text(node + 1, node, "t" + std::to_string(level));
    parent = node;
    node += 2;
  }
  const Layout layout = fixture.Laid();
  Expect(layout.Ids().size() == 33);
  Expect(Is(layout, 1, {.x = 0, .y = 0, .width = 380, .height = 16}));
  // Each text is shaped once or twice, never again for each level above it.
  Expect(fixture.Shaper().RunCalls().size() <= std::size_t{2} * 16);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheRootIsTheContentBoxWhateverItsOwnSize();
  TestANoneChildIsAtItsPlaceInsideItsParentsPaddingAtItsSize();
  TestAGrowingNoneChildTakesTheInnerWidthAndAStretchedOneTheInnerHeight();
  TestAChoiceLaysItsChildrenOutAsARow();
  TestAChoiceOfNoSizeIsItsPaddingAndItsChildren();
  TestADividersPaneTakesTheDividersWidthWhateverItsItemSays();
  TestTheOverrideLeavesTheTreeAsItWas();
  TestAPaneOfANoneBoxTakesTheDividersWidth();
  TestANoneBoxsAutoSizeIsItsChildrensFurthestEdgesPlusPadding();
  TestARegionIsZeroByZeroAndASurfaceItsPixelsInUnits();
  TestARowPlacesItsChildrenOneAfterAnotherWithTheGap();
  TestAHiddenBoxAndItsContentTakeNoSpaceInARow();
  TestAHiddenBoxIsNoPartOfItsParentsContentSize();
  TestAHiddenBoxShownAgainIsLaidOutAgain();
  TestAColumnPlacesItsChildrenOneBelowAnotherInsideItsPadding();
  TestAGapAndPaddingMayNameTheThemesTokens();
  TestJustifyPlacesTheChildrenAlongTheMainAxis();
  TestSpaceBetweenWithOneChildStartsIt();
  TestAlignPlacesTheChildrenAcrossTheMainAxis();
  TestAlignSelfOverridesTheContainersAlign();
  TestAColumnsStretchGivesTheChildrenItsWidth();
  TestGrowSharesTheFreeSpaceByTheFactors();
  TestShrinkTakesFromTheChildrenByFactorAndSize();
  TestAChildThatMayNotShrinkKeepsItsSize();
  TestAMaximumOfZeroHoldsAGrowingChildAtZero();
  TestALengthOfZeroIsALengthAndNotAuto();
  TestMaxAndMinBoundWhatGrowAndShrinkGive();
  TestAMinimumDefaultsToZeroSoAnAutoChildShrinksBelowItsContent();
  TestMinAndMaxHeightBoundAStretchedChild();
  TestARowsAutoSizeIsItsChildrenSideBySidePlusGapsAndPadding();
  TestAColumnsAutoSizeIsItsChildrenStackedPlusGapsAndPadding();
  TestAScrollAndAListsAutoSizeIsItsPaddingAlone();
  TestATextsAutoSizeIsItsWidestLineByItsLinesHeight();
  TestAWrappedTextsHeightFollowsTheWidthItIsGiven();
  TestAFieldsAutoSizeIsItsPlaceholderPlusPadding();
  TestATextAreasAutoSizeIsALineOfItsFontPlusPadding();
  TestASwitchsAutoSizeIs40By24Units();
  TestContentSizesAreInUnitsWhenTheScaleIsNotOne();
  TestAWrappedTextIsLaidOutInDevicePixelsAndSizedInUnits();
  TestAScrollsContentIsAtItsWidthAndItsContentsHeight();
  TestAListsRowsAreAtItsWidthAndRowHeight();
  TestATwoWayViewsContentIsAtItsOwnSize();
  TestATwoWayViewsSmallContentFillsTheView();
  TestOnlyATwoWayViewHasAContentWidth();
  TestAScrollOrListHasAContentHeightThatTheOffsetIsHeldWithin();
  TestAScrollWithNoContentHasItsPaddingAndAListWithNoRowsBuiltAllItsRows();
  TestAPercentageOffsetIsAShareOfTheParentsBoxLessItsPadding();
  TestTheEntriesComeInTreeOrder();
  TestTheNodesWhoseBoxChangedAreReported();
  TestAnOverlayTakesNoRoomInItsParentsFlow();
  TestAnOverlaySitsAtItsParentsBottomLeadingCorner();
  TestAnOverlaySizesToItsContentUpToHalfItsParentsWidth();
  TestAnOverlayIsPlacedAfterItsSiblings();
  TestAColumnOfAThousandAutoTextsShapesEachOnce();
  TestADeepNestOfAutoRowsIsLaidOutInTimeLinearInItsDepth();
  return check_status();
}
