// Covers: toolkit-demo R11, R46, R8, R20, R22, R23, R24, R25, R26, R28, R29,
// R30, R31, R32, R33, R34, R35, R43, R46, R50, R38, R39, R40, R41, R42, R72,
// R73, R74, R75; system-settings R12, R28; files-app R37, R38, R43, R44;
// toolkit-parts R70
//
// One window's live model: it lays its committed tree out and resolves it
// into the frame that is drawn, only when its tree, its size, its variant or
// its theme changed; its damage is the difference from the frame before, and
// a window with nothing changed wants no frame.
#include "core/window_scene.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "core/frame.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "placed.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rule_unicode.h"
#include "scene/text_layout.h"

// The numbers are the cases' boxes and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::DrawList;
using solibre::display::PixelRect;
using solibre::display::Region;
using solibre::display::SceneTrees;
using solibre::display::SizeD;
using solibre::display::Styling;
using solibre::display::TextLayouter;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::testing::FixedWindow;
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::display::WindowScene;
using solibre::display::testing::Added;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::Placed;
using solibre::display::testing::RuleUnicode;
using solibre::display::testing::SampleTheme;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
// jscpd:ignore-end

constexpr std::int64_t kNow = 1000;
constexpr std::int64_t kMs = 1000;

// Window 1 of 100 by 80 and the scene over its committed tree.
class Rig {
 public:
  explicit Rig(double scale = 1)
      : trees_(1),
        layouter_(shaper_, unicode_, scale),
        theme_(SampleTheme()),
        styling_{.theme = &theme_, .text = &layouter_, .unicode = &unicode_} {
    Expect(trees_.Apply(FixedWindow(100, 80)).has_value());
    (void)trees_.Commit();
    scene_ = std::make_unique<WindowScene>(1, trees_.Committed(1)->tree);
  }

  // A box at (x, y) of 10 by 10, or a change to it.
  void Box(std::uint32_t node, int x, int y, const std::string &padding = "") {
    if (node != 0) {
      Ensure(node, app::NodeKind::kBox);
    }
    auto box = Placed<app::SetBox>(node, x, y, 10, 10);
    box.container.fill = "card.fill";
    box.container.padding_left = padding;
    Expect(trees_.Apply(box).has_value());
  }

  // Commits, shows the first frame and gives the window the focus.
  void CommitAndFocus() {
    Commit();
    (void)Frame();
    scene_->OnFocus(true, kNow);
  }

  // Node `node` of `kind` under the root, once.
  void Ensure(std::uint32_t node, app::NodeKind kind) {
    if (!added_.contains(node)) {
      Expect(trees_.Apply(Added(node, kind)).has_value());
      added_.insert(node);
    }
  }

  // Shows the window anew with what the app has set, as a window's first
  // commit does: its scene hears `OnCreate`, and of no commit.
  void Create() {
    (void)trees_.Commit();
    scene_ = std::make_unique<WindowScene>(1, trees_.Committed(1)->tree);
    scene_->OnCreate(kNow, styling_);
  }

  // Commits what the app changed and tells the scene.
  void Commit(std::int64_t now = kNow) {
    const solibre::display::CommitResult result = trees_.Commit();
    const solibre::display::ChangedWindow none;
    scene_->OnCommit(trees_.Committed(1)->tree,
                     result.changed.empty() ? none : result.changed.front(),
                     now, styling_);
  }

  [[nodiscard]] Region Frame(std::int64_t now = kNow) {
    return scene_->Frame(now, styling_);
  }

  // From now on the scene is styled by a theme whose `pad` token is 30.
  void UseWiderTheme() {
    wider_ = SampleTheme();
    wider_.spacings["pad"] = 30;
    styling_.theme = &wider_;
  }
  // A button, 30 by 20, at (x, y), on the button's fill.
  void Button(std::uint32_t node, int x, int y, bool enabled = true,
              bool hover_events = false, bool focus_ring = true) {
    Ensure(node, app::NodeKind::kButton);
    auto button = Placed<app::SetButton>(node, x, y, 30, 20);
    button.container.fill = "button.fill";
    button.item.enabled = enabled;
    button.item.focus_ring = focus_ring;
    button.hover_events = hover_events;
    Expect(trees_.Apply(button).has_value());
  }

  // A switch, 40 by 24, at (x, y), off.
  void Switch(std::uint32_t node, int x, int y, bool enabled = true) {
    Ensure(node, app::NodeKind::kSwitch);
    auto set = Placed<app::SetSwitch>(node, x, y, 40, 24);
    set.item.enabled = enabled;
    Expect(trees_.Apply(set).has_value());
  }

  // A field of `width` by 20 at (x, y) that holds `text` and takes ten code
  // points.
  void Field(std::uint32_t node, int x, int y, const std::string &text = "",
             int width = 30, bool first_focus = true, bool focus_ring = true) {
    Ensure(node, app::NodeKind::kField);
    auto field = Placed<app::SetField>(node, x, y, width, 20);
    field.text = text;
    field.max_length = 10;
    field.item.enabled = true;
    field.item.focus_ring = focus_ring;
    field.first_focus = first_focus;
    Expect(trees_.Apply(field).has_value());
  }

  // From now on the hover fill is far from the plain one, so that part of the
  // way is a colour of its own.
  void RecolourHover() {
    theme_.light["c9"] = solibre::display::Colour{
        .red = 200, .green = 100, .blue = 50, .alpha = 255};
  }

  void Remove(std::uint32_t node) {
    Expect(
        trees_.Apply(app::NodeRemove{.window = 1, .node = node}).has_value());
    added_.erase(node);
  }

  [[nodiscard]] SceneTrees &Trees() { return trees_; }
  [[nodiscard]] std::size_t RunCount() const {
    return shaper_.RunCalls().size();
  }

  [[nodiscard]] WindowScene &Scene() { return *scene_; }
  [[nodiscard]] const Styling &Styled() const { return styling_; }

 private:
  SceneTrees trees_;
  FakeShaper shaper_;
  RuleUnicode unicode_;
  TextLayouter layouter_;
  Theme theme_;
  Theme wider_;
  Styling styling_;
  std::unique_ptr<WindowScene> scene_;
  std::set<std::uint32_t> added_;
};

const solibre::display::ResolvedNode &Resolved(Rig &rig, std::uint32_t node) {
  static const solibre::display::ResolvedNode kNone{};
  for (const solibre::display::ResolvedNode &entry :
       rig.Scene().Shown().nodes) {
    if (entry.id == node) {
      return entry;
    }
  }
  return kNone;
}

solibre::display::RectF BoxOf(Rig &rig, std::uint32_t node) {
  return rig.Scene().Laid().Box(node).value_or(solibre::display::RectF{});
}

void TestANewSceneWantsItsFirstFrameWhichDamagesTheWholeBuffer() {
  Rig rig;
  Expect(rig.Scene().WantsFrame(kNow));
  const Region damage = rig.Frame();
  Expect(damage.Covers(PixelRect{.x = 0, .y = 0, .width = 100, .height = 80}));
  Expect(damage.Area() == std::int64_t{100} * 80);
  Expect(!rig.Scene().WantsFrame(kNow));
}

void TestANewFrameIsWantedByACommitAndDamagesWhatItChanged() {
  Rig rig;
  rig.Box(5, 10, 10);
  rig.Commit();
  (void)rig.Frame();
  rig.Box(5, 30, 10);
  rig.Commit();
  Expect(rig.Scene().WantsFrame(kNow));
  const Region damage = rig.Frame();
  Expect(damage.Covers(PixelRect{.x = 10, .y = 10, .width = 10, .height = 10}));
  Expect(damage.Covers(PixelRect{.x = 30, .y = 10, .width = 10, .height = 10}));
  Expect(damage.Area() == 200);
  Expect(!rig.Scene().WantsFrame(kNow));
}

void TestACommitThatChangesNothingDamagesNothing() {
  Rig rig;
  rig.Box(5, 10, 10);
  rig.Commit();
  (void)rig.Frame();
  rig.Commit();
  Expect(rig.Frame().Empty());
}

void TestAVariantWantsAFrameAndDamagesTheWholeBuffer() {
  Rig rig;
  rig.Box(5, 10, 10);
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().SetVariant(Variant::kDark);
  Expect(rig.Scene().WantsFrame(kNow));
  Expect(rig.Frame().Covers(
      PixelRect{.x = 0, .y = 0, .width = 100, .height = 80}));
  // The same variant again changes nothing.
  rig.Scene().SetVariant(Variant::kDark);
  Expect(!rig.Scene().WantsFrame(kNow));
}

void TestAResizeLaysTheTreeOutAgainInTheNewContentBox() {
  Rig rig;
  rig.Box(0, 0, 0);
  (void)rig.Frame();
  rig.Scene().Resize(SizeD{.width = 200, .height = 160});
  Expect(rig.Scene().WantsFrame(kNow));
  const Region damage = rig.Frame();
  Expect(damage.Covers(PixelRect{.x = 0, .y = 0, .width = 200, .height = 160}));
  Expect(BoxOf(rig, 0).width == 200);
  Expect(rig.Scene().Shown().content ==
         (PixelRect{.x = 0, .y = 0, .width = 200, .height = 160}));
}

void TestATreeIsLaidOutAgainWhenTheThemeChangesItsTokens() {
  Rig rig;
  rig.Box(5, 10, 10, "card.padding");
  Expect(rig.Trees().Apply(Added(6, app::NodeKind::kRegion, 5)).has_value());
  Expect(rig.Trees()
             .Apply(app::SetRegion{.window = 1, .node = 6, .item = {}})
             .has_value());
  rig.Commit();
  (void)rig.Frame();
  Expect(BoxOf(rig, 6).x == 34);
  rig.UseWiderTheme();
  rig.Scene().Restyle();
  Expect(rig.Scene().WantsFrame(kNow));
  (void)rig.Frame();
  Expect(BoxOf(rig, 6).x == 40);
}

void TestARestyledSceneWantsAFrameAndShowsTheNewLayoutersTexts() {
  Rig rig;
  rig.Box(5, 10, 10);
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().Restyle();
  Expect(rig.Scene().WantsFrame(kNow));
  (void)rig.Frame();
  Expect(!rig.Scene().WantsFrame(kNow));
}

void TestTheSceneDrawsOnlyWhatMeetsTheRegionItIsGiven() {
  Rig rig;
  rig.Box(5, 10, 10);
  rig.Box(6, 60, 60);
  rig.Commit();
  (void)rig.Frame();
  DrawList whole;
  rig.Scene().Draw(
      whole, Region(PixelRect{.x = 0, .y = 0, .width = 100, .height = 80}));
  Expect(whole.size() == 3);
  DrawList part;
  rig.Scene().Draw(
      part, Region(PixelRect{.x = 0, .y = 0, .width = 20, .height = 20}));
  Expect(part.size() == 2);
}

void TestTheLastFrameIsTheOneTheSceneShows() {
  Rig rig;
  rig.Box(5, 10, 10);
  rig.Commit();
  Expect(rig.Scene().Shown().nodes.empty());
  (void)rig.Frame();
  Expect(rig.Scene().Shown().nodes.size() == 2);
}

// A box of 20 by 10 whose opacity animates from 0 to 100 over 100 ms.
void AnimateOpacity(Rig &rig, std::uint32_t node) {
  rig.Box(node, 10, 10);
  Expect(rig.Trees()
             .Apply(app::Animate{.window = 1,
                                 .node = node,
                                 .property = app::Property::kOpacity,
                                 .from = "0",
                                 .to = "100",
                                 .duration = "100",
                                 .easing = app::Easing::kLinear,
                                 .repeat = 1,
                                 .alternate = false})
             .has_value());
}

void TestASceneWithAnAnimationWantsAFrameUntilItsEndIsShown() {
  Rig rig;
  AnimateOpacity(rig, 5);
  rig.Commit(kNow);
  Expect(rig.Scene().Animating(kNow));
  (void)rig.Frame(kNow);
  Expect(rig.Scene().WantsFrame(kNow + 10 * kMs));
  (void)rig.Frame(kNow + 50 * kMs);
  Expect(rig.Scene().Shown().nodes.at(1).opacity == 50);
  // Past its end the last frame shows the committed opacity.
  Expect(rig.Scene().WantsFrame(kNow + 200 * kMs));
  const Region last = rig.Frame(kNow + 200 * kMs);
  Expect(rig.Scene().Shown().nodes.at(1).opacity == 255);
  Expect(last.Covers(PixelRect{.x = 10, .y = 10, .width = 10, .height = 10}));
  Expect(!rig.Scene().WantsFrame(kNow + 300 * kMs));
  Expect(!rig.Scene().Animating(kNow + 300 * kMs));
  const auto ended = rig.Scene().TakeEnded();
  Expect(ended.size() == 1 && ended.at(0).node == 5);
  Expect(rig.Scene().TakeEnded().empty());
}

void TestAPercentageOffsetAnimationFollowsAResizeWithNoCommit() {
  Rig rig;
  rig.Box(5, 0, 0);
  Expect(rig.Trees()
             .Apply(app::Animate{.window = 1,
                                 .node = 5,
                                 .property = app::Property::kOffset,
                                 .from = "0% 0",
                                 .to = "50% 0",
                                 .duration = "1000",
                                 .easing = app::Easing::kLinear,
                                 .repeat = 1,
                                 .alternate = false})
             .has_value());
  rig.Commit(kNow);
  (void)rig.Frame(kNow + 500 * kMs);
  // Halfway to 50% of 100.
  Expect(rig.Scene().Shown().nodes.at(1).box.x == 25);
  rig.Scene().Resize(SizeD{.width = 200, .height = 80});
  (void)rig.Frame(kNow + 500 * kMs);
  Expect(rig.Scene().Shown().nodes.at(1).box.x == 50);
}

// `ProgressBar`: a row that stretches, holding a bar of grow 3 and a gap of
// grow 7, the bar's offset animated from 0% to 70% and back for ever.
void ExpectTheBarEndsEachRunOnTheTracksRightEdge(int width) {
  Rig rig;
  rig.Box(0, 0, 0);
  rig.Scene().Resize(SizeD{.width = static_cast<double>(width), .height = 80});
  app::SetBox track;
  track.window = 1;
  track.node = 0;
  track.direction = app::Direction::kRow;
  track.align = app::Align::kStretch;
  Expect(rig.Trees().Apply(track).has_value());
  for (std::uint32_t node = 1; node <= 2; ++node) {
    Expect(rig.Trees().Apply(Added(node, app::NodeKind::kBox)).has_value());
    app::SetBox part;
    part.window = 1;
    part.node = node;
    part.item.width = 0;
    part.item.grow = node == 1 ? 3 : 7;
    Expect(rig.Trees().Apply(part).has_value());
  }
  Expect(rig.Trees()
             .Apply(app::Animate{.window = 1,
                                 .node = 1,
                                 .property = app::Property::kOffset,
                                 .from = "0% 0",
                                 .to = "70% 0",
                                 .duration = "1200",
                                 .easing = app::Easing::kEaseInOut,
                                 .repeat = 0,
                                 .alternate = true})
             .has_value());
  rig.Commit(kNow);
  for (const std::int64_t run : {1, 2, 3}) {
    (void)rig.Frame(kNow + run * 1200 * kMs);
    const auto &bar = rig.Scene().Shown().nodes.at(1);
    // Odd runs end at 70%, with the bar's right edge on the track's; even
    // ones at the start.
    const double right = bar.box.x + bar.box.width;
    Expect(right == (run % 2 == 1 ? width : width * 0.3));
  }
}

void TestTheProgressBarEndsEachRunOnTheTracksRightEdgeAtBothSizes() {
  ExpectTheBarEndsEachRunOnTheTracksRightEdge(560);
  ExpectTheBarEndsEachRunOnTheTracksRightEdge(360);
}

// Covers: toolkit-demo R21: the scene's pointer reads the frame it shows, and
// what it gives the app waits for `TakeEvents`; a hover wants a frame.
void TestAPointerEventAgainstTheShownFrameGivesTheAppItsRegionEvents() {
  Rig rig;
  Expect(rig.Trees().Apply(Added(5, app::NodeKind::kRegion)).has_value());
  auto region = Placed<app::SetRegion>(5, 10, 10, 20, 20);
  Expect(rig.Trees().Apply(region).has_value());
  rig.Commit();
  (void)rig.Frame();
  const solibre::display::protocol::worker::Pointer press{
      .window = 1,
      .kind = solibre::display::protocol::worker::PointerKind::kPress,
      .button = solibre::display::protocol::worker::Button::kLeft,
      .x = 15 * 256,
      .y = 15 * 256};
  rig.Scene().OnPointer(press, kNow, rig.Styled());
  const auto events = rig.Scene().TakeEvents();
  Expect(events.size() == 1 && events.at(0).region == 5 &&
         events.at(0).window == 1);
  Expect(rig.Scene().TakeEvents().empty());
  Expect(!rig.Scene().WantsFrame(kNow));
  rig.Scene().OnPointer(
      {.window = 1,
       .kind = solibre::display::protocol::worker::PointerKind::kMotion,
       .button = solibre::display::protocol::worker::Button::kNone,
       .x = 15 * 256,
       .y = 15 * 256},
      kNow, rig.Styled());
  Expect(rig.Scene().WantsFrame(kNow));
}

// Covers: toolkit-demo R69: the worst-case scenes through the scene and a
// resize do work linear in what they hold, counted in shaped runs.
void TestAListOfAThousandTextRowsShapesOnlyTheRowsItShows() {
  Rig rig;
  Expect(rig.Trees().Apply(Added(1, app::NodeKind::kList)).has_value());
  auto list = Placed<app::SetList>(1, 0, 0, 100, 60);
  list.rows = 1000;
  list.row_height = 20;
  Expect(rig.Trees().Apply(list).has_value());
  for (std::uint32_t row = 0; row < 1000; ++row) {
    Expect(rig.Trees()
               .Apply(Added(10 + row, app::NodeKind::kText, 1, row))
               .has_value());
    app::SetText text;
    text.window = 1;
    text.node = 10 + row;
    text.text = "row " + std::to_string(row);
    text.colour = "button.text";
    Expect(rig.Trees().Apply(text).has_value());
  }
  rig.Commit();
  (void)rig.Frame();
  // The list shows three rows.
  const std::size_t first = rig.RunCount();
  Expect(first >= 3 && first <= 6);
  rig.Scene().Resize(SizeD{.width = 200, .height = 100});
  (void)rig.Frame();
  Expect(rig.RunCount() - first <= 6);
}

void TestADepthSixteenNestOfAutoRowsShapesEachTextOncePerPassThroughAResize() {
  Rig rig;
  std::uint32_t parent = 0;
  std::uint32_t node = 1;
  for (int level = 0; level < 16; ++level) {
    Expect(rig.Trees()
               .Apply(Added(node, app::NodeKind::kBox, parent))
               .has_value());
    app::SetBox box;
    box.window = 1;
    box.node = node;
    box.direction = app::Direction::kRow;
    Expect(rig.Trees().Apply(box).has_value());
    Expect(rig.Trees()
               .Apply(Added(node + 1, app::NodeKind::kText, node))
               .has_value());
    app::SetText text;
    text.window = 1;
    text.node = node + 1;
    text.text = "t" + std::to_string(level);
    text.colour = "button.text";
    Expect(rig.Trees().Apply(text).has_value());
    parent = node;
    node += 2;
  }
  rig.Commit();
  (void)rig.Frame();
  const std::size_t first = rig.RunCount();
  Expect(first <= std::size_t{3} * 16);
  rig.Scene().Resize(SizeD{.width = 300, .height = 100});
  (void)rig.Frame();
  // A resize shows texts that were out of the box, each shaped once more at
  // the width it is drawn at, and shapes no text twice.
  Expect(rig.RunCount() - first <= 16);
}

void TestAKilobyteWordWrappedThroughAResizeIsShapedInConstantCalls() {
  Rig rig;
  Expect(rig.Trees().Apply(Added(1, app::NodeKind::kText)).has_value());
  app::SetText text;
  text.window = 1;
  text.node = 1;
  text.item.width = 100;
  text.text = std::string(1024, 'a');
  text.colour = "button.text";
  text.wrap = app::TextWrap::kWords;
  Expect(rig.Trees().Apply(text).has_value());
  rig.Commit();
  (void)rig.Frame();
  const std::size_t first = rig.RunCount();
  Expect(first >= 1 && first <= 4);
  text.item.width = 150;
  Expect(rig.Trees().Apply(text).has_value());
  rig.Commit();
  (void)rig.Frame();
  Expect(rig.RunCount() - first <= 4);
}

// A list, node 1, of `rows` rows 20 units high in a box of 100 by 60, which
// shows three rows.
void AddList(Rig &rig, std::uint32_t rows) {
  Expect(rig.Trees().Apply(Added(1, app::NodeKind::kList)).has_value());
  auto list = Placed<app::SetList>(1, 0, 0, 100, 60);
  list.rows = rows;
  list.row_height = 20;
  Expect(rig.Trees().Apply(list).has_value());
}

// The rows 0 to `last`, held by the list as texts with ids from 10.
void AddRows(Rig &rig, std::uint32_t last) {
  for (std::uint32_t row = 0; row <= last; ++row) {
    Expect(rig.Trees()
               .Apply(Added(10 + row, app::NodeKind::kText, 1, row))
               .has_value());
  }
}

// Covers: toolkit-demo R42: a list that holds none of the rows it shows wants
// them, from one list height above them to one below.
void TestAListThatHoldsNoRowsWantsTheRowsAroundTheOnesItShows() {
  Rig rig;
  AddList(rig, 1000);
  rig.Commit();
  (void)rig.Frame();
  const auto wanted = rig.Scene().TakeRowsWanted();
  Expect(wanted.size() == 1);
  Expect(wanted.at(0).window == 1 && wanted.at(0).node == 1);
  Expect(wanted.at(0).first == 0 && wanted.at(0).last == 5);
  Expect(rig.Scene().TakeRowsWanted().empty());
}

// Covers: toolkit-demo R42: a range is sent once, and not again for the rows
// the app builds for it.
void TestTheSameRangeIsNotWantedAgainWhateverTheAppDoes() {
  Rig rig;
  AddList(rig, 1000);
  rig.Commit();
  (void)rig.Frame();
  Expect(rig.Scene().TakeRowsWanted().size() == 1);
  rig.Scene().Resize(SizeD{.width = 200, .height = 100});
  (void)rig.Frame();
  Expect(rig.Scene().TakeRowsWanted().empty());
  AddRows(rig, 5);
  rig.Commit();
  (void)rig.Frame();
  Expect(rig.Scene().TakeRowsWanted().empty());
}

// Covers: toolkit-demo R42: a commit that removes a row, or changes the rows,
// makes the range due again.
void TestACommitThatRemovesARowOrChangesTheRowsMakesTheRangeDueAgain() {
  Rig rig;
  AddList(rig, 1000);
  AddRows(rig, 5);
  rig.Commit();
  (void)rig.Frame();
  Expect(rig.Scene().TakeRowsWanted().empty());
  Expect(
      rig.Trees().Apply(app::NodeRemove{.window = 1, .node = 12}).has_value());
  rig.Commit();
  (void)rig.Frame();
  const auto removed = rig.Scene().TakeRowsWanted();
  Expect(removed.size() == 1 && removed.at(0).first == 0 &&
         removed.at(0).last == 5);
  // The row is still missing, and the same range is not sent again until the
  // rows change.
  (void)rig.Frame();
  Expect(rig.Scene().TakeRowsWanted().empty());
  auto list = Placed<app::SetList>(1, 0, 0, 100, 60);
  list.rows = 999;
  list.row_height = 20;
  Expect(rig.Trees().Apply(list).has_value());
  rig.Commit();
  (void)rig.Frame();
  Expect(rig.Scene().TakeRowsWanted().size() == 1);
}

// Covers: toolkit-demo R42: a taller list wants more rows.
void TestATallerListWantsMoreRows() {
  Rig rig;
  AddList(rig, 1000);
  rig.Commit();
  (void)rig.Frame();
  Expect(rig.Scene().TakeRowsWanted().size() == 1);
  auto list = Placed<app::SetList>(1, 0, 0, 100, 80);
  list.rows = 1000;
  list.row_height = 20;
  Expect(rig.Trees().Apply(list).has_value());
  rig.Commit();
  (void)rig.Frame();
  const auto wanted = rig.Scene().TakeRowsWanted();
  Expect(wanted.size() == 1 && wanted.at(0).last == 7);
}

// Covers: toolkit-demo R42: a removed list takes its tracker with it.
void TestARemovedListTakesWhatItWasAskedWithIt() {
  Rig rig;
  AddList(rig, 1000);
  rig.Commit();
  (void)rig.Frame();
  Expect(rig.Scene().TakeRowsWanted().size() == 1);
  Expect(
      rig.Trees().Apply(app::NodeRemove{.window = 1, .node = 1}).has_value());
  rig.Commit();
  (void)rig.Frame();
  Expect(rig.Scene().TakeRowsWanted().empty());
  AddList(rig, 1000);
  rig.Commit();
  (void)rig.Frame();
  Expect(rig.Scene().TakeRowsWanted().size() == 1);
}

// Covers: toolkit-demo R42: a list with all its wanted rows wants none.
void TestAListThatHoldsEveryRowItWantsAsksForNone() {
  Rig rig;
  AddList(rig, 6);
  AddRows(rig, 5);
  rig.Commit();
  (void)rig.Frame();
  Expect(rig.Scene().TakeRowsWanted().empty());
}

constexpr std::uint32_t kTab = 0xff09;
constexpr std::uint32_t kSpace = 0x20;
constexpr std::uint32_t kRightArrow = 0xff53;
constexpr std::uint32_t kReturn = 0xff0d;

bool Key(Rig &rig, std::uint32_t keysym, bool pressed = true,
         std::int64_t now = kNow) {
  return rig.Scene().OnKey(
      solibre::display::protocol::worker::Key{
          .window = 1, .keysym = keysym, .text = "", .pressed = pressed},
      now, rig.Styled());
}

void Pointer(Rig &rig, solibre::display::protocol::worker::PointerKind kind,
             int x, int y, std::int64_t now = kNow) {
  rig.Scene().OnPointer(
      {.window = 1,
       .kind = kind,
       .button = solibre::display::protocol::worker::Button::kLeft,
       .x = x * 256,
       .y = y * 256},
      now, rig.Styled());
}

// ----- Boxes that report presses (canvas-slider R2).

// A slider's shape, which is a focusable box 2 at (10, 10) of 40 by 20 with a
// box 3 in it, and a pointer area, box 4 at (10, 40) of 40 by 20.
void AddSliderAndArea(Rig &rig) {
  rig.Ensure(2, app::NodeKind::kBox);
  auto slider = Placed<app::SetBox>(2, 10, 10, 40, 20);
  slider.focusable = true;
  slider.pointer_buttons = 1;
  slider.container.fill = "card.fill";
  Expect(rig.Trees().Apply(slider).has_value());
  Expect(rig.Trees().Apply(Added(3, app::NodeKind::kBox, 2)).has_value());
  Expect(rig.Trees().Apply(Placed<app::SetBox>(3, 5, 5, 10, 10)).has_value());
  rig.Ensure(4, app::NodeKind::kBox);
  auto area = Placed<app::SetBox>(4, 10, 40, 40, 20);
  area.pointer_buttons = 7;
  Expect(rig.Trees().Apply(area).has_value());
  rig.CommitAndFocus();
}

// Covers: canvas-slider R2: a press, a drag, a release and a key reach the
// app, and the frame is as it was until the app sends something.
void TestABoxsPressesAndKeysChangeNothingUntilTheAppDoes() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  AddSliderAndArea(rig);
  const solibre::display::ResolvedNode slider = Resolved(rig, 2);
  const solibre::display::ResolvedNode knob = Resolved(rig, 3);
  const solibre::display::ResolvedNode area = Resolved(rig, 4);
  const auto as_it_was = [&] {
    (void)rig.Frame();
    return Resolved(rig, 2).box == slider.box &&
           Resolved(rig, 3).box == knob.box &&
           Resolved(rig, 4).box == area.box &&
           Resolved(rig, 2).fill == slider.fill;
  };
  for (const int y : {15, 45}) {
    Pointer(rig, Kind::kPress, 30, y);
    Expect(as_it_was());
    Pointer(rig, Kind::kMotion, 45, y);
    Expect(as_it_was());
    Pointer(rig, Kind::kRelease, 45, y);
    Expect(as_it_was());
    const auto sent = rig.Scene().TakeBoxPointers();
    Expect(sent.size() == 3);
    Expect(sent.size() == 3 && sent.at(1).x == 35 * 256);
  }
  rig.Scene().RequestFocus(2);
  (void)rig.Frame();
  // The key is not taken, so it goes on to the app with the slider's focus.
  Expect(!Key(rig, kRightArrow));
  Expect(rig.Scene().FocusedControl() == 2);
  Expect(as_it_was());
  Expect(rig.Trees().Apply(Placed<app::SetBox>(3, 25, 5, 10, 10)).has_value());
  rig.Commit();
  (void)rig.Frame();
  Expect(Resolved(rig, 3).box.x != knob.box.x);
}

// The pointer area 4 of `AddSliderAndArea`, with its `pointer-buttons`,
// disabled or hidden as given.
void SetArea(Rig &rig, std::uint8_t buttons, bool enabled, bool hidden) {
  auto area = Placed<app::SetBox>(4, 10, 40, 40, 20);
  area.pointer_buttons = buttons;
  area.item.enabled = enabled;
  area.hidden = hidden;
  Expect(rig.Trees().Apply(area).has_value());
}

// Whether a commit after `change` to a pressed area cancels the press once,
// and the button still down gives nothing more.
template <typename Change>
bool CommitCancels(const Change &change) {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  AddSliderAndArea(rig);
  Pointer(rig, Kind::kPress, 30, 45);
  (void)rig.Scene().TakeBoxPointers();
  change(rig);
  rig.Commit();
  const auto sent = rig.Scene().TakeBoxPointers();
  (void)rig.Frame();
  Pointer(rig, Kind::kMotion, 35, 45);
  Pointer(rig, Kind::kRelease, 35, 45);
  return sent.size() == 1 && sent.front().node == 4 &&
         sent.front().kind ==
             solibre::display::protocol::app::BoxPointerKind::kCancel &&
         rig.Scene().TakeBoxPointers().empty();
}

// Covers: canvas-slider R9, R18: a commit that disables, hides or removes the
// pressed box, or a box around it, or leaves it no button, cancels the press.
void TestACommitThatTakesThePressedBoxAwayCancelsThePress() {
  Expect(CommitCancels([](Rig &rig) { SetArea(rig, 7, false, false); }));
  Expect(CommitCancels([](Rig &rig) { SetArea(rig, 7, true, true); }));
  Expect(CommitCancels([](Rig &rig) { SetArea(rig, 0, true, false); }));
  Expect(CommitCancels([](Rig &rig) { rig.Remove(4); }));
  Expect(CommitCancels([](Rig &rig) {
    auto root = Placed<app::SetBox>(0, 0, 0, 100, 80);
    root.item.enabled = false;
    Expect(rig.Trees().Apply(root).has_value());
  }));
}

// Covers: canvas-slider R9: a box removed and added again under the same id in
// one commit ends the old press, and the new node hears none of it.
void TestABoxMadeAgainUnderItsIdEndsTheOldPress() {
  Expect(CommitCancels([](Rig &rig) {
    rig.Remove(4);
    rig.Ensure(4, app::NodeKind::kBox);
    SetArea(rig, 7, true, false);
  }));
}

// ----- Scrolling (R38 to R41).

using ScrollSourceKind = solibre::display::protocol::worker::ScrollSource;

bool Near(double a, double b, double tolerance = 0.01) {
  return std::abs(a - b) <= tolerance;
}

void ScrollBy(Rig &rig, ScrollSourceKind source, int dy, bool stop = false,
              std::int64_t now = kNow) {
  rig.Scene().OnScroll(
      {.window = 1, .source = source, .dx = 0, .dy = dy, .stop = stop}, now);
}

// The pointer moves to (x, y), one wheel notch turns, and 200 ms pass.
void WheelOverAt(Rig &rig, int x, int y) {
  Pointer(rig, solibre::display::protocol::worker::PointerKind::kMotion, x, y);
  (void)rig.Frame();
  ScrollBy(rig, ScrollSourceKind::kWheel, 120);
  (void)rig.Frame(kNow + 200 * kMs);
}

// A list of 1,000 rows, the first ten held, and the pointer over it, shown.
void ScrollableList(Rig &rig) {
  using Kind = solibre::display::protocol::worker::PointerKind;
  AddList(rig, 1000);
  AddRows(rig, 9);
  rig.Commit();
  (void)rig.Frame();
  Pointer(rig, Kind::kMotion, 50, 30);
  (void)rig.Frame();
}

// The list scrolled by a wheel notch and drawn 100 ms later, which shows its
// indicator.
void ScrollableListWithTheIndicatorShown(Rig &rig) {
  ScrollableList(rig);
  ScrollBy(rig, ScrollSourceKind::kWheel, 120);
  (void)rig.Frame(kNow + 100 * kMs);
  Expect(!Resolved(rig, 1).scroll_y.indicator.Empty());
}

// A scroll or list of kind `kind` at (x, y) of `width` by `height`.
void AddScrollNode(Rig &rig, std::uint32_t node, std::uint32_t parent, int x,
                   int y, int width, int height) {
  Expect(rig.Trees()
             .Apply(Added(node, app::NodeKind::kScroll, parent))
             .has_value());
  auto scroll = Placed<app::SetScroll>(node, x, y, width, height);
  Expect(rig.Trees().Apply(scroll).has_value());
}

void AddBoxNode(Rig &rig, std::uint32_t node, std::uint32_t parent, int x,
                int y, int width, int height) {
  Expect(
      rig.Trees().Apply(Added(node, app::NodeKind::kBox, parent)).has_value());
  auto box = Placed<app::SetBox>(node, x, y, width, height);
  Expect(rig.Trees().Apply(box).has_value());
}

void AddFieldNode(Rig &rig, std::uint32_t node, std::uint32_t parent, int x,
                  int y) {
  Expect(rig.Trees()
             .Apply(Added(node, app::NodeKind::kField, parent))
             .has_value());
  auto field = Placed<app::SetField>(node, x, y, 30, 20);
  field.max_length = 10;
  field.item.enabled = true;
  Expect(rig.Trees().Apply(field).has_value());
}

// A two-way view of 100 by 60, node `node`, holding a box of `width` by
// `height`, node `node + 1`.
void AddTwoWay(Rig &rig, std::uint32_t node, std::uint32_t parent, int width,
               int height, app::ScrollAxes axes = app::ScrollAxes::kBoth) {
  if (rig.Trees().Committed(1)->tree.Find(node) == nullptr) {
    Expect(rig.Trees()
               .Apply(Added(node, app::NodeKind::kScroll, parent))
               .has_value());
  }
  auto scroll = Placed<app::SetScroll>(node, 0, 0, 100, 60);
  scroll.axes = axes;
  Expect(rig.Trees().Apply(scroll).has_value());
  if (rig.Trees().Committed(1)->tree.Find(node + 1) == nullptr) {
    AddBoxNode(rig, node + 1, node, 0, 0, width, height);
  }
}

// Commits and shows what the app made, with the pointer at (50, 30).
void CommitAndHover(Rig &rig) {
  rig.Commit();
  (void)rig.Frame();
  Pointer(rig, solibre::display::protocol::worker::PointerKind::kMotion, 50,
          30);
  (void)rig.Frame();
}

// The pointer over a two-way view over a box of `width` by `height`, shown.
void HoverATwoWayView(Rig &rig, int width, int height) {
  AddTwoWay(rig, 1, 0, width, height);
  CommitAndHover(rig);
}

void ScrollBothBy(Rig &rig, ScrollSourceKind source, int dx, int dy,
                  std::int64_t now = kNow, bool stop = false) {
  rig.Scene().OnScroll(
      {.window = 1, .source = source, .dx = dx, .dy = dy, .stop = stop}, now);
}

// A two-way view `width` by `height` over a box of 800 by 600, keeping its
// center where `keep` is set, shown and scrolled to (200, 150) by a finger.
void ShowAZoomView(Rig &rig, int width, int height, bool keep = true) {
  AddTwoWay(rig, 1, 0, 800, 600);
  auto view = Placed<app::SetScroll>(1, 0, 0, width, height);
  view.axes = app::ScrollAxes::kBoth;
  view.keep_center = keep;
  Expect(rig.Trees().Apply(view).has_value());
  CommitAndHover(rig);
  ScrollBothBy(rig, ScrollSourceKind::kFinger, 200 * 256, 150 * 256);
  (void)rig.Frame();
}

void ResizeContent(Rig &rig, int width, int height) {
  auto box = Placed<app::SetBox>(2, 0, 0, width, height);
  Expect(rig.Trees().Apply(box).has_value());
}

// Whether the view shows its content from (`x`, `y`).
bool ShowsFrom(Rig &rig, double x, double y) {
  return Near(Resolved(rig, 2).box.x, -x) && Near(Resolved(rig, 2).box.y, -y);
}

// Commits and shows what the app made.
void CommitAndShow(Rig &rig) {
  rig.Commit();
  (void)rig.Frame(kNow + kMs);
}

// Covers: canvas-slider R23: a commit that zooms the content keeps the view's
// center, in the first frame with the new size, there and back.
void TestAViewThatKeepsItsCenterKeepsItThroughAZoomAndBack() {
  Rig rig;
  ShowAZoomView(rig, 400, 300);
  ResizeContent(rig, 1600, 1200);
  CommitAndShow(rig);
  Expect(ShowsFrom(rig, 600, 450));
  ResizeContent(rig, 800, 600);
  CommitAndShow(rig);
  Expect(ShowsFrom(rig, 200, 150));
}

// Covers: canvas-slider R23: by default the offset stays as it is.
void TestAViewThatDoesNotKeepItsCenterKeepsItsOffsetThroughAZoom() {
  Rig rig;
  ShowAZoomView(rig, 400, 300, false);
  ResizeContent(rig, 1600, 1200);
  CommitAndShow(rig);
  Expect(ShowsFrom(rig, 200, 150));
}

// Covers: canvas-slider R23: a content smaller than the view fills it, and its
// middle stays in the middle.
void TestAContentSmallerThanTheViewKeepsItsMiddle() {
  Rig rig;
  ShowAZoomView(rig, 400, 300);
  ResizeContent(rig, 100, 100);
  CommitAndShow(rig);
  Expect(ShowsFrom(rig, 0, 0));
  ResizeContent(rig, 1600, 1200);
  CommitAndShow(rig);
  Expect(ShowsFrom(rig, 600, 450));
}

// Covers: canvas-slider R23: when the commit also resizes the view, the point
// at the old view's center goes to the new view's center.
void TestAViewResizedWithItsContentMovesTheCenterToItsNewCenter() {
  Rig rig;
  ShowAZoomView(rig, 400, 300);
  ResizeContent(rig, 1600, 1200);
  auto view = Placed<app::SetScroll>(1, 0, 0, 200, 100);
  view.axes = app::ScrollAxes::kBoth;
  view.keep_center = true;
  Expect(rig.Trees().Apply(view).has_value());
  CommitAndShow(rig);
  Expect(ShowsFrom(rig, 700, 550));
}

// Covers: canvas-slider R23: a `ScrollTo` in the same turn wins.
void TestAScrollToWithTheZoomWinsOverTheCenter() {
  Rig rig;
  ShowAZoomView(rig, 400, 300);
  ResizeContent(rig, 1600, 1200);
  rig.Commit();
  rig.Scene().ScrollToNode(1, 2);
  (void)rig.Frame(kNow + kMs);
  Expect(ShowsFrom(rig, 0, 0));
}

// Covers: canvas-slider R23: a view that scrolls only down keeps its center
// too.
void TestAVerticalViewKeepsItsCenter() {
  Rig rig;
  AddTwoWay(rig, 1, 0, 100, 600, app::ScrollAxes::kVertical);
  auto view = Placed<app::SetScroll>(1, 0, 0, 100, 60);
  view.keep_center = true;
  Expect(rig.Trees().Apply(view).has_value());
  CommitAndHover(rig);
  ScrollBothBy(rig, ScrollSourceKind::kFinger, 0, 270 * 256);
  (void)rig.Frame();
  ResizeContent(rig, 100, 1200);
  CommitAndShow(rig);
  Expect(Near(Resolved(rig, 2).box.y, -570));
}

// A view that fills the window of 100 by 80, over a box of 400 by 300, keeping
// its center, scrolled to (100, 60).
void ShowAWindowFillingView(Rig &rig) {
  app::SetBox root;
  root.window = 1;
  root.node = 0;
  root.direction = app::Direction::kColumn;
  root.align = app::Align::kStretch;
  Expect(rig.Trees().Apply(root).has_value());
  Expect(rig.Trees().Apply(Added(1, app::NodeKind::kScroll, 0)).has_value());
  app::SetScroll view;
  view.window = 1;
  view.node = 1;
  view.item.grow = 1;
  view.item.shrink = 1;
  view.axes = app::ScrollAxes::kBoth;
  view.keep_center = true;
  Expect(rig.Trees().Apply(view).has_value());
  AddBoxNode(rig, 2, 1, 0, 0, 400, 300);
  CommitAndHover(rig);
  ScrollBothBy(rig, ScrollSourceKind::kFinger, 100 * 256, 60 * 256);
  (void)rig.Frame();
}

// Covers: canvas-slider R23: a window's resize alone leaves the offset.
void TestAWindowResizeAloneLeavesAKeptViewsOffset() {
  Rig rig;
  ShowAWindowFillingView(rig);
  rig.Scene().Resize(SizeD{.width = 200, .height = 160});
  (void)rig.Frame(kNow + kMs);
  Expect(ShowsFrom(rig, 100, 60));
}

// Covers: canvas-slider R23: a commit and a window resize that both come
// before one frame keep the center from the last frame's sizes.
void TestACommitAndAResizeBeforeOneFrameKeepTheCenter() {
  Rig rig;
  ShowAWindowFillingView(rig);
  ResizeContent(rig, 800, 600);
  rig.Commit();
  rig.Scene().Resize(SizeD{.width = 200, .height = 160});
  (void)rig.Frame(kNow + kMs);
  Expect(ShowsFrom(rig, 200, 120));
}

// A scroll of `dx` and `dy` with Shift held.
void ShiftScroll(Rig &rig, int dx, int dy,
                 ScrollSourceKind source = ScrollSourceKind::kWheel) {
  rig.Scene().OnScroll({.window = 1,
                        .source = source,
                        .dx = dx,
                        .dy = dy,
                        .stop = false,
                        .modifiers = 2},
                       kNow);
}

// The pointer over a two-way view whose content is a view of `axes`, 300
// units wide, over a box of 600 by 200.
void HoverAViewInATwoWayView(Rig &rig, app::ScrollAxes axes) {
  Expect(rig.Trees().Apply(Added(1, app::NodeKind::kScroll, 0)).has_value());
  AddTwoWay(rig, 2, 1, 600, 200, axes);
  auto inner = Placed<app::SetScroll>(2, 0, 0, 300, 60);
  inner.axes = axes;
  Expect(rig.Trees().Apply(inner).has_value());
  auto outer = Placed<app::SetScroll>(1, 0, 0, 100, 60);
  outer.axes = app::ScrollAxes::kBoth;
  Expect(rig.Trees().Apply(outer).has_value());
  CommitAndHover(rig);
}

// Covers: canvas-slider R22: with Shift held a wheel that turns only down
// goes across, down to the right and up to the left.
void TestShiftTurnsAWheelOnATwoWayViewAcross() {
  Rig rig;
  HoverATwoWayView(rig, 300, 300);
  ShiftScroll(rig, 0, 120);
  (void)rig.Frame(kNow + 200 * kMs);
  Expect(Near(Resolved(rig, 2).box.x, -48));
  Expect(Near(Resolved(rig, 2).box.y, 0));
  ShiftScroll(rig, 0, -120);
  (void)rig.Frame(kNow + 400 * kMs);
  Expect(Near(Resolved(rig, 2).box.x, 0));
}

// Covers: canvas-slider R22: it goes to the innermost two-way view that can
// move that way.
void TestShiftWheelGoesToTheInnermostTwoWayView() {
  Rig rig;
  HoverAViewInATwoWayView(rig, app::ScrollAxes::kBoth);
  ShiftScroll(rig, 0, 120);
  (void)rig.Frame(kNow + 200 * kMs);
  Expect(Near(Resolved(rig, 2).box.x, 0));
  Expect(Near(Resolved(rig, 3).box.x, -48));
  Expect(Near(Resolved(rig, 3).box.y, 0));
}

// Covers: canvas-slider R22: with a two-way view under the pointer nothing
// scrolls down, neither an inner view that could nor anything where none can
// move across.
void TestShiftWheelNeverScrollsDownUnderATwoWayView() {
  Rig rig;
  HoverAViewInATwoWayView(rig, app::ScrollAxes::kVertical);
  ShiftScroll(rig, 0, 120);
  (void)rig.Frame(kNow + 200 * kMs);
  Expect(Near(Resolved(rig, 2).box.x, -48));
  Expect(Near(Resolved(rig, 3).box.y, 0));
  ShiftScroll(rig, 0, 12000);
  (void)rig.Frame(kNow + 400 * kMs);
  ShiftScroll(rig, 0, 120);
  (void)rig.Frame(kNow + 600 * kMs);
  Expect(Near(Resolved(rig, 2).box.x, -200));
  Expect(Near(Resolved(rig, 3).box.y, 0));
}

// Covers: canvas-slider R22: with no two-way view or grid under the pointer it
// scrolls as without Shift.
void TestShiftWheelWithNoTwoWayViewScrollsDown() {
  Rig rig;
  AddTwoWay(rig, 1, 0, 300, 300, app::ScrollAxes::kVertical);
  CommitAndHover(rig);
  ShiftScroll(rig, 0, 120);
  (void)rig.Frame(kNow + 200 * kMs);
  Expect(Near(Resolved(rig, 2).box.y, -48));
}

// Covers: canvas-slider R22: Shift changes nothing for a finger, nor for a
// wheel that already goes across.
void TestShiftLeavesAFingerAndAWheelAcrossAsTheyAre() {
  Rig rig;
  HoverATwoWayView(rig, 600, 600);
  ShiftScroll(rig, 0, 5120, ScrollSourceKind::kFinger);
  (void)rig.Frame();
  Expect(Near(Resolved(rig, 2).box.x, 0) && Resolved(rig, 2).box.y < 0);
  const double down = Resolved(rig, 2).box.y;
  ShiftScroll(rig, 120, 120);
  (void)rig.Frame(kNow + 200 * kMs);
  Expect(Near(Resolved(rig, 2).box.x, -48));
  Expect(Near(Resolved(rig, 2).box.y, down - 48));
}

// Covers: canvas-slider R21: a wheel that turns across moves a two-way view's
// content across, eased, and leaves it where it is down.
void TestAWheelAcrossMovesATwoWayViewsContentAcross() {
  Rig rig;
  HoverATwoWayView(rig, 300, 300);
  ScrollBothBy(rig, ScrollSourceKind::kWheel, 120, 0);
  Expect(rig.Scene().Animating(kNow + 80 * kMs));
  Expect(rig.Scene().NextDeadline(kNow + 80 * kMs).has_value());
  (void)rig.Frame(kNow + 80 * kMs);
  Expect(Resolved(rig, 2).box.x < 0 && Resolved(rig, 2).box.x > -48);
  (void)rig.Frame(kNow + 200 * kMs);
  Expect(Near(Resolved(rig, 2).box.x, -48));
  Expect(Near(Resolved(rig, 2).box.y, 0));
}

// Covers: canvas-slider R21: a finger moves both axes at once, and its lift
// glides on along both until another scroll event stops it.
void TestAFingerMovesAndGlidesBothAxesOfATwoWayView() {
  Rig rig;
  HoverATwoWayView(rig, 600, 600);
  for (int i = 0; i < 4; ++i) {
    ScrollBothBy(rig, ScrollSourceKind::kFinger, 2560, 5120,
                 kNow + 10 * kMs * i);
  }
  (void)rig.Frame(kNow + 30 * kMs);
  Expect(Near(Resolved(rig, 2).box.x, -40) &&
         Near(Resolved(rig, 2).box.y, -80));
  ScrollBothBy(rig, ScrollSourceKind::kFinger, 0, 0, kNow + 40 * kMs, true);
  (void)rig.Frame(kNow + 100 * kMs);
  const auto gliding = Resolved(rig, 2).box;
  Expect(gliding.x < -40 && gliding.y < -80);
  ScrollBothBy(rig, ScrollSourceKind::kWheel, 0, 0, kNow + 100 * kMs);
  (void)rig.Frame(kNow + 500 * kMs);
  Expect(Near(Resolved(rig, 2).box.x, gliding.x));
  Expect(Near(Resolved(rig, 2).box.y, gliding.y));
}

// Covers: canvas-slider R21: a view takes what it can move for, on either
// axis, and passes the rest to the one outside.
void TestAViewThatCannotMoveAcrossPassesTheWheelOutside() {
  Rig rig;
  AddTwoWay(rig, 1, 0, 300, 300);
  AddScrollNode(rig, 3, 2, 0, 0, 100, 60);
  AddBoxNode(rig, 4, 3, 0, 0, 100, 300);
  CommitAndHover(rig);
  ScrollBothBy(rig, ScrollSourceKind::kWheel, 120, 0);
  (void)rig.Frame(kNow + 200 * kMs);
  Expect(Near(Resolved(rig, 2).box.x, -48));
  ScrollBothBy(rig, ScrollSourceKind::kWheel, 0, 120, kNow + 300 * kMs);
  (void)rig.Frame(kNow + 600 * kMs);
  Expect(Near(Resolved(rig, 2).box.y, 0));
  Expect(Near(Resolved(rig, 4).box.y, -48));
}

// Covers: canvas-slider R20: a view keeps its offset across over a commit, and
// set back to vertical it is at offset 0 across, and stays there.
void TestAViewSetBackToVerticalReturnsToOffsetZeroAcross() {
  Rig rig;
  HoverATwoWayView(rig, 300, 300);
  ScrollBothBy(rig, ScrollSourceKind::kContinuous, 2560, 2560);
  rig.Box(9, 80, 70);
  rig.Commit();
  (void)rig.Frame();
  Expect(Near(Resolved(rig, 2).box.x, -10) &&
         Near(Resolved(rig, 2).box.y, -10));
  AddTwoWay(rig, 1, 0, 300, 300, app::ScrollAxes::kVertical);
  rig.Commit();
  (void)rig.Frame();
  Expect(Near(Resolved(rig, 2).box.x, 0) && Near(Resolved(rig, 2).box.y, -10));
  AddTwoWay(rig, 1, 0, 300, 300);
  rig.Commit();
  (void)rig.Frame();
  Expect(Near(Resolved(rig, 2).box.x, 0));
}

// Covers: canvas-slider R21: the pointer on one bar shows that one alone.
void TestThePointerOnOneBarOfATwoWayViewShowsOnlyThatBar() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  HoverATwoWayView(rig, 300, 300);
  Pointer(rig, Kind::kMotion, 50, 54);
  (void)rig.Frame(kNow + kMs);
  Expect(Resolved(rig, 1).scroll_x.track_colour.alpha == 255);
  Expect(Resolved(rig, 1).scroll_y.track_colour.alpha == 0);
  Pointer(rig, Kind::kMotion, 94, 20, kNow + 2000 * kMs);
  (void)rig.Frame(kNow + 2000 * kMs);
  Expect(Resolved(rig, 1).scroll_y.track_colour.alpha == 255);
  Expect(Resolved(rig, 1).scroll_x.track_colour.alpha == 255);
  (void)rig.Frame(kNow + 3500 * kMs);
  Expect(Resolved(rig, 1).scroll_x.track_colour.alpha == 0);
}

// Covers: canvas-slider R21: each thumb moves to its own hover color.
void TestTheThumbAcrossHasItsOwnHoverColor() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  using Role = solibre::display::ColourRole;
  Rig rig;
  HoverATwoWayView(rig, 300, 300);
  // Both bars are shown before the pointer comes to a thumb.
  Pointer(rig, Kind::kMotion, 94, 40);
  (void)rig.Frame(kNow + kMs);
  Pointer(rig, Kind::kMotion, 10, 54, kNow + 2 * kMs);
  (void)rig.Frame(kNow + 2 * kMs);
  (void)rig.Frame(kNow + 300 * kMs);
  Expect(Resolved(rig, 1).scroll_x.thumb_colour ==
         solibre::display::testing::SampleColour(Role::kScrollBarThumbHover,
                                                 Variant::kLight));
  Expect(Resolved(rig, 1).scroll_y.thumb_colour ==
         solibre::display::testing::SampleColour(Role::kScrollBarThumb,
                                                 Variant::kLight));
}

// Covers: canvas-slider R21: the thumb along the bottom drags the content
// across, to its end at the end of the track, which stops at the corner.
void TestDraggingTheThumbAlongTheBottomScrollsAcross() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  HoverATwoWayView(rig, 300, 300);
  Pointer(rig, Kind::kMotion, 10, 54);
  Pointer(rig, Kind::kPress, 10, 54);
  Pointer(rig, Kind::kMotion, 99, 30);
  (void)rig.Frame(kNow + kMs);
  Expect(Near(Resolved(rig, 2).box.x, -200));
  Expect(Near(Resolved(rig, 2).box.y, 0));
  Pointer(rig, Kind::kRelease, 99, 30);
}

// Covers: canvas-slider R21: the corner square where the bars would meet
// belongs to neither.
void TestAPressInTheCornerScrollsNothing() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  HoverATwoWayView(rig, 300, 300);
  Pointer(rig, Kind::kMotion, 94, 54);
  Pointer(rig, Kind::kPress, 94, 54);
  (void)rig.Frame(kNow + 400 * kMs);
  Expect(Near(Resolved(rig, 2).box.x, 0) && Near(Resolved(rig, 2).box.y, 0));
  Pointer(rig, Kind::kRelease, 94, 54);
}

// Covers: canvas-slider R21: `ScrollTo` puts the widget's left edge at the
// view's left and its top at the view's top, as far as the content allows.
void TestAScrollToANodeInATwoWayViewBringsItsCornerToTheViews() {
  Rig rig;
  AddTwoWay(rig, 1, 0, 300, 300);
  AddBoxNode(rig, 3, 2, 150, 120, 20, 20);
  AddBoxNode(rig, 4, 2, 280, 280, 20, 20);
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().ScrollToNode(1, 3);
  (void)rig.Frame(kNow + kMs);
  Expect(Near(Resolved(rig, 3).box.x, 0) && Near(Resolved(rig, 3).box.y, 0));
  rig.Scene().ScrollToNode(1, 4);
  (void)rig.Frame(kNow + 2 * kMs);
  Expect(Near(Resolved(rig, 2).box.x, -200));
  Expect(Near(Resolved(rig, 2).box.y, -240));
}

// Covers: canvas-slider R21: a focus move scrolls both axes the least that
// shows the widget.
void TestAFocusMoveScrollsATwoWayViewOnBothAxes() {
  Rig rig;
  AddTwoWay(rig, 1, 0, 300, 300);
  AddFieldNode(rig, 3, 2, 200, 200);
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().OnFocus(true, kNow);
  rig.Scene().RequestFocus(3);
  (void)rig.Frame(kNow + kMs);
  (void)rig.Frame(kNow + 500 * kMs);
  Expect(Near(Resolved(rig, 2).box.x, -130));
  Expect(Near(Resolved(rig, 2).box.y, -160));
}

// Covers: toolkit-demo R38: a wheel notch over a list moves its rows 48 units,
// eased, and wants a frame.
void TestAWheelScrollOverAListMovesItsRowsEasedAndWantsAFrame() {
  Rig rig;
  ScrollableList(rig);
  Expect(!rig.Scene().WantsFrame(kNow));
  ScrollBy(rig, ScrollSourceKind::kWheel, 120);
  Expect(rig.Scene().WantsFrame(kNow));
  Expect(rig.Scene().Animating(kNow + 80 * kMs));
  (void)rig.Frame(kNow + 80 * kMs);
  Expect(Resolved(rig, 10).box.y < -24 && Resolved(rig, 10).box.y > -48);
  (void)rig.Frame(kNow + 200 * kMs);
  Expect(Near(Resolved(rig, 10).box.y, -48));
  Expect(Near(Resolved(rig, 13).box.y, 3 * 20 - 48));
  Expect(!rig.Scene().Animating(kNow + 200 * kMs));
}

// Covers: toolkit-demo R38: a scroll event over nothing that scrolls changes
// nothing.
void TestAScrollEventOverNoScrollOrListDoesNothing() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  rig.Box(5, 10, 10);
  rig.Commit();
  (void)rig.Frame();
  ScrollBy(rig, ScrollSourceKind::kWheel, 120);
  Pointer(rig, Kind::kMotion, 15, 15);
  (void)rig.Frame();
  ScrollBy(rig, ScrollSourceKind::kWheel, 120);
  ScrollBy(rig, ScrollSourceKind::kFinger, 2560);
  ScrollBy(rig, ScrollSourceKind::kFinger, 0, true);
  Expect(!rig.Scene().WantsFrame(kNow + 1000 * kMs));
  // A horizontal scroll moves nothing either.
  rig.Scene().OnScroll({.window = 1,
                        .source = ScrollSourceKind::kWheel,
                        .dx = 120,
                        .dy = 0,
                        .stop = false},
                       kNow);
  Expect(!rig.Scene().WantsFrame(kNow + 1000 * kMs));
}

// Covers: toolkit-demo R38: the innermost scroll that can move that way takes
// the event; one with no room passes it to the one outside.
// An outer scroll of 100 by 60 holding a box of 300, and in it an inner scroll
// of the same size over a box of `inner` units; the pointer over the inner one.
void HoverNestedScrolls(Rig &rig, int inner) {
  using Kind = solibre::display::protocol::worker::PointerKind;
  AddScrollNode(rig, 1, 0, 0, 0, 100, 60);
  AddBoxNode(rig, 2, 1, 0, 0, 100, 300);
  AddScrollNode(rig, 3, 2, 0, 0, 100, 60);
  AddBoxNode(rig, 4, 3, 0, 0, 100, inner);
  rig.Commit();
  (void)rig.Frame();
  Pointer(rig, Kind::kMotion, 50, 30);
  (void)rig.Frame();
}

void TestTheInnermostScrollThatCanMoveThatWayTakesTheEvent() {
  Rig rig;
  HoverNestedScrolls(rig, 200);
  ScrollBy(rig, ScrollSourceKind::kWheel, 120);
  (void)rig.Frame(kNow + 200 * kMs);
  // The inner scroll moved: the outer one did not.
  Expect(Near(Resolved(rig, 2).box.y, 0));
  Expect(Near(Resolved(rig, 4).box.y, -48));
  // Up at the inner scroll's end: scrolled to its end, the outer takes it.
  ScrollBy(rig, ScrollSourceKind::kWheel, 120 * 10, false, kNow + 300 * kMs);
  (void)rig.Frame(kNow + 600 * kMs);
  Expect(Near(Resolved(rig, 4).box.y, -140));
  ScrollBy(rig, ScrollSourceKind::kWheel, 120, false, kNow + 700 * kMs);
  (void)rig.Frame(kNow + 900 * kMs);
  Expect(Near(Resolved(rig, 4).box.y, -140 - 48));
  Expect(Near(Resolved(rig, 2).box.y, -48));
}

void TestAScrollWithNoRoomPassesTheEventToTheOneOutside() {
  Rig rig;
  HoverNestedScrolls(rig, 40);
  ScrollBy(rig, ScrollSourceKind::kWheel, 120);
  (void)rig.Frame(kNow + 200 * kMs);
  Expect(Near(Resolved(rig, 2).box.y, -48));
  Expect(Near(Resolved(rig, 4).box.y, -48));
  // Up again: the outer one goes back.
  ScrollBy(rig, ScrollSourceKind::kWheel, -120, false, kNow + 300 * kMs);
  (void)rig.Frame(kNow + 600 * kMs);
  Expect(Near(Resolved(rig, 2).box.y, 0));
}

// Covers: toolkit-demo R38, R39: a finger moves the list at once, and its lift
// at a speed glides on, until a press in the list stops it.
void TestAFingerMovesTheListAtOnceAndItsLiftGlidesUntilAPressStopsIt() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  ScrollableList(rig);
  for (int i = 0; i < 5; ++i) {
    ScrollBy(rig, ScrollSourceKind::kFinger, 3 * 256, false,
             kNow + (10 + 20 * i) * kMs);
  }
  (void)rig.Frame(kNow + 90 * kMs);
  Expect(Near(Resolved(rig, 10).box.y, -15));
  ScrollBy(rig, ScrollSourceKind::kFinger, 0, true, kNow + 100 * kMs);
  Expect(rig.Scene().Animating(kNow + 150 * kMs));
  (void)rig.Frame(kNow + 200 * kMs);
  const double glided = Resolved(rig, 10).box.y;
  // 150 units per second falling by 0.998 per millisecond: 28.6 in 100 ms.
  Expect(Near(glided, -28.6, 0.2));
  // A press in the list stops it where it is.
  Pointer(rig, Kind::kPress, 50, 30, kNow + 200 * kMs);
  (void)rig.Frame(kNow + 400 * kMs);
  Expect(Near(Resolved(rig, 10).box.y, glided, 0.001));
  (void)rig.Frame(kNow + 3000 * kMs);
  Expect(Near(Resolved(rig, 10).box.y, glided, 0.001));
}

void TestAPressOutsideTheListLeavesItsGlideGoing() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  ScrollableList(rig);
  rig.Box(5, 70, 65);
  rig.Commit(kNow);
  for (int i = 0; i < 5; ++i) {
    ScrollBy(rig, ScrollSourceKind::kFinger, 3 * 256, false,
             kNow + (10 + 20 * i) * kMs);
  }
  ScrollBy(rig, ScrollSourceKind::kFinger, 0, true, kNow + 100 * kMs);
  (void)rig.Frame(kNow + 200 * kMs);
  const double before = Resolved(rig, 10).box.y;
  Pointer(rig, Kind::kMotion, 75, 70, kNow + 200 * kMs);
  Pointer(rig, Kind::kPress, 75, 70, kNow + 200 * kMs);
  (void)rig.Frame(kNow + 600 * kMs);
  Expect(Resolved(rig, 10).box.y < before - 5);
}

void TestAFingerGestureStaysWithTheScrollItBeganOnAndItsLiftEndsIt() {
  Rig rig;
  HoverNestedScrolls(rig, 100);
  // The inner scroll reaches its end, 40 units, and the gesture goes on there.
  ScrollBy(rig, ScrollSourceKind::kFinger, 50 * 256, false, kNow + 10 * kMs);
  ScrollBy(rig, ScrollSourceKind::kFinger, 50 * 256, false, kNow + 20 * kMs);
  (void)rig.Frame(kNow + 30 * kMs);
  Expect(Near(Resolved(rig, 4).box.y, -40));
  Expect(Near(Resolved(rig, 2).box.y, 0));
  ScrollBy(rig, ScrollSourceKind::kFinger, 0, true, kNow + 40 * kMs);
  // A new gesture finds the inner scroll at its end, and the outer one moves.
  ScrollBy(rig, ScrollSourceKind::kFinger, 10 * 256, false, kNow + 1000 * kMs);
  (void)rig.Frame(kNow + 1010 * kMs);
  Expect(Near(Resolved(rig, 2).box.y, -10));
}

// Covers: toolkit-demo R42: the rows a list wants follow its offset.
void TestTheRowsAListWantsFollowItsOffset() {
  Rig rig;
  ScrollableList(rig);
  // The rows it shows are held, so none are wanted until it moves.
  Expect(rig.Scene().TakeRowsWanted().empty());
  for (int i = 0; i < 10; ++i) {
    ScrollBy(rig, ScrollSourceKind::kWheel, 120, false, kNow + i * kMs);
  }
  (void)rig.Frame(kNow + 500 * kMs);
  const auto wanted = rig.Scene().TakeRowsWanted();
  Expect(wanted.size() == 1);
  // The rows from 24 to 26 show from 480: wanted from 21 to 29.
  Expect(wanted.at(0).first == 21 && wanted.at(0).last == 29);
}

// Covers: toolkit-demo R41: the focus moving into a node that is partly
// hidden scrolls the node the least that shows it.
void TestTheFocusMovingIntoAHiddenFieldScrollsTheLeastThatShowsIt() {
  Rig rig;
  AddScrollNode(rig, 1, 0, 0, 0, 100, 60);
  AddBoxNode(rig, 2, 1, 0, 0, 100, 300);
  AddFieldNode(rig, 3, 2, 10, 90);
  rig.Commit();
  (void)rig.Frame();
  Expect(Near(Resolved(rig, 3).box.y, 90));
  rig.Scene().OnFocus(true, kNow);
  (void)rig.Frame(kNow + kMs);
  // The field's bottom, 110, is brought to the scroll's bottom, 60.
  Expect(Near(Resolved(rig, 3).box.y, 40));
  // A field that shows is not scrolled to.
  AddFieldNode(rig, 4, 2, 10, 50);
  rig.Commit(kNow + 2 * kMs);
  (void)rig.Frame(kNow + 3 * kMs);
  Expect(Near(Resolved(rig, 4).box.y, 0));
}

void TestTheFocusMovingIntoAFieldInNestedScrollsScrollsEachOfThem() {
  Rig rig;
  AddScrollNode(rig, 1, 0, 0, 0, 100, 60);
  AddBoxNode(rig, 2, 1, 0, 0, 100, 300);
  AddScrollNode(rig, 3, 2, 0, 100, 100, 60);
  AddBoxNode(rig, 4, 3, 0, 0, 100, 200);
  AddFieldNode(rig, 5, 4, 0, 150);
  rig.CommitAndFocus();
  (void)rig.Frame(kNow + kMs);
  // The inner scroll brings the field's bottom, 170, to its own, 60; the
  // outer one then brings that, 100 + 60 = 160, to its own.
  Expect(Near(Resolved(rig, 3).box.y, 0));
  Expect(Near(Resolved(rig, 5).box.y, 40));
}

// The node of each `field-focus` the scene has to tell since the last
// call, as `node:on` or `node:off`.
std::vector<std::string> FocusTold(Rig &rig) {
  std::vector<std::string> told;
  for (const app::FieldFocus &focus : rig.Scene().TakeFieldFocus()) {
    told.push_back(std::to_string(focus.node) +
                   (focus.focused ? ":on" : ":off"));
  }
  return told;
}

using Strings = std::vector<std::string>;

// Covers: files-app R38: a scroll to a row below the shown ones brings the
// row's bottom to the list's, by the least distance, in the next frame.
void TestAScrollToARowBelowBringsItsBottomToTheListsBottom() {
  Rig rig;
  ScrollableList(rig);
  rig.Scene().ScrollToRow(1, 5);
  Expect(rig.Scene().WantsFrame(kNow));
  (void)rig.Frame(kNow + kMs);
  // Row 5 is 100 to 120 of the content; the list is 60 high.
  Expect(Near(Resolved(rig, 15).box.y, 40));
}

// Covers: files-app R38: a row already wholly shown doesn't move the list,
// and a row above the shown ones brings its top to the list's.
void TestAScrollToAShownRowStaysAndOneAboveBringsItsTopToTheListsTop() {
  Rig rig;
  ScrollableList(rig);
  rig.Scene().ScrollToRow(1, 2);
  (void)rig.Frame(kNow + kMs);
  Expect(Near(Resolved(rig, 10).box.y, 0));
  rig.Scene().ScrollToRow(1, 6);
  (void)rig.Frame(kNow + 2 * kMs);
  Expect(Near(Resolved(rig, 16).box.y, 40));
  rig.Scene().ScrollToRow(1, 2);
  (void)rig.Frame(kNow + 3 * kMs);
  Expect(Near(Resolved(rig, 12).box.y, 0));
}

// Covers: files-app R38: a row higher than the list is scrolled to by its
// top.
void TestAScrollToARowHigherThanTheListBringsItsTopToTheListsTop() {
  Rig rig;
  Expect(rig.Trees().Apply(Added(1, app::NodeKind::kList)).has_value());
  auto list = Placed<app::SetList>(1, 0, 0, 100, 60);
  list.rows = 4;
  list.row_height = 100;
  Expect(rig.Trees().Apply(list).has_value());
  AddRows(rig, 3);
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().ScrollToRow(1, 2);
  (void)rig.Frame(kNow + kMs);
  Expect(Near(Resolved(rig, 12).box.y, 0));
}

// Covers: files-app R38, R39: a row at or past the list's count, after the
// commit, moves nothing.
void TestAScrollToARowPastTheCountDoesNothing() {
  Rig rig;
  ScrollableList(rig);
  rig.Scene().ScrollToRow(1, 1000);
  (void)rig.Frame(kNow + kMs);
  Expect(Near(Resolved(rig, 10).box.y, 0));
  // The last row is the last one scrolled to.
  rig.Scene().ScrollToRow(1, 999);
  (void)rig.Frame(kNow + 2 * kMs);
  Expect(Resolved(rig, 10).box.y < -1000);
}

// ----- The tooltip (toolkit-showcase R47).

// A button 1 at (10, 10) and a disabled button 2 at (60, 10), each 30 by 20
// with a tooltip, committed and shown.
void ButtonsWithTooltips(Rig &rig) {
  rig.Button(1, 10, 10);
  rig.Button(2, 60, 10, false);
  Expect(rig.Trees()
             .Apply(app::SetTooltip{
                 .window = 1, .node = 1, .text = "Save", .beside = -1})
             .has_value());
  Expect(rig.Trees()
             .Apply(app::SetTooltip{
                 .window = 1, .node = 2, .text = "Gone", .beside = -1})
             .has_value());
  rig.Commit();
  (void)rig.Frame();
}

using solibre::display::protocol::worker::PointerKind;

// The pointer rests at (x, y) for 500 ms, and a frame shows what that brings.
void RestAt(Rig &rig, int x, int y) {
  Pointer(rig, PointerKind::kMotion, x, y, kNow);
  rig.Scene().OnTime(kNow + 500 * kMs);
  (void)rig.Frame(kNow + 500 * kMs);
}

// The tooltip the scene shows, or an empty one when it shows none.
solibre::display::ResolvedTooltip ShownTooltip(Rig &rig) {
  return rig.Scene().Shown().tooltip.value_or(
      solibre::display::ResolvedTooltip{});
}

// Covers: toolkit-showcase R47: the pointer resting 500 ms on a widget with a
// tooltip shows it, below the widget, 4 units under it and at its leading
// edge, and the scene asks for the clock until then.
void TestTheTooltipShowsAfterThePointerRestsFiveHundredMilliseconds() {
  Rig rig;
  ButtonsWithTooltips(rig);
  Pointer(rig, PointerKind::kMotion, 15, 15, kNow);
  (void)rig.Frame(kNow + 300 * kMs);
  // The hover's state motion starts in the first frame and ends in the second.
  (void)rig.Frame(kNow + 450 * kMs);
  Expect(rig.Scene().NextDeadline(kNow) == kNow + 500 * kMs);
  rig.Scene().OnTime(kNow + 499 * kMs);
  Expect(!rig.Scene().WantsFrame(kNow + 499 * kMs));
  rig.Scene().OnTime(kNow + 500 * kMs);
  Expect(rig.Scene().WantsFrame(kNow + 500 * kMs));
  (void)rig.Frame(kNow + 500 * kMs);
  Expect(rig.Scene().Shown().tooltip.has_value());
  const auto tooltip = ShownTooltip(rig);
  Expect(tooltip.box.x == 10 && tooltip.box.y == 34);
  Expect(tooltip.fill == solibre::display::testing::SampleColour(
                             solibre::display::ColourRole::kMenuFill,
                             solibre::display::Variant::kLight));
  Expect(tooltip.text != nullptr);
}

// Covers: toolkit-showcase R47: the tooltip is padded 4 by 8 units round its
// text.
void TestTheTooltipIsPaddedAroundItsText() {
  Rig rig;
  ButtonsWithTooltips(rig);
  RestAt(rig, 15, 15);
  Expect(rig.Scene().Shown().tooltip.has_value());
  const auto tooltip = ShownTooltip(rig);
  // The rig's menu font shapes no glyphs, so the text is 0 wide and the box is
  // the padding alone: 8 each side. The cut at the window's width is in the
  // `tooltip edge` reference.
  Expect(tooltip.text != nullptr && tooltip.text->width == 0);
  Expect(tooltip.box.x == 10 && tooltip.box.width == 16);
  Expect(tooltip.text_origin.x == 18 && tooltip.text_origin.y == 34 + 4);
}

// Covers: toolkit-showcase R47: the tooltip goes when the pointer leaves the
// widget, on a press and on a key, and a disabled widget shows its tooltip.
void TestTheTooltipGoesOnLeavingAPressAndAKey() {
  Rig rig;
  ButtonsWithTooltips(rig);
  const auto shown_after = [&](auto go) {
    RestAt(rig, 65, 15);
    const bool before = rig.Scene().Shown().tooltip.has_value();
    go();
    (void)rig.Frame(kNow + 501 * kMs);
    return std::pair{before, rig.Scene().Shown().tooltip.has_value()};
  };
  const auto left = shown_after(
      [&] { Pointer(rig, PointerKind::kMotion, 90, 70, kNow + 501 * kMs); });
  Expect(left.first && !left.second);
  const auto pressed = shown_after(
      [&] { Pointer(rig, PointerKind::kPress, 65, 15, kNow + 501 * kMs); });
  Expect(pressed.first && !pressed.second);
  Pointer(rig, PointerKind::kRelease, 65, 15, kNow + 502 * kMs);
  Pointer(rig, PointerKind::kMotion, 90, 70, kNow + 503 * kMs);
  const auto keyed =
      shown_after([&] { (void)Key(rig, 0x61, true, kNow + 501 * kMs); });
  Expect(keyed.first && !keyed.second);
}

// Covers: toolkit-showcase R47: moving to another widget with a tooltip while
// one shows shows the new one at once.
void TestMovingToAnotherWidgetShowsItsTooltipAtOnce() {
  Rig rig;
  ButtonsWithTooltips(rig);
  RestAt(rig, 15, 15);
  Pointer(rig, PointerKind::kMotion, 65, 15, kNow + 600 * kMs);
  (void)rig.Frame(kNow + 600 * kMs);
  Expect(rig.Scene().Shown().tooltip.has_value());
  Expect(ShownTooltip(rig).box.x == 60);
  Expect(!rig.Scene().NextDeadline(kNow + 600 * kMs).has_value());
}

// Covers: toolkit-showcase R47: the tooltip goes when its widget is hidden,
// the pointer not having moved.
void TestTheTooltipGoesWhenItsWidgetIsHidden() {
  Rig rig;
  ButtonsWithTooltips(rig);
  RestAt(rig, 15, 15);
  Expect(rig.Scene().Shown().tooltip.has_value());
  Expect(
      rig.Trees().Apply(app::NodeRemove{.window = 1, .node = 1}).has_value());
  rig.Commit(kNow + 600 * kMs);
  (void)rig.Frame(kNow + 600 * kMs);
  Expect(!rig.Scene().Shown().tooltip.has_value());
}

// Covers: toolkit-showcase R47: a tooltip beside another node sits 4 units
// after its trailing edge and is centered on the widget's height.
void TestABesideTooltipSitsAfterTheOtherNodesTrailingEdge() {
  Rig rig;
  rig.Button(1, 10, 10);
  rig.Button(2, 60, 10);
  Expect(rig.Trees()
             .Apply(app::SetTooltip{
                 .window = 1, .node = 2, .text = "Save", .beside = 1})
             .has_value());
  rig.Commit();
  (void)rig.Frame();
  RestAt(rig, 65, 15);
  Expect(rig.Scene().Shown().tooltip.has_value());
  const auto tooltip = ShownTooltip(rig);
  Expect(tooltip.box.x == 44);
  Expect(tooltip.box.y + (tooltip.box.height / 2) == 20);
}

// A scroll 1 of 100 by 60 holding a box 2 of 100 by 300, which holds boxes 3, 4
// and 5 of 100 by 20 at 150, 280 and 0, committed and shown.
void ScrollHoldingBoxes(Rig &rig) {
  AddScrollNode(rig, 1, 0, 0, 0, 100, 60);
  AddBoxNode(rig, 2, 1, 0, 0, 100, 300);
  AddBoxNode(rig, 3, 2, 0, 150, 100, 20);
  AddBoxNode(rig, 4, 2, 0, 280, 100, 20);
  AddBoxNode(rig, 5, 2, 0, 0, 100, 20);
  rig.Commit();
  (void)rig.Frame();
}

// Covers: toolkit-showcase R12: a scroll to a node inside a scroll brings the
// node's top to the scroll's top in the next frame.
void TestAScrollToANodeBringsItsTopToTheScrollsTop() {
  Rig rig;
  ScrollHoldingBoxes(rig);
  rig.Scene().ScrollToNode(1, 3);
  Expect(rig.Scene().WantsFrame(kNow));
  (void)rig.Frame(kNow + kMs);
  Expect(Near(Resolved(rig, 3).box.y, 0));
  rig.Scene().ScrollToNode(1, 5);
  (void)rig.Frame(kNow + 2 * kMs);
  Expect(Near(Resolved(rig, 5).box.y, 0));
}

// Covers: toolkit-showcase R12: a node near the end of the content is brought
// as far up as the content allows.
void TestAScrollToANodeNearTheEndStopsWhereTheContentEnds() {
  Rig rig;
  ScrollHoldingBoxes(rig);
  rig.Scene().ScrollToNode(1, 4);
  (void)rig.Frame(kNow + kMs);
  // The content is 300 high and the scroll 60: at most 240 up.
  Expect(Near(Resolved(rig, 4).box.y, 40));
}

// Covers: toolkit-showcase R12: a target that is gone, or no longer inside the
// scroll, moves nothing.
void TestAScrollToAGoneNodeMovesNothing() {
  Rig rig;
  ScrollHoldingBoxes(rig);
  rig.Scene().ScrollToNode(1, 99);
  rig.Scene().ScrollToNode(7, 3);
  (void)rig.Frame(kNow + kMs);
  Expect(Near(Resolved(rig, 3).box.y, 150));
}

// Covers: toolkit-showcase R12, toolkit-demo R38: a wheel moves the innermost
// scroll under the pointer that can move that way, so one whose content fits
// leaves the wheel to the scroll around it.
void TestAWheelOverAScrollThatCannotMoveScrollsTheOneAroundIt() {
  Rig rig;
  AddScrollNode(rig, 1, 0, 0, 0, 100, 60);
  AddBoxNode(rig, 2, 1, 0, 0, 100, 300);
  AddScrollNode(rig, 3, 2, 0, 0, 100, 60);
  AddBoxNode(rig, 4, 3, 0, 0, 100, 60);
  AddBoxNode(rig, 5, 2, 0, 100, 100, 20);
  rig.Commit();
  (void)rig.Frame();
  Pointer(rig, PointerKind::kMotion, 50, 30);
  (void)rig.Frame();
  ScrollBy(rig, ScrollSourceKind::kWheel, 120);
  (void)rig.Frame(kNow + 400 * kMs);
  Expect(Near(Resolved(rig, 5).box.y, 100 - 48));
  Expect(Near(Resolved(rig, 4).box.y, -48));
}

// Covers: files-app R38: the user's scrolling afterwards moves the list as
// before.
void TestScrollingAfterAScrollToARowMovesTheListAsBefore() {
  Rig rig;
  ScrollableList(rig);
  rig.Scene().ScrollToRow(1, 5);
  (void)rig.Frame(kNow + kMs);
  ScrollBy(rig, ScrollSourceKind::kWheel, -120, false, kNow + 2 * kMs);
  (void)rig.Frame(kNow + 400 * kMs);
  Expect(Near(Resolved(rig, 15).box.y, 40 + 48));
}

// Covers: toolkit-demo R40: the indicator shows while the content moves and
// for 800 ms after, then fades out.
void TestTheIndicatorShowsWhileTheListMovesAndFadesAfterEightHundredMilliseconds() {
  Rig rig;
  ScrollableListWithTheIndicatorShown(rig);
  Expect(Resolved(rig, 1).scroll_y.indicator_colour.alpha == 255);
  // At rest and held: nothing moves, a deadline at the start of the fade.
  (void)rig.Frame(kNow + 300 * kMs);
  Expect(!rig.Scene().WantsFrame(kNow + 400 * kMs));
  Expect(!rig.Scene().Animating(kNow + 400 * kMs));
  Expect(rig.Scene().NextDeadline(kNow + 400 * kMs) ==
         std::optional<std::int64_t>(kNow + 960 * kMs));
  Expect(rig.Scene().WantsFrame(kNow + 960 * kMs));
  (void)rig.Frame(kNow + 1060 * kMs);
  Expect(Resolved(rig, 1).scroll_y.indicator_colour.alpha == 128);
  Expect(rig.Scene().Animating(kNow + 1060 * kMs));
  (void)rig.Frame(kNow + 1200 * kMs);
  Expect(Resolved(rig, 1).scroll_y.indicator.Empty());
  Expect(!rig.Scene().Animating(kNow + 1200 * kMs));
  Expect(!rig.Scene().WantsFrame(kNow + 1300 * kMs));
  Expect(!rig.Scene().NextDeadline(kNow + 1300 * kMs).has_value());
}

// Covers: toolkit-demo R38: a removed list takes its scroller, and its
// deadlines, with it.
void TestARemovedListTakesItsScrollerAndItsDeadlinesWithIt() {
  Rig rig;
  ScrollableList(rig);
  ScrollBy(rig, ScrollSourceKind::kWheel, 120);
  Expect(rig.Scene().Animating(kNow + 50 * kMs));
  Expect(rig.Scene().NextDeadline(kNow + 50 * kMs).has_value());
  Expect(
      rig.Trees().Apply(app::NodeRemove{.window = 1, .node = 1}).has_value());
  rig.Commit(kNow + 60 * kMs);
  (void)rig.Frame(kNow + 61 * kMs);
  Expect(!rig.Scene().Animating(kNow + 62 * kMs));
  Expect(!rig.Scene().NextDeadline(kNow + 62 * kMs).has_value());
  Expect(!rig.Scene().WantsFrame(kNow + 62 * kMs));
  // The same node made again starts from the top.
  AddList(rig, 1000);
  AddRows(rig, 9);
  rig.Commit(kNow + 70 * kMs);
  (void)rig.Frame(kNow + 71 * kMs);
  Expect(Near(Resolved(rig, 10).box.y, 0));
}

// Covers: toolkit-demo R38, R46: a wheel turn or a press that comes after a
// commit removed the list, before the next frame is shown, names a list the
// scene no longer holds and does nothing.
void TestAScrollOrAPressOverAListRemovedSinceTheShownFrameDoesNothing() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  ScrollableList(rig);
  Expect(
      rig.Trees().Apply(app::NodeRemove{.window = 1, .node = 1}).has_value());
  rig.Commit(kNow + 1 * kMs);
  ScrollBy(rig, ScrollSourceKind::kWheel, 120, false, kNow + 2 * kMs);
  Pointer(rig, Kind::kPress, 50, 30, kNow + 3 * kMs);
  Pointer(rig, Kind::kRelease, 50, 30, kNow + 4 * kMs);
  (void)rig.Frame(kNow + 5 * kMs);
  Expect(!rig.Scene().Animating(kNow + 6 * kMs));
}

// Covers: toolkit-demo R38: a list that grows or shrinks holds its offset
// within its content.
void TestAListThatLosesRowsHoldsItsOffsetWithinTheContent() {
  Rig rig;
  ScrollableList(rig);
  for (int i = 0; i < 4; ++i) {
    ScrollBy(rig, ScrollSourceKind::kFinger, 100 * 256, false, kNow + i * kMs);
  }
  (void)rig.Frame(kNow + 10 * kMs);
  Expect(Near(Resolved(rig, 10).box.y, -400));
  auto list = Placed<app::SetList>(1, 0, 0, 100, 60);
  list.rows = 10;
  list.row_height = 20;
  Expect(rig.Trees().Apply(list).has_value());
  rig.Commit(kNow + 20 * kMs);
  (void)rig.Frame(kNow + 21 * kMs);
  // 10 rows of 20 are 200 units: from 0 to 140.
  Expect(Near(Resolved(rig, 10).box.y, -140));
}

// ----- The scroll bar (R72 to R75).

using solibre::display::protocol::worker::PointerKind;
using solibre::display::testing::SampleColour;

// Covers: toolkit-demo R74: pressing on the thumb and moving the pointer moves
// the content with it, keeping the pressed point under the pointer, at once.
void TestDraggingTheThumbMovesTheListAtOnceByTheThumbsShare() {
  Rig rig;
  ScrollableList(rig);
  // The list is 60 high; its thumb is 24 long, over 36 of room, at the right
  // edge: x from 90 to 98, y from 0 to 24.
  Pointer(rig, PointerKind::kMotion, 94, 10);
  Pointer(rig, PointerKind::kPress, 94, 10);
  Pointer(rig, PointerKind::kMotion, 94, 28);
  (void)rig.Frame(kNow + kMs);
  // 18 of 36: half of the 19,940 units of content that can be passed.
  Expect(Near(Resolved(rig, 10).box.y, -9970, 0.5));
  Pointer(rig, PointerKind::kMotion, 94, 500);
  (void)rig.Frame(kNow + 2 * kMs);
  Expect(Near(Resolved(rig, 10).box.y, -19940, 0.5));
  Pointer(rig, PointerKind::kRelease, 94, 500);
  Pointer(rig, PointerKind::kMotion, 94, 20);
  (void)rig.Frame(kNow + 3 * kMs);
  // The release ended it: a motion changes nothing.
  Expect(Near(Resolved(rig, 10).box.y, -19940, 0.5));
}

// Covers: toolkit-demo R74: at 2 pixels a unit the thumb is dragged by the same
// units.
void TestDraggingTheThumbAtAScaleOf2MovesTheListByTheSameShare() {
  Rig rig(2);
  ScrollableList(rig);
  Pointer(rig, PointerKind::kMotion, 94, 10);
  Pointer(rig, PointerKind::kPress, 94, 10);
  Pointer(rig, PointerKind::kMotion, 94, 28);
  (void)rig.Frame(kNow + kMs);
  Expect(Near(Resolved(rig, 10).box.y * 2, -9970 * 2, 1));
}

// Covers: toolkit-demo R72: the bar shows while the pointer is over it, in the
// colours of its states, and for 800 ms after, then fades.
void TestTheBarShowsWhileThePointerIsOverItWithTheStatesColoursAndThenFades() {
  Rig rig;
  ScrollableList(rig);
  Expect(Resolved(rig, 1).scroll_y.track_colour.alpha == 0);
  Pointer(rig, PointerKind::kMotion, 92, 40, kNow);
  (void)rig.Frame(kNow + 10 * kMs);
  Expect(Resolved(rig, 1).scroll_y.track_colour ==
         SampleColour(solibre::display::ColourRole::kScrollBarTrack,
                      Variant::kLight));
  Expect(Resolved(rig, 1).scroll_y.thumb_colour ==
         SampleColour(solibre::display::ColourRole::kScrollBarThumb,
                      Variant::kLight));
  Expect(Resolved(rig, 1).scroll_y.indicator.Empty());
  // On the thumb, its hover colour, moving there over `motion.state`.
  Pointer(rig, PointerKind::kMotion, 94, 10, kNow + 1000 * kMs);
  (void)rig.Frame(kNow + 1000 * kMs);
  Expect(Resolved(rig, 1).scroll_y.thumb_colour ==
         SampleColour(solibre::display::ColourRole::kScrollBarThumb,
                      Variant::kLight));
  Expect(rig.Scene().Animating(kNow + 1060 * kMs));
  (void)rig.Frame(kNow + 1200 * kMs);
  Expect(Resolved(rig, 1).scroll_y.thumb_colour ==
         SampleColour(solibre::display::ColourRole::kScrollBarThumbHover,
                      Variant::kLight));
  // Pressed, the pressed colour.
  Pointer(rig, PointerKind::kPress, 94, 10, kNow + 1300 * kMs);
  (void)rig.Frame(kNow + 1500 * kMs);
  Expect(Resolved(rig, 1).scroll_y.thumb_colour ==
         SampleColour(solibre::display::ColourRole::kScrollBarThumbPressed,
                      Variant::kLight));
  Pointer(rig, PointerKind::kRelease, 94, 10, kNow + 1600 * kMs);
  // The pointer leaves the band: shown 800 ms more, then faded over 200.
  Pointer(rig, PointerKind::kMotion, 20, 40, kNow + 2000 * kMs);
  (void)rig.Frame(kNow + 2700 * kMs);
  Expect(Resolved(rig, 1).scroll_y.track_colour.alpha == 255);
  Expect(rig.Scene().NextDeadline(kNow + 2700 * kMs) ==
         std::optional<std::int64_t>(kNow + 2800 * kMs));
  (void)rig.Frame(kNow + 2900 * kMs);
  Expect(Resolved(rig, 1).scroll_y.track_colour.alpha == 128);
  (void)rig.Frame(kNow + 3100 * kMs);
  Expect(Resolved(rig, 1).scroll_y.track_colour.alpha == 0);
  Expect(!rig.Scene().Animating(kNow + 3100 * kMs));
}

void TestTheBarHasNoRowOrNodeHoverUnderItsBandAndAShownBarReplacesTheIndicator() {
  Rig rig;
  ScrollableListWithTheIndicatorShown(rig);
  Pointer(rig, PointerKind::kMotion, 92, 40, kNow + 100 * kMs);
  (void)rig.Frame(kNow + 200 * kMs);
  Expect(Resolved(rig, 1).scroll_y.indicator.Empty());
  Expect(Resolved(rig, 1).scroll_y.track_colour.alpha == 255);
}

// Covers: toolkit-demo R75: a press in the track pages toward it, and held
// pages again every 100 ms after 500 ms until the thumb covers the pointer.
void TestAPressInTheTrackPagesAndHeldPagesAgainUntilTheThumbCoversThePointer() {
  Rig rig;
  ScrollableList(rig);
  Pointer(rig, PointerKind::kMotion, 94, 50);
  Pointer(rig, PointerKind::kPress, 94, 50);
  // A page is the node's height less 48 units: 12.
  (void)rig.Frame(kNow + 200 * kMs);
  Expect(Near(Resolved(rig, 10).box.y, -12));
  Expect(rig.Scene().NextDeadline(kNow + 200 * kMs) ==
         std::optional<std::int64_t>(kNow + 500 * kMs));
  rig.Scene().OnTime(kNow + 500 * kMs);
  (void)rig.Frame(kNow + 700 * kMs);
  Expect(Near(Resolved(rig, 10).box.y, -24));
  rig.Scene().OnTime(kNow + 600 * kMs);
  (void)rig.Frame(kNow + 800 * kMs);
  Expect(Near(Resolved(rig, 10).box.y, -36));
  Pointer(rig, PointerKind::kRelease, 94, 50, kNow + 850 * kMs);
  rig.Scene().OnTime(kNow + 900 * kMs);
  (void)rig.Frame(kNow + 1200 * kMs);
  Expect(Near(Resolved(rig, 10).box.y, -36));
}

void TestTheThumbOverThePressedPointerEndsTheRepeat() {
  Rig rig;
  ScrollableList(rig);
  // A press at the thumb's own place pages nowhere.
  Pointer(rig, PointerKind::kMotion, 94, 20);
  Pointer(rig, PointerKind::kPress, 94, 20);
  Pointer(rig, PointerKind::kPress, 94, 20);
  (void)rig.Frame(kNow + 200 * kMs);
  Expect(Near(Resolved(rig, 10).box.y, 0));
}

// Covers: toolkit-demo R73, R74: a drag in progress ends with its list.
void TestAListRemovedDuringADragEndsItAndItsDeadlines() {
  Rig rig;
  ScrollableList(rig);
  Pointer(rig, PointerKind::kMotion, 94, 10);
  Pointer(rig, PointerKind::kPress, 94, 10);
  Expect(
      rig.Trees().Apply(app::NodeRemove{.window = 1, .node = 1}).has_value());
  rig.Commit(kNow + 10 * kMs);
  (void)rig.Frame(kNow + 20 * kMs);
  Pointer(rig, PointerKind::kMotion, 94, 40, kNow + 30 * kMs);
  Pointer(rig, PointerKind::kRelease, 94, 40, kNow + 40 * kMs);
  (void)rig.Frame(kNow + 50 * kMs);
  Expect(!rig.Scene().Animating(kNow + 3000 * kMs));
  Expect(!rig.Scene().NextDeadline(kNow + 3000 * kMs).has_value());
  Expect(!rig.Scene().WantsFrame(kNow + 3000 * kMs));
}

// Covers: files-app R37, R44: a focus request takes a field in the window's
// next frame and tells of the field it took the focus from and the one it
// gave it to.
void TestAFocusRequestMovesTheFocusAndTellsOfTheFields() {
  Rig rig;
  rig.Field(5, 10, 10);
  rig.Field(6, 50, 10, "", 30, false);
  rig.CommitAndFocus();
  (void)rig.Frame();
  Expect(FocusTold(rig) == Strings{"5:on"});
  rig.Scene().RequestFocus(6);
  Expect(rig.Scene().WantsFrame(kNow));
  (void)rig.Frame();
  (void)rig.Frame();
  Expect(FocusTold(rig) == (Strings{"5:off", "6:on"}));
  Expect(!Resolved(rig, 6).ring.Empty());
  Expect(Resolved(rig, 5).ring.Empty());
  rig.Scene().RequestFocus(std::nullopt);
  (void)rig.Frame();
  (void)rig.Frame();
  Expect(FocusTold(rig) == Strings{"6:off"});
  Expect(Resolved(rig, 6).ring.Empty());
}

// Covers: files-app R37: while the window has no keyboard focus the request
// waits for it, in place of the first field.
void TestAFocusRequestWaitsForTheWindowsKeyboardFocus() {
  Rig rig;
  rig.Field(5, 10, 10);
  rig.Field(6, 50, 10);
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().RequestFocus(6);
  (void)rig.Frame(kNow + kMs);
  Expect(FocusTold(rig).empty());
  rig.Scene().OnFocus(true, kNow + 2 * kMs);
  Expect(FocusTold(rig) == Strings{"6:on"});
}

// Covers: files-app R37, R38: a request of the commit that makes the window
// is applied in its first frame.
void TestAFocusRequestOfTheCommitThatMadeTheFieldIsTakenInTheFirstFrame() {
  Rig rig;
  rig.Field(5, 10, 10, "", 30, false);
  rig.Commit();
  rig.Scene().OnFocus(true, kNow);
  rig.Scene().RequestFocus(5);
  (void)rig.Frame();
  Expect(FocusTold(rig) == Strings{"5:on"});
}

// Covers: files-app R44: a commit that disables the focused field tells of
// it, and one that removes it does not.
void TestACommitThatDisablesOrRemovesTheFocusedFieldTellsOnlyOfTheFirst() {
  Rig rig;
  rig.Field(5, 10, 10);
  rig.CommitAndFocus();
  (void)rig.Frame();
  Expect(FocusTold(rig) == Strings{"5:on"});
  auto field = Placed<app::SetField>(5, 10, 10, 30, 20);
  field.max_length = 10;
  field.item.enabled = false;
  Expect(rig.Trees().Apply(field).has_value());
  rig.Commit();
  Expect(FocusTold(rig) == Strings{"5:off"});

  Rig other;
  other.Field(5, 10, 10);
  other.CommitAndFocus();
  (void)other.Frame();
  (void)FocusTold(other);
  other.Remove(5);
  other.Commit();
  Expect(FocusTold(other).empty());
}

// Covers: toolkit-parts R70
// A box 4 at (0, 0) of 100 by 80 holding field 5, with the focus on the field.
void HiddenBoxRig(Rig &rig) {
  AddBoxNode(rig, 4, 0, 0, 0, 100, 80);
  AddFieldNode(rig, 5, 4, 10, 10);
  rig.CommitAndFocus();
  (void)rig.Frame();
}

void SetHidden(Rig &rig, std::uint32_t node, bool hidden) {
  auto box = Placed<app::SetBox>(node, 0, 0, 100, 80);
  box.hidden = hidden;
  Expect(rig.Trees().Apply(box).has_value());
  rig.Commit();
}

// Types an "a" with the focus on a field: the toolkit edits a plain field, so
// the worker takes no key and makes no change, and the field has the focus.
void TypeAnA(Rig &rig) {
  Expect(rig.Scene().FocusedControl().has_value());
  Expect(!rig.Scene().OnKey(
      solibre::display::protocol::worker::Key{
          .window = 1, .keysym = 0x61, .text = "a", .pressed = true},
      kNow, rig.Styled()));
}

// A box 4 at (0, 0) of 100 by 80 holding a region 6 at (10, 10), committed.
void RegionInBoxRig(Rig &rig) {
  AddBoxNode(rig, 4, 0, 0, 0, 100, 80);
  Expect(rig.Trees().Apply(Added(6, app::NodeKind::kRegion, 4)).has_value());
  Expect(
      rig.Trees().Apply(Placed<app::SetRegion>(6, 10, 10, 20, 20)).has_value());
  rig.Commit();
  (void)rig.Frame();
}

void SetBoxEnabled(Rig &rig, std::uint32_t node, bool enabled) {
  auto box = Placed<app::SetBox>(node, 0, 0, 100, 80);
  box.item.enabled = enabled;
  Expect(rig.Trees().Apply(box).has_value());
  rig.Commit();
}

// Covers: toolkit-polish R2, R3: the field the focus is on loses it, and is
// told, when a box above it is disabled.
void TestAFocusedFieldInABoxDisabledLaterLosesTheFocusAndTellsTheApp() {
  Rig rig;
  HiddenBoxRig(rig);
  Expect(FocusTold(rig) == Strings{"5:on"});
  SetBoxEnabled(rig, 4, false);
  Expect(FocusTold(rig) == Strings{"5:off"});
  (void)rig.Frame();
  Expect(!rig.Scene().WantsFrame(kNow));
  // Tab finds nothing to focus while its box is disabled.
  Expect(!Key(rig, kTab));
  Expect(FocusTold(rig).empty());
}

// Covers: toolkit-polish R2: a field in a disabled box never takes the first
// focus, and Tab skips it.
void TestAFieldInADisabledBoxTakesNeitherTheFirstFocusNorTab() {
  Rig rig;
  AddBoxNode(rig, 4, 0, 0, 0, 100, 80);
  AddFieldNode(rig, 5, 4, 10, 10);
  SetBoxEnabled(rig, 4, false);
  rig.CommitAndFocus();
  (void)rig.Frame();
  Expect(FocusTold(rig).empty());
  Expect(!Key(rig, kTab));
  Expect(FocusTold(rig).empty());
}

// Covers: toolkit-polish R2: a press on a node in a disabled box gives the
// app no region event.
void TestARegionInADisabledBoxTakesNoPress() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  RegionInBoxRig(rig);
  SetBoxEnabled(rig, 4, false);
  (void)rig.Frame();
  Pointer(rig, Kind::kPress, 15, 15);
  Pointer(rig, Kind::kRelease, 15, 15);
  Expect(rig.Scene().TakeEvents().empty());
}

// A scroll node 1 of 100 by 60 over a content box 2 of 100 by 300, in a
// disabled box 4, drawn once.
void ScrollInADisabledBox(Rig &rig) {
  AddBoxNode(rig, 4, 0, 0, 0, 100, 80);
  AddScrollNode(rig, 1, 4, 0, 0, 100, 60);
  AddBoxNode(rig, 2, 1, 0, 0, 100, 300);
  SetBoxEnabled(rig, 4, false);
  (void)rig.Frame();
}

// Covers: toolkit-polish R2: a list in a disabled box still scrolls by the
// wheel, as one disabled itself does.
void TestAListInADisabledBoxStillScrollsByTheWheel() {
  Rig rig;
  ScrollInADisabledBox(rig);
  WheelOverAt(rig, 50, 30);
  Expect(Resolved(rig, 2).box.y < 0);
}

// Covers: toolkit-polish R2: a scroll bar in a disabled box still drags, as
// one in a list disabled itself does.
void TestAScrollBarInADisabledBoxStillDrags() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  ScrollInADisabledBox(rig);
  Pointer(rig, Kind::kMotion, 94, 5);
  (void)rig.Frame();
  Pointer(rig, Kind::kPress, 94, 5);
  Pointer(rig, Kind::kMotion, 94, 25);
  (void)rig.Frame(kNow + kMs);
  Expect(Resolved(rig, 2).box.y < 0);
}

// Covers: toolkit-polish R2: a button in a disabled box still shows its
// tooltip, as one disabled itself does.
void TestAButtonInADisabledBoxStillShowsItsTooltip() {
  Rig rig;
  AddBoxNode(rig, 4, 0, 0, 0, 100, 80);
  Expect(rig.Trees().Apply(Added(1, app::NodeKind::kButton, 4)).has_value());
  Expect(
      rig.Trees().Apply(Placed<app::SetButton>(1, 10, 10, 30, 20)).has_value());
  Expect(rig.Trees()
             .Apply(app::SetTooltip{
                 .window = 1, .node = 1, .text = "Save", .beside = -1})
             .has_value());
  SetBoxEnabled(rig, 4, false);
  (void)rig.Frame();
  RestAt(rig, 15, 15);
  Expect(rig.Scene().Shown().tooltip.has_value());
}

// Covers: toolkit-parts R70
void TestAHiddenBoxAndItsContentAreNotShown() {
  Rig rig;
  HiddenBoxRig(rig);
  Expect(Resolved(rig, 5).id == 5);
  SetHidden(rig, 4, true);
  (void)rig.Frame();
  Expect(Resolved(rig, 4).id == 0 && Resolved(rig, 5).id == 0);
  DrawList list;
  rig.Scene().Draw(
      list, Region(PixelRect{.x = 0, .y = 0, .width = 100, .height = 80}));
  Expect(list.size() == 1);
  SetHidden(rig, 4, false);
  (void)rig.Frame();
  Expect(Resolved(rig, 5).id == 5);
}

// Covers: toolkit-parts R70
void TestAFocusedFieldInAHiddenBoxLosesTheFocusAndTellsTheApp() {
  Rig rig;
  HiddenBoxRig(rig);
  Expect(FocusTold(rig) == Strings{"5:on"});
  SetHidden(rig, 4, true);
  Expect(FocusTold(rig) == Strings{"5:off"});
  (void)rig.Frame();
  Expect(!rig.Scene().WantsFrame(kNow));
  // Tab finds nothing to focus while the field is hidden.
  Expect(!Key(rig, kTab));
  Expect(FocusTold(rig).empty());
}

// Covers: toolkit-parts R70
void TestAHiddenButtonTakesNoPress() {
  Rig rig;
  RegionInBoxRig(rig);
  SetHidden(rig, 4, true);
  (void)rig.Frame();
  using Kind = solibre::display::protocol::worker::PointerKind;
  Pointer(rig, Kind::kPress, 15, 15);
  Expect(rig.Scene().TakeEvents().empty());
  SetHidden(rig, 4, false);
  (void)rig.Frame();
  Pointer(rig, Kind::kPress, 15, 15);
  Expect(rig.Scene().TakeEvents().size() == 1);
}

// Covers: toolkit-parts R70
void TestAFieldInAHiddenBoxKeepsItsTextAndCaret() {
  Rig rig;
  HiddenBoxRig(rig);
  // The toolkit sends the text and puts the caret after its first letter.
  Expect(rig.Trees()
             .Apply(app::SetFieldText{
                 .window = 1, .node = 5, .text = "ab", .caret = 2, .anchor = 1})
             .has_value());
  rig.Commit();
  (void)rig.Frame();
  const int before = Resolved(rig, 5).selection.at(0).width;
  SetHidden(rig, 4, true);
  (void)rig.Frame();
  SetHidden(rig, 4, false);
  (void)rig.Frame();
  rig.Scene().RequestFocus(5);
  (void)rig.Frame();
  Expect(Resolved(rig, 5).selection.at(0).width == before);
}

void TestTabFocusesTheFirstControlAndOnlyAFocusedWindowShowsItsRing() {
  Rig rig;
  rig.Button(5, 10, 10);
  rig.Field(6, 50, 10);
  rig.CommitAndFocus();
  Expect(rig.Scene().WantsFrame(kNow));
  (void)rig.Frame();
  // The first field took the focus with the window's.
  Expect(!Resolved(rig, 6).ring.Empty());
  Expect(Resolved(rig, 5).ring.Empty());
  Expect(Key(rig, kTab));
  (void)rig.Frame();
  Expect(!Resolved(rig, 5).ring.Empty());
  Expect(Resolved(rig, 6).ring.Empty());
  rig.Scene().OnFocus(false, kNow);
  (void)rig.Frame();
  Expect(Resolved(rig, 5).ring.Empty());
}

// Covers: toolkit-polish R55: a control whose ring setting is off still takes
// the focus by Tab, which then moves on from it, and draws no ring; the
// control after it draws its own.
void TestAControlWithItsRingOffStillTakesTheFocusByTab() {
  Rig rig;
  rig.Button(5, 10, 10, true, false, false);
  rig.Button(7, 50, 10);
  rig.CommitAndFocus();
  Expect(Key(rig, kTab));
  (void)rig.Frame();
  Expect(Resolved(rig, 5).ring.Empty());
  Expect(Key(rig, kTab));
  (void)rig.Frame();
  Expect(Resolved(rig, 5).ring.Empty());
  Expect(!Resolved(rig, 7).ring.Empty());
}

// Covers: toolkit-polish R55: a field whose ring setting is off takes the
// focus by a click, and what is typed goes into it, with no ring.
void TestAFieldWithItsRingOffStillTakesTheFocusByClick() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  rig.Button(5, 10, 10);
  rig.Field(6, 50, 10, "", 30, false, false);
  rig.CommitAndFocus();
  Pointer(rig, Kind::kPress, 60, 20);
  Pointer(rig, Kind::kRelease, 60, 20);
  (void)rig.Frame();
  Expect(Resolved(rig, 6).ring.Empty());
  TypeAnA(rig);
}

void TestAFocusedControlThatIsRemovedLeavesNoFocusUntilTab() {
  Rig rig;
  rig.Button(5, 10, 10);
  rig.Button(7, 50, 10);
  rig.CommitAndFocus();
  Expect(Key(rig, kTab));
  (void)rig.Frame();
  Expect(!Resolved(rig, 5).ring.Empty());
  rig.Remove(5);
  rig.Commit();
  (void)rig.Frame();
  Expect(Resolved(rig, 7).ring.Empty());
  Expect(Key(rig, kTab));
  (void)rig.Frame();
  Expect(!Resolved(rig, 7).ring.Empty());
}

// Covers: toolkit-demo R23: Tab after a commit removed the control the shown
// frame still names moves no focus to it, and nothing is dereferenced.
void TestTabToAControlRemovedSinceTheShownFrameDoesNothing() {
  Rig rig;
  rig.Button(5, 10, 10);
  rig.CommitAndFocus();
  rig.Remove(5);
  rig.Commit();
  (void)Key(rig, kTab);
  (void)rig.Frame();
  Expect(Resolved(rig, 5).ring.Empty());
}

void TestADisabledFocusedButtonLosesTheFocus() {
  Rig rig;
  rig.Button(5, 10, 10);
  rig.CommitAndFocus();
  Expect(Key(rig, kTab));
  (void)rig.Frame();
  rig.Button(5, 10, 10, false);
  rig.Commit();
  (void)rig.Frame();
  Expect(Resolved(rig, 5).ring.Empty());
}

void TestSpaceOnAFocusedButtonGivesTheAppItsRegionEventsAndIsTaken() {
  Rig rig;
  rig.Button(5, 10, 10);
  rig.CommitAndFocus();
  Expect(Key(rig, kTab));
  Expect(Key(rig, kSpace));
  Expect(rig.Scene().TakeEvents().size() == 1);
  Expect(Key(rig, kSpace, false));
  Expect(rig.Scene().TakeEvents().size() == 2);
  Expect(!Key(rig, 0xffbe));
}

// Covers: system-settings R12, R28: a click or Space on a switch gives the
// owner a flip to apply, and no region event; the scene wants a frame.
void TestAClickOrSpaceOnASwitchGivesTheOwnerAFlipAndNoRegionEvent() {
  Rig rig;
  rig.Switch(5, 10, 10);
  rig.CommitAndFocus();
  (void)rig.Frame();
  namespace worker = solibre::display::protocol::worker;
  Pointer(rig, worker::PointerKind::kPress, 20, 20);
  Expect(rig.Scene().TakeFlips().empty());
  Pointer(rig, worker::PointerKind::kRelease, 20, 20);
  Expect(rig.Scene().TakeFlips() == std::vector<std::uint32_t>{5});
  Expect(rig.Scene().TakeFlips().empty());
  Expect(rig.Scene().TakeEvents().empty());
  Expect(rig.Scene().WantsFrame(kNow));
  (void)rig.Frame();
  Expect(Key(rig, kTab));
  Expect(Key(rig, kSpace));
  Expect(rig.Scene().TakeFlips().empty());
  Expect(Key(rig, kSpace, false));
  Expect(rig.Scene().TakeFlips() == std::vector<std::uint32_t>{5});
  Expect(rig.Scene().TakeEvents().empty());
}

// Covers: system-settings R12: a disabled switch flips nothing and Enter is
// not taken on an enabled one.
void TestADisabledSwitchGivesNoFlipAndEnterIsNotTaken() {
  Rig rig;
  rig.Switch(5, 10, 10, false);
  rig.Switch(6, 10, 50);
  rig.CommitAndFocus();
  (void)rig.Frame();
  namespace worker = solibre::display::protocol::worker;
  Pointer(rig, worker::PointerKind::kPress, 20, 20);
  Pointer(rig, worker::PointerKind::kRelease, 20, 20);
  Expect(rig.Scene().TakeFlips().empty());
  Expect(Key(rig, kTab));
  Expect(!Key(rig, kReturn));
  Expect(!Key(rig, kReturn, false));
  Expect(rig.Scene().TakeFlips().empty());
}

// Covers: system-settings R11, R28: when `on` changes, by the app's set or by
// a flip, the knob moves from one end to the other over `motion.state` (120
// ms in the sample theme), eased out, and the track's colour with it.
void TestASwitchsKnobAndTrackMoveOverTheStateTimeWhenOnChanges() {
  Rig rig;
  rig.Switch(5, 10, 10);
  rig.Commit();
  (void)rig.Frame(kNow);
  const int start = Resolved(rig, 5).knob.x;
  const solibre::display::Colour off = Resolved(rig, 5).fill;
  // The app turns it on: the next frames move.
  auto set = Placed<app::SetSwitch>(5, 10, 10, 40, 24);
  set.on = true;
  set.item.enabled = true;
  Expect(rig.Trees().Apply(set).has_value());
  rig.Commit(kNow + kMs);
  (void)rig.Frame(kNow + kMs);
  Expect(Resolved(rig, 5).knob.x == start);
  Expect(rig.Scene().WantsFrame(kNow + kMs));
  (void)rig.Frame(kNow + 61 * kMs);
  const int halfway = Resolved(rig, 5).knob.x;
  Expect(halfway > start + 8 && halfway < start + 16);
  Expect(Resolved(rig, 5).fill != off);
  (void)rig.Frame(kNow + 200 * kMs);
  Expect(Resolved(rig, 5).knob.x == start + 16);
  Expect(!rig.Scene().Animating(kNow + 200 * kMs));
}

// Covers: system-settings R11, R12: a flip, which the owner writes into the
// tree, moves the knob in the same way and damages the switch's box.
void TestAFlipDamagesTheSwitchAndMovesItsKnob() {
  Rig rig;
  rig.Switch(5, 10, 10);
  rig.CommitAndFocus();
  (void)rig.Frame(kNow);
  const int start = Resolved(rig, 5).knob.x;
  namespace worker = solibre::display::protocol::worker;
  Pointer(rig, worker::PointerKind::kPress, 20, 20);
  Pointer(rig, worker::PointerKind::kRelease, 20, 20);
  const auto flips = rig.Scene().TakeFlips();
  Expect(flips == std::vector<std::uint32_t>{5});
  Expect(rig.Trees().Flip(1, 5) == 1U);
  Expect(rig.Scene().WantsFrame(kNow));
  // The move starts at the flip, so the knob is where it was, and then goes.
  (void)rig.Frame(kNow);
  Expect(Resolved(rig, 5).knob.x == start);
  const Region damage = rig.Frame(kNow + 61 * kMs);
  Expect(damage.Covers(PixelRect{.x = 10, .y = 10, .width = 40, .height = 24}));
  Expect(Resolved(rig, 5).knob.x > start);
  (void)rig.Frame(kNow + 200 * kMs);
  Expect(Resolved(rig, 5).knob.x == start + 16);
}

// Covers: file-tracking R39: Enter on a focused plain field is the app's key,
// which the toolkit turns into a submission; the worker submits none.
void TestEnterOnAFocusedFieldIsNotTakenAndSubmitsNothing() {
  Rig rig;
  rig.Field(6, 50, 10);
  rig.CommitAndFocus();
  Expect(!Key(rig, kReturn));
}

void TestAHoverOrAPressWantsAFrameAndMovesTheButtonsFillOverTheStateTime() {
  Rig rig;
  rig.RecolourHover();
  rig.Button(5, 10, 10);
  rig.Commit();
  (void)rig.Frame(kNow);
  const solibre::display::Colour plain = Resolved(rig, 5).fill;
  Pointer(rig, solibre::display::protocol::worker::PointerKind::kMotion, 20,
          15);
  Expect(rig.Scene().WantsFrame(kNow));
  (void)rig.Frame(kNow);
  Expect(Resolved(rig, 5).fill == plain);
  Expect(rig.Scene().WantsFrame(kNow + 60 * kMs));
  (void)rig.Frame(kNow + 60 * kMs);
  const solibre::display::Colour middle = Resolved(rig, 5).fill;
  Expect(!(middle == plain));
  (void)rig.Frame(kNow + 120 * kMs);
  const solibre::display::Colour hover = Resolved(rig, 5).fill;
  Expect(!(hover == middle));
  Expect(!(hover == plain));
  (void)rig.Frame(kNow + 240 * kMs);
  Expect(!rig.Scene().WantsFrame(kNow + 240 * kMs));
  Expect(Resolved(rig, 5).fill == hover);
}

constexpr std::uint32_t kLeft = 0xff51;
constexpr std::uint32_t kLowerA = 0x61;

bool Type(Rig &rig, std::uint32_t keysym, const std::string &text,
          std::int64_t now = kNow) {
  return rig.Scene().OnKey(
      solibre::display::protocol::worker::Key{
          .window = 1, .keysym = keysym, .text = text, .pressed = true},
      now, rig.Styled());
}

// A window whose field 6, "hello" in a box of 100, is focused, and the frame
// shown.
void FocusedField(Rig &rig) {
  rig.Field(6, 10, 10, "hello", 100);
  rig.CommitAndFocus();
  (void)rig.Frame();
}

// What the toolkit's `set-field-text` does: the field has the text, the caret
// and the anchor after the commit, and the frame is made.
void ToolkitSets(Rig &rig, const std::string &text, std::uint64_t caret,
                 std::uint64_t anchor) {
  Expect(rig.Trees()
             .Apply(app::SetFieldText{.window = 1,
                                      .node = 6,
                                      .text = text,
                                      .caret = caret,
                                      .anchor = anchor})
             .has_value());
  rig.Commit();
  (void)rig.Frame();
}

// Covers: file-tracking R39: the worker takes no key of a plain field and
// makes no change of its text, whatever the key: the toolkit edits it.
void TestTypingInTheFocusedFieldIsNotTakenAndChangesNothing() {
  Rig rig;
  FocusedField(rig);
  Expect(!Type(rig, kLowerA, "x"));
  Expect(!Type(rig, kLeft, ""));
  (void)rig.Frame();
  Expect(Resolved(rig, 6).caret.x == 60);
}

// Covers: file-tracking R39: the caret is at the end of the text until the
// toolkit moves it, and then it is where the toolkit put it.
void TestTheCaretIsAtTheEndOfTheTextAndFollowsTheToolkit() {
  Rig rig;
  FocusedField(rig);
  // Five letters of 10 pixels from the box's left, 10.
  Expect(Resolved(rig, 6).caret.x == 60);
  ToolkitSets(rig, "hello", 4, 4);
  Expect(Resolved(rig, 6).caret.x == 50);
  Expect(Resolved(rig, 6).selection.empty());
}

// Covers: steadier-speed-checks R22, file-tracking R39: a text the toolkit
// sends whose caret is the one the last frame showed keeps that caret: Left,
// then X, between two frames, leave the caret after the X, not at the text's
// end.
void TestATextWithTheCaretTheFrameShowedKeepsThatCaret() {
  Rig rig;
  FocusedField(rig);
  ToolkitSets(rig, "hello", 4, 4);
  Expect(Resolved(rig, 6).caret.x == 50);
  Expect(
      rig.Trees()
          .Apply(app::SetFieldText{
              .window = 1, .node = 6, .text = "hello", .caret = 3, .anchor = 3})
          .has_value());
  ToolkitSets(rig, "helXlo", 4, 4);
  Expect(Resolved(rig, 6).caret.x == 50);
}

// Covers: steadier-speed-checks R22, file-tracking R39: a field the toolkit
// set before it was ever focused shows the toolkit's caret once focused.
void TestAFieldSetBeforeItsFocusShowsTheToolkitsCaret() {
  Rig rig;
  rig.Field(6, 10, 10, "hello", 100);
  rig.Commit();
  (void)rig.Frame();
  ToolkitSets(rig, "hello", 2, 2);
  rig.Scene().OnFocus(true, kNow);
  (void)rig.Frame();
  Expect(Resolved(rig, 6).caret.x == 30);
}

// Covers: file-tracking R39: a selection the toolkit sends is the frame's, and
// the text it sends replaces the field's.
void TestASelectionTheToolkitSendsIsShown() {
  Rig rig;
  FocusedField(rig);
  Expect(Resolved(rig, 6).selection.empty());
  ToolkitSets(rig, "hello", 5, 0);
  Expect(Resolved(rig, 6).selection.size() == 1);
  Expect(Resolved(rig, 6).selection.at(0).x == 10);
  Expect(Resolved(rig, 6).selection.at(0).width == 50);
  ToolkitSets(rig, "helloX", 6, 6);
  Expect(Resolved(rig, 6).selection.empty());
  Expect(Resolved(rig, 6).caret.x == 70);
}

// Covers: file-tracking R39, R44: a press and a drag on a plain field are
// text pointers at their place in the text, which move nothing in the worker.
void TestAPressAndADragOnAFieldAreTextPointersAndMoveNoCaret() {
  Rig rig;
  FocusedField(rig);
  using Kind = solibre::display::protocol::worker::PointerKind;
  Pointer(rig, Kind::kPress, 31, 20);
  Pointer(rig, Kind::kMotion, 52, 20);
  Pointer(rig, Kind::kRelease, 52, 20);
  (void)rig.Frame();
  const auto pointers = rig.Scene().TakeTextPointers();
  Expect(pointers.size() == 2);
  Expect(pointers.at(0).kind == app::TextPointerKind::kPress);
  Expect(pointers.at(0).node == 6 && pointers.at(0).x == 21);
  Expect(pointers.at(1).kind == app::TextPointerKind::kDrag);
  Expect(pointers.at(1).x == 42);
  Expect(rig.Scene().TakeTextPointers().empty());
  Expect(Resolved(rig, 6).caret.x == 60);
  Expect(Resolved(rig, 6).selection.empty());
}

// Covers: file-tracking R39: a field that is removed loses its editor, and
// the caret of a field made again is at the end of its text.
void TestAFieldThatIsRemovedLosesItsEditorAndStartsAtTheEndAgain() {
  Rig rig;
  FocusedField(rig);
  ToolkitSets(rig, "hello", 3, 3);
  Expect(Resolved(rig, 6).caret.x == 40);
  rig.Remove(6);
  rig.Commit();
  (void)rig.Frame();
  rig.Field(6, 10, 10, "hello", 100);
  rig.Commit();
  (void)rig.Frame();
  // No control is focused until Tab gives one.
  Expect(!Type(rig, kLeft, ""));
  Expect(Type(rig, 0xff09, ""));
  (void)rig.Frame();
  Expect(Resolved(rig, 6).caret.x == 60);
}

void TestTheTextScrollsSoTheCaretStaysInsideTheBox() {
  Rig rig;
  rig.Field(6, 10, 10, "abcdefgh", 50);
  rig.CommitAndFocus();
  (void)rig.Frame();
  // Eight letters of 10 pixels in a box of 50: the caret at the end is at the
  // box's right edge, which it stays inside.
  Expect(Resolved(rig, 6).caret.x == 59);
  Expect(Resolved(rig, 6).text_origin.x == 10 - 30);
}

constexpr std::int64_t kSecond = 1000 * kMs;

// Covers: toolkit-demo R28, R46: the caret is shown, then hidden, in turn; a
// frame is wanted only when it changes, at the deadline `NextBlink` gives.
void TestTheFocusedFieldsCaretBlinksAndOnlyAChangeWantsAFrame() {
  Rig rig;
  FocusedField(rig);
  Expect(!Resolved(rig, 6).caret.Empty());
  Expect(!rig.Scene().WantsFrame(kNow + 100 * kMs));
  Expect(rig.Scene().NextBlink(kNow) == kNow + 500 * kMs);
  Expect(!rig.Scene().WantsFrame(kNow + 499 * kMs));
  Expect(rig.Scene().WantsFrame(kNow + 500 * kMs));
  Expect(!rig.Frame(kNow + 500 * kMs).Empty());
  Expect(Resolved(rig, 6).caret.Empty());
  Expect(!rig.Scene().WantsFrame(kNow + 900 * kMs));
  Expect(rig.Scene().NextBlink(kNow + 500 * kMs) == kNow + 1000 * kMs);
  Expect(rig.Scene().WantsFrame(kNow + 1000 * kMs));
  (void)rig.Frame(kNow + 1000 * kMs);
  Expect(!Resolved(rig, 6).caret.Empty());
}

// Covers: toolkit-demo R28, R46: with no keyboard focus there is no caret and
// no deadline, and taking it again shows the caret.
void TestAWindowWithoutKeyboardFocusShowsNoCaretAndHasNoDeadline() {
  Rig rig;
  FocusedField(rig);
  rig.Scene().OnFocus(false, kNow + 200 * kMs);
  (void)rig.Frame(kNow + 200 * kMs);
  Expect(Resolved(rig, 6).caret.Empty());
  Expect(!rig.Scene().NextBlink(kNow + 200 * kMs).has_value());
  Expect(!rig.Scene().WantsFrame(kNow + 5 * kSecond));
  // Taken again while the phase would be hidden: shown, from that time.
  rig.Scene().OnFocus(true, kNow + 700 * kMs);
  (void)rig.Frame(kNow + 700 * kMs);
  Expect(!Resolved(rig, 6).caret.Empty());
  Expect(rig.Scene().NextBlink(kNow + 700 * kMs) == kNow + 1200 * kMs);
}

// Covers: toolkit-demo R28: a field that takes the focus by Tab starts shown.
void TestAFieldThatTakesTheFocusByTabStartsShown() {
  Rig rig;
  rig.Button(5, 10, 40);
  rig.Field(6, 10, 10, "hello", 100);
  rig.CommitAndFocus();
  (void)rig.Frame();
  Expect(Key(rig, kTab, true, kNow + 100 * kMs));
  Expect(Key(rig, kTab, true, kNow + 5 * kSecond + 700 * kMs));
  (void)rig.Frame(kNow + 5 * kSecond + 700 * kMs);
  Expect(!Resolved(rig, 6).caret.Empty());
  Expect(rig.Scene().NextBlink(kNow + 5 * kSecond + 700 * kMs) ==
         kNow + 6 * kSecond + 200 * kMs);
}

// Covers: toolkit-demo R28, R46: ten seconds after the last key the caret is
// shown for good, even where the phase is hidden, and the deadline ends.
void TestTheCaretIsShownForGoodTenSecondsAfterTheLastKey() {
  Rig rig;
  FocusedField(rig);
  (void)Type(rig, kLeft, "", kNow + 7 * kSecond + 700 * kMs);
  (void)rig.Frame(kNow + 7 * kSecond + 700 * kMs);
  const std::int64_t settles = kNow + 17 * kSecond + 700 * kMs;
  (void)rig.Frame(settles - 100 * kMs);
  Expect(Resolved(rig, 6).caret.Empty());
  Expect(rig.Scene().NextBlink(settles - 100 * kMs) == settles);
  Expect(rig.Scene().WantsFrame(settles));
  (void)rig.Frame(settles);
  Expect(!Resolved(rig, 6).caret.Empty());
  Expect(!rig.Scene().NextBlink(settles).has_value());
  Expect(!rig.Scene().WantsFrame(settles + 100 * kSecond));
  // The next event makes it blink again.
  Pointer(rig, solibre::display::protocol::worker::PointerKind::kMotion, 20, 15,
          settles + 50 * kSecond + 600 * kMs);
  Expect(rig.Scene().NextBlink(settles + 50 * kSecond + 600 * kMs).has_value());
}

// Covers: toolkit-demo R35, spike-1 bug-reviewer 16: text a `set-field` sets
// that differs puts the caret at the end and clears the selection.
void TestTextTheAppSetsThatDiffersPutsTheCaretAtItsEndAndClearsTheSelection() {
  Rig rig;
  FocusedField(rig);
  ToolkitSets(rig, "hello", 2, 0);
  Expect(Resolved(rig, 6).selection.size() == 1);
  rig.Field(6, 10, 10, "hi", 100);
  rig.Commit();
  (void)rig.Frame();
  Expect(Resolved(rig, 6).selection.empty());
  Expect(Resolved(rig, 6).caret.x == 10 + 20);
}

// Covers: toolkit-demo R35: a commit that keeps the text, whatever else it
// changes, keeps the caret.
void TestACommitThatKeepsTheFieldsTextKeepsItsCaret() {
  Rig rig;
  FocusedField(rig);
  ToolkitSets(rig, "hello", 4, 4);
  rig.Field(6, 10, 10, "hello", 80);
  rig.Commit();
  (void)rig.Frame();
  Expect(Resolved(rig, 6).caret.x == 10 + 40);
}

using solibre::display::protocol::worker::CursorShape;

// Covers: toolkit-demo R50: the text shape over an enabled field, the arrow
// elsewhere, each given once when it changes.
void TestTheCursorIsTheTextShapeOverAFieldAndTheArrowElsewhere() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  rig.Field(6, 10, 10, "hello", 60);
  rig.Button(5, 10, 40);
  rig.Commit();
  (void)rig.Frame();
  Expect(!rig.Scene().TakeCursor().has_value());
  Pointer(rig, Kind::kMotion, 20, 15);
  Expect(rig.Scene().TakeCursor() == CursorShape::kText);
  Expect(!rig.Scene().TakeCursor().has_value());
  Pointer(rig, Kind::kMotion, 30, 18);
  Expect(!rig.Scene().TakeCursor().has_value());
  Pointer(rig, Kind::kMotion, 20, 45);
  Expect(rig.Scene().TakeCursor() == CursorShape::kArrow);
  Pointer(rig, Kind::kMotion, 20, 15);
  Expect(rig.Scene().TakeCursor() == CursorShape::kText);
  Pointer(rig, Kind::kLeave, 20, 15);
  Expect(rig.Scene().TakeCursor() == CursorShape::kArrow);
}

// Covers: toolkit-demo R50: a field that goes away or is disabled under the
// pointer is no longer text, and a new channel gives the shape again.
void TestTheShapeFollowsAFieldThatIsDisabledAndIsGivenAgainAfterAReconnect() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  rig.Field(6, 10, 10, "hello", 60);
  rig.Commit();
  (void)rig.Frame();
  Pointer(rig, Kind::kMotion, 20, 15);
  Expect(rig.Scene().TakeCursor() == CursorShape::kText);
  rig.Scene().ForgetCursor();
  Expect(rig.Scene().TakeCursor() == CursorShape::kText);
  rig.Remove(6);
  rig.Commit();
  (void)rig.Frame();
  Expect(rig.Scene().TakeCursor() == CursorShape::kArrow);
}

// What `TakeBoxSizes` gave, as `5:10x10 ` for node 5 sized 10 by 10 units.
std::string Sized(Rig &rig) {
  std::string told;
  for (const auto &event : rig.Scene().TakeBoxSizes()) {
    told += std::to_string(event.node) + ":" + std::to_string(event.width) +
            "x" + std::to_string(event.height) + " ";
  }
  return told;
}

// A box 5 that reports its size, `width` by 10 units.
void ReportingBox(Rig &rig, int width) {
  rig.Box(5, 0, 0);
  auto box = Placed<app::SetBox>(5, 0, 0, width, 10);
  box.report_size = true;
  Expect(rig.Trees().Apply(box).has_value());
}

// Covers: toolkit-showcase R21: a box that asked is told its size on its
// first layout, and again only when it changes; a box that did not ask never
// is.
void TestABoxThatReportsSizeIsToldItOnceAndAgainOnlyWhenItChanges() {
  Rig rig;
  ReportingBox(rig, 10);
  rig.Box(6, 20, 0);
  rig.CommitAndFocus();
  Expect(Sized(rig) == "5:10x10 ");
  rig.Scene().Resize(SizeD{.width = 120, .height = 90});
  (void)rig.Frame();
  Expect(Sized(rig).empty());
  ReportingBox(rig, 30);
  rig.Commit();
  (void)rig.Frame();
  Expect(Sized(rig) == "5:30x10 ");
}

// Covers: toolkit-showcase R21, slider-follow-ups R10: a box that asks in the
// window's first commit is told its size with no second commit, and a later
// commit that leaves its size alone doesn't tell it again.
void TestABoxThatAsksInTheFirstCommitIsToldItsSizeOnce() {
  Rig rig;
  ReportingBox(rig, 10);
  rig.Create();
  (void)rig.Frame();
  Expect(Sized(rig) == "5:10x10 ");
  rig.Commit();
  (void)rig.Frame();
  Expect(Sized(rig).empty());
}

// What `TakeHovered` gave, as `1:5+ ` for the pointer coming onto node 5 of
// window 1 and `1:5- ` for it leaving.
std::string Told(Rig &rig) {
  std::string told;
  for (const auto &event : rig.Scene().TakeHovered()) {
    told += std::to_string(event.window) + ":" + std::to_string(event.node) +
            (event.inside ? "+ " : "- ");
  }
  return told;
}

// Covers: desktop R26: the buttons that asked for it are told the pointer
// came onto them and left them, a leave before the enter as the pointer
// crosses from one to another, and each change once.
void TestHoveredGivesALeaveThenAnEnterAsThePointerCrossesTwoButtons() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  rig.Button(5, 10, 10, true, true);
  rig.Button(7, 50, 10, true, true);
  rig.CommitAndFocus();
  Expect(Told(rig).empty());
  Pointer(rig, Kind::kMotion, 20, 15);
  Expect(Told(rig) == "1:5+ ");
  Expect(Told(rig).empty());
  Pointer(rig, Kind::kMotion, 25, 18);
  Expect(Told(rig).empty());
  Pointer(rig, Kind::kMotion, 60, 15);
  Expect(Told(rig) == "1:5- 1:7+ ");
  Pointer(rig, Kind::kLeave, 60, 15);
  Expect(Told(rig) == "1:7- ");
}

// Covers: desktop R26: a button that did not ask for hover events, and a
// control that is no button, are never told of, and a button that goes while
// the pointer is on it is told the pointer left.
void TestHoveredIsOnlyForButtonsThatAskedAndEndsWithTheButton() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  Rig rig;
  rig.Button(5, 10, 10, true, false);
  rig.Button(7, 50, 10, true, true);
  rig.Field(6, 10, 40, "hello", 60);
  rig.CommitAndFocus();
  Pointer(rig, Kind::kMotion, 20, 15);
  Expect(Told(rig).empty());
  Pointer(rig, Kind::kMotion, 20, 45);
  Expect(Told(rig).empty());
  Pointer(rig, Kind::kMotion, 60, 15);
  Expect(Told(rig) == "1:7+ ");
  rig.Remove(7);
  rig.Commit();
  (void)rig.Frame();
  Expect(Told(rig) == "1:7- ");
}

// ----- Text areas (text-editor R2 to R10, R45).

using solibre::display::MappedText;
using KeyMessage = solibre::display::protocol::worker::Key;

// An area 5 at (10, 10) of 60 by 40, which holds six letters a line at 10
// pixels each and shows two and a half lines of 16.
void AddArea(Rig &rig, bool enabled = true, const std::string &padding = "",
             std::uint32_t parent = 0) {
  Expect(rig.Trees()
             .Apply(Added(5, app::NodeKind::kTextArea, parent))
             .has_value());
  auto area = Placed<app::SetTextArea>(5, 10, 10, 60, 40);
  area.font = "font.body";
  area.colour = "text.body";
  area.item.enabled = enabled;
  area.container.padding_left = padding;
  area.container.padding_top = padding;
  area.container.padding_right = padding;
  area.container.padding_bottom = padding;
  Expect(rig.Trees().Apply(area).has_value());
}

// The text the app sets in area 5, of `serial`.
void SetAreaTextOf(Rig &rig, const std::string &text,
                   std::uint32_t serial = 0) {
  const auto keeper = std::make_shared<const std::string>(text);
  const std::string_view bytes(*keeper);
  app::SetAreaText set;
  set.window = 1;
  set.node = 5;
  set.serial = serial;
  Expect(rig.Trees()
             .Apply(std::move(set), {},
                    MappedText{.keeper = keeper, .bytes = bytes})
             .has_value());
}

// A window of an area holding `text`, shown and focused, with a frame drawn.
void ShownArea(Rig &rig, const std::string &text, bool enabled = true,
               const std::string &padding = "") {
  AddArea(rig, enabled, padding);
  SetAreaTextOf(rig, text);
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().OnFocus(true, kNow);
  (void)rig.Frame();
}

// What the toolkit does for the edits it makes of area 5: the range
// `[start, end)` of the text of `after` is replaced by `inserted`, giving the
// text of `serial`, with the caret after it; committed.
void ChangeText(Rig &rig, std::uint32_t after, std::uint32_t serial,
                std::uint64_t start, std::uint64_t end,
                const std::string &inserted, std::uint64_t caret) {
  app::ChangeAreaText change;
  change.caret = caret;
  change.anchor = caret;
  change.text = inserted;
  change.start = start;
  change.end = end;
  change.after = after;
  change.serial = serial;
  change.node = 5;
  change.window = 1;
  Expect(rig.Trees().Apply(std::move(change), {}, MappedText{}).has_value());
  rig.Commit();
}

// What the toolkit does to move the caret of area 5: committed.
void MoveCaret(Rig &rig, std::uint64_t caret, std::uint64_t anchor) {
  app::SetCaret move;
  move.window = 1;
  move.node = 5;
  move.caret = caret;
  move.anchor = anchor;
  Expect(rig.Trees().Apply(move).has_value());
  rig.Commit();
}

bool Typed(Rig &rig, const std::string &text, std::uint32_t keysym = 0x61) {
  return rig.Scene().OnKey(
      KeyMessage{.window = 1, .keysym = keysym, .text = text, .pressed = true},
      kNow, rig.Styled());
}

// Covers: file-tracking R39: a key typed in a focused area is not the
// worker's to take: the app hears it, and the worker makes no edit.
void TestTextTypedInAFocusedAreaIsTheAppsToHandle() {
  Rig rig;
  ShownArea(rig, "");
  Expect(!Typed(rig, "a"));
  Expect(rig.Trees().Text(1, 5).Size() == 0);
}

// Covers: text-editor R2: the shown lines are the paragraphs of the text.
void TestTheShownLinesAreTheParagraphsOfTheText() {
  Rig rig;
  ShownArea(rig, "ab\ncd");
  (void)rig.Frame();
  Expect(Resolved(rig, 5).area_lines.size() == 2);
  Expect(Resolved(rig, 5).area_lines.at(1).origin.y == 10 + 16);
}

// Covers: file-tracking R39, R44: a press is the app's to place: the worker
// gives the paragraph it is in and the point within it, and the release.
void TestAPressIsGivenToTheAppAsAPointInAParagraph() {
  Rig rig;
  ShownArea(rig, "abcd");
  (void)rig.Scene().TakeTextPointers();
  Pointer(rig, solibre::display::protocol::worker::PointerKind::kPress, 31, 15);
  Pointer(rig, solibre::display::protocol::worker::PointerKind::kRelease, 31,
          15);
  const auto pointers = rig.Scene().TakeTextPointers();
  Expect(pointers.size() == 2);
  Expect(pointers.at(0).node == 5);
  Expect(pointers.at(0).kind == app::TextPointerKind::kPress);
  Expect(pointers.at(0).paragraph == 0);
  Expect(pointers.at(0).x == 21 && pointers.at(0).y == 5);
  Expect(pointers.at(1).kind == app::TextPointerKind::kRelease);
}

// Covers: file-tracking R39, R44: a disabled area gives the app no press.
void TestADisabledAreaGivesTheAppNoPress() {
  Rig rig;
  ShownArea(rig, "abc", false);
  Pointer(rig, solibre::display::protocol::worker::PointerKind::kPress, 31, 15);
  Expect(rig.Scene().TakeTextPointers().empty());
}

// Covers: file-tracking R45: after a change the toolkit made, the area draws
// its caret and scrolls the least that shows it.
void TestTheAreaScrollsTheLeastThatShowsTheCaretAfterAChange() {
  Rig rig;
  ShownArea(rig, "");
  ChangeText(rig, 0, 1, 0, 0, "\n\n\n\n\n\n", 6);
  (void)rig.Frame();
  const solibre::display::ResolvedNode &area = Resolved(rig, 5);
  Expect(!area.caret.Empty());
  Expect(area.caret.y >= 10);
  Expect(area.caret.y + area.caret.height <= 50);
}

// Covers: text-editor R10, file-tracking R40: a set puts the caret at the
// start of the text, where the toolkit's copy has it.
void TestASetPutsTheCaretAtTheStart() {
  Rig rig;
  ShownArea(rig, "abc");
  MoveCaret(rig, 3, 3);
  SetAreaTextOf(rig, "xyz");
  rig.Commit();
  (void)rig.Frame();
  Expect(Near(Resolved(rig, 5).caret.x, 10));
}

// Covers: file-tracking R45: the caret is where the toolkit last put it, and
// a commit of something else moves nothing.
void TestAnAreaKeepsTheCaretTheToolkitPutsThroughAnotherCommit() {
  Rig rig;
  ShownArea(rig, "abcd");
  MoveCaret(rig, 2, 2);
  (void)rig.Frame();
  Expect(Near(Resolved(rig, 5).caret.x, 30));
  rig.Box(7, 80, 60);
  rig.Commit();
  (void)rig.Frame();
  Expect(Near(Resolved(rig, 5).caret.x, 30));
}

// Covers: file-tracking R45: the app is told the shown size and the top
// shown paragraph when they change, and not otherwise.
void TestTheAppIsToldTheShownPartOfAnAreaWhenItChanges() {
  Rig rig;
  ShownArea(rig, "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12");
  const auto first = rig.Scene().TakeTextViewports();
  Expect(first.size() == 1);
  Expect(first.at(0).node == 5 && first.at(0).window == 1);
  Expect(first.at(0).width == 60 && first.at(0).height == 40);
  Expect(first.at(0).top_paragraph == 0 && first.at(0).top_y == 0);
  (void)rig.Frame();
  Expect(rig.Scene().TakeTextViewports().empty());
  Pointer(rig, solibre::display::protocol::worker::PointerKind::kMotion, 30,
          30);
  ScrollBy(rig, ScrollSourceKind::kWheel, 120);
  (void)rig.Frame(kNow + 400 * kMs);
  const auto scrolled = rig.Scene().TakeTextViewports();
  Expect(scrolled.size() == 1);
  Expect(scrolled.at(0).top_paragraph > 0 || scrolled.at(0).top_y > 0);
}

// Covers: file-tracking R40: the focus an area takes is told as a
// `text-focus` alone.
void TestAnAreasFocusIsTheTextInputsToHear() {
  Rig rig;
  ShownArea(rig, "abc");
  const auto focus = rig.Scene().TakeAreaFocus();
  Expect(!focus.empty());
  Expect(focus.back().node == 5 && focus.back().focused);
  Expect(rig.Scene().TakeFieldFocus().empty());
}

// Covers: text-editor R2, R4: a tall text scrolls by the wheel, and a disabled
// area still scrolls.
void TestATallTextScrollsByTheWheelEvenWhenTheAreaIsDisabled() {
  for (const bool enabled : {true, false}) {
    Rig rig;
    ShownArea(rig, "1\n2\n3\n4\n5\n6\n7\n8\n9\n10", enabled);
    Pointer(rig, solibre::display::protocol::worker::PointerKind::kMotion, 30,
            30);
    (void)rig.Frame();
    const double before = Resolved(rig, 5).area_lines.at(0).origin.y;
    ScrollBy(rig, ScrollSourceKind::kWheel, 120);
    (void)rig.Frame(kNow + 200 * kMs);
    Expect(Resolved(rig, 5).area_lines.at(0).origin.y < before);
    Expect(!Resolved(rig, 5).scroll_y.band.Empty());
  }
}

// Covers: toolkit-polish R2: a text area in a disabled box still scrolls by
// the wheel.
void TestATextAreaInADisabledBoxStillScrollsByTheWheel() {
  Rig rig;
  AddBoxNode(rig, 4, 0, 0, 0, 100, 80);
  AddArea(rig, true, "", 4);
  SetAreaTextOf(rig, "1\n2\n3\n4\n5\n6\n7\n8\n9\n10");
  SetBoxEnabled(rig, 4, false);
  (void)rig.Frame();
  const double before = Resolved(rig, 5).area_lines.at(0).origin.y;
  WheelOverAt(rig, 30, 30);
  Expect(Resolved(rig, 5).area_lines.at(0).origin.y < before);
}

// Covers: text-editor R45: as paragraphs are laid and an estimate is replaced
// by a measured height, the shown text moves only when the area scrolls.
void TestTheShownTextMovesOnlyWhenTheAreaScrolls() {
  Rig rig;
  AddArea(rig);
  std::string lines;
  for (int i = 0; i < 2000; ++i) {
    lines += "line " + std::to_string(i) + " of the text\n";
  }
  SetAreaTextOf(rig, lines);
  rig.Commit();
  (void)rig.Frame();
  Pointer(rig, solibre::display::protocol::worker::PointerKind::kMotion, 30,
          30);
  std::int64_t now = kNow;
  for (int notch = 0; notch < 30; ++notch) {
    ScrollBy(rig, ScrollSourceKind::kWheel, 120, false, now);
    now += 400 * kMs;
    (void)rig.Frame(now);
    const std::vector<solibre::display::AreaLineShown> before =
        Resolved(rig, 5).area_lines;
    now += 400 * kMs;
    (void)rig.Frame(now);
    const std::vector<solibre::display::AreaLineShown> after =
        Resolved(rig, 5).area_lines;
    Expect(!before.empty() && before.size() == after.size());
    for (std::size_t i = 0; i < before.size() && i < after.size(); ++i) {
      Expect(before.at(i).origin.y == after.at(i).origin.y);
    }
  }
}

// ----- Text areas where a unit is two pixels and the area has a padding.

using solibre::display::protocol::worker::PointerKind;

// `count` lines of one or two digits, as the numbers 1 to `count`.
std::string NumberedLines(int count) {
  std::string text;
  for (int number = 1; number <= count; ++number) {
    text += (number == 1 ? "" : "\n") + std::to_string(number);
  }
  return text;
}

// A window of 2 pixels a unit holding the area of NumberedLines(12), padded by
// 4 units: its text has 104 by 64 pixels, from (28, 28).
void ShownPaddedArea(Rig &rig) {
  ShownArea(rig, NumberedLines(12), true, "4");
  (void)rig.Frame();
}

// Covers: text-editor R2, R4: the lines are laid out in the box less its
// padding, in pixels, and placed from the padding's corner.
void TestAPaddedAreaAtAScaleOf2LaysItsLinesOutInPixels() {
  Rig rig(2);
  ShownArea(rig, "abcdefghijk", true, "4");
  (void)rig.Frame();
  const auto &lines = Resolved(rig, 5).area_lines;
  // Ten letters of 10 pixels fit in 104, so the eleventh wraps.
  Expect(lines.size() == 2);
  Expect(lines.at(0).origin.x == 28 && lines.at(0).origin.y == 28);
  Expect(lines.at(1).origin.y == 44);
}

// Covers: text-editor R2: the lines shown fill the box less its padding.
void TestTheLinesShownFillTheHeightLessThePaddingInPixels() {
  Rig rig(2);
  ShownPaddedArea(rig);
  Expect(Resolved(rig, 5).area_lines.size() == 4);
}

// Covers: text-editor R2, R7: the text scrolls until its last line is at the
// bottom of the box less its padding.
void TestTheTextScrollsToItsEndAtTheBottomOfTheBoxLessItsPadding() {
  Rig rig(2);
  ShownPaddedArea(rig);
  Pointer(rig, PointerKind::kMotion, 31, 18);
  std::int64_t now = kNow;
  for (int notch = 0; notch < 8; ++notch) {
    ScrollBy(rig, ScrollSourceKind::kWheel, 120, false, now);
    now += 400 * kMs;
    (void)rig.Frame(now);
  }
  const auto &lines = Resolved(rig, 5).area_lines;
  Expect(!lines.empty());
  Expect(Near(lines.back().origin.y, 28 + 64 - 16));
}

// Covers: text-editor R6: a press finds the boundary under it from the area's
// corner, in pixels.
void TestAPressFindsTheBoundaryUnderItFromThePaddedCorner() {
  Rig rig(2);
  ShownArea(rig, "abcdefghijk", true, "4");
  (void)rig.Frame();
  // The pointer is in units: 31 are 62 pixels, 34 right of the text's left
  // edge, which is 3 letters.
  (void)rig.Scene().TakeTextPointers();
  Pointer(rig, PointerKind::kPress, 31, 15);
  Pointer(rig, PointerKind::kRelease, 31, 15);
  const auto pointers = rig.Scene().TakeTextPointers();
  Expect(pointers.size() == 2);
  Expect(pointers.at(0).paragraph == 0);
  Expect(pointers.at(0).x == 34 && pointers.at(0).y == 2);
}

// Covers: text-editor R6: a press finds the line under it from where the area
// is scrolled to, in pixels.
void TestAPressFindsTheLineUnderItFromTheScrolledOffset() {
  Rig rig(2);
  ShownPaddedArea(rig);
  Pointer(rig, PointerKind::kMotion, 31, 18);
  ScrollBy(rig, ScrollSourceKind::kWheel, 120);
  const std::int64_t later = kNow + 400 * kMs;
  (void)rig.Frame(later);
  // A notch is 48 units, 96 pixels, 6 lines: the press is on the 7th.
  (void)rig.Scene().TakeTextPointers();
  Pointer(rig, PointerKind::kPress, 15, 18, later);
  Pointer(rig, PointerKind::kRelease, 15, 18, later);
  const auto pointers = rig.Scene().TakeTextPointers();
  Expect(pointers.size() == 2);
  Expect(pointers.at(0).paragraph == 12);
  // Within the line, the part of the scroll that is no whole line.
  Expect(pointers.at(0).y >= 0 && pointers.at(0).y < 16);
}

// Covers: file-tracking R45: after a change the area scrolls the least that
// shows the caret's line, in pixels.
void TestTheCaretIsRevealedAtAScaleOf2WithAPadding() {
  Rig rig(2);
  ShownArea(rig, "", true, "4");
  ChangeText(rig, 0, 1, 0, 0, "\n\n\n\n\n\n", 6);
  (void)rig.Frame();
  Expect(Near(Resolved(rig, 5).caret.y, 28 + 64 - 16));
}

// ----- Text areas: what keeps them, what moves them and what wants a frame.

// Covers: text-editor R28: a focused area's caret blinks, and only a change of
// its phase wants a frame.
void TestAnAreasCaretBlinksAndOnlyAChangeWantsAFrame() {
  Rig rig;
  ShownArea(rig, "abc");
  Expect(!Resolved(rig, 5).caret.Empty());
  Expect(!rig.Scene().WantsFrame(kNow + 100 * kMs));
  Expect(rig.Scene().WantsFrame(kNow + 500 * kMs));
  (void)rig.Frame(kNow + 500 * kMs);
  Expect(Resolved(rig, 5).caret.Empty());
  Expect(!rig.Scene().WantsFrame(kNow + 900 * kMs));
}

// Covers: text-editor R10: text the app sets scrolls the area to the top.
void TestTextTheAppSetsScrollsTheAreaToTheTop() {
  Rig rig;
  ShownArea(rig, NumberedLines(12));
  Pointer(rig, PointerKind::kMotion, 30, 30);
  ScrollBy(rig, ScrollSourceKind::kWheel, 120);
  (void)rig.Frame(kNow + 400 * kMs);
  Expect(Resolved(rig, 5).area_lines.at(0).origin.y < 10);
  // Unfocused, so no caret brings the text to the top.
  rig.Scene().OnFocus(false, kNow + 450 * kMs);
  SetAreaTextOf(rig, NumberedLines(12) + "\n13", 0);
  rig.Commit(kNow + 500 * kMs);
  (void)rig.Frame(kNow + 500 * kMs);
  Expect(Near(Resolved(rig, 5).area_lines.at(0).origin.y, 10));
}

// Covers: file-tracking R45: while a press is held below the shown lines the
// area scrolls a line every 50 ms and the app is told a drag to the line the
// scroll made the last shown.
void TestAPressHeldBelowTheAreaScrollsItAndGivesTheAppADragToTheLastLine() {
  Rig rig;
  ShownArea(rig, NumberedLines(12));
  Pointer(rig, PointerKind::kPress, 31, 15);
  Pointer(rig, PointerKind::kMotion, 31, 70);
  (void)rig.Scene().TakeTextPointers();
  // Not due until 50 ms on.
  rig.Scene().OnTime(kNow + 49 * kMs);
  Expect(Resolved(rig, 5).area_lines.size() == 3);
  Expect(rig.Scene().TakeTextPointers().empty());
  // One line down: the drag reaches the fourth line, as it is the last shown.
  rig.Scene().OnTime(kNow + 50 * kMs);
  (void)rig.Frame(kNow + 50 * kMs);
  const auto pointers = rig.Scene().TakeTextPointers();
  Expect(pointers.size() == 1);
  Expect(pointers.at(0).kind == app::TextPointerKind::kDrag);
  Expect(pointers.at(0).paragraph == 6);
}

// Covers: file-tracking R46: a finger moves a text area's text at once, the
// worker's alone.
void TestAFingerScrollsATextArea() {
  Rig rig;
  ShownArea(rig, NumberedLines(30));
  Pointer(rig, PointerKind::kMotion, 30, 30);
  (void)rig.Frame();
  const double before = Resolved(rig, 5).area_lines.at(0).origin.y;
  for (int i = 0; i < 5; ++i) {
    ScrollBy(rig, ScrollSourceKind::kFinger, 6 * 256, false,
             kNow + (10 + 20 * i) * kMs);
  }
  (void)rig.Frame(kNow + 90 * kMs);
  Expect(Resolved(rig, 5).area_lines.at(0).origin.y < before - 10);
}

// Covers: file-tracking R46: a text area's scroll bar drags its text, the
// worker's alone.
void TestATextAreasScrollBarDragsItsText() {
  Rig rig;
  ShownArea(rig, NumberedLines(30));
  Pointer(rig, PointerKind::kMotion, 67, 12);
  (void)rig.Frame();
  const double before = Resolved(rig, 5).area_lines.at(0).origin.y;
  Pointer(rig, PointerKind::kPress, 67, 12);
  Pointer(rig, PointerKind::kMotion, 67, 30);
  (void)rig.Frame(kNow + kMs);
  Expect(Resolved(rig, 5).area_lines.at(0).origin.y < before);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAWheelAcrossMovesATwoWayViewsContentAcross();
  TestAFingerMovesAndGlidesBothAxesOfATwoWayView();
  TestAViewThatCannotMoveAcrossPassesTheWheelOutside();
  TestAViewSetBackToVerticalReturnsToOffsetZeroAcross();
  TestShiftTurnsAWheelOnATwoWayViewAcross();
  TestAViewThatKeepsItsCenterKeepsItThroughAZoomAndBack();
  TestAViewThatDoesNotKeepItsCenterKeepsItsOffsetThroughAZoom();
  TestAContentSmallerThanTheViewKeepsItsMiddle();
  TestAViewResizedWithItsContentMovesTheCenterToItsNewCenter();
  TestAScrollToWithTheZoomWinsOverTheCenter();
  TestAVerticalViewKeepsItsCenter();
  TestAWindowResizeAloneLeavesAKeptViewsOffset();
  TestACommitAndAResizeBeforeOneFrameKeepTheCenter();
  TestShiftWheelGoesToTheInnermostTwoWayView();
  TestShiftWheelNeverScrollsDownUnderATwoWayView();
  TestShiftWheelWithNoTwoWayViewScrollsDown();
  TestShiftLeavesAFingerAndAWheelAcrossAsTheyAre();
  TestThePointerOnOneBarOfATwoWayViewShowsOnlyThatBar();
  TestTheThumbAcrossHasItsOwnHoverColor();
  TestDraggingTheThumbAlongTheBottomScrollsAcross();
  TestAPressInTheCornerScrollsNothing();
  TestAScrollToANodeInATwoWayViewBringsItsCornerToTheViews();
  TestAFocusMoveScrollsATwoWayViewOnBothAxes();
  TestABoxsPressesAndKeysChangeNothingUntilTheAppDoes();
  TestACommitThatTakesThePressedBoxAwayCancelsThePress();
  TestABoxMadeAgainUnderItsIdEndsTheOldPress();
  TestAFingerScrollsATextArea();
  TestATextAreasScrollBarDragsItsText();
  TestAFocusedFieldInABoxDisabledLaterLosesTheFocusAndTellsTheApp();
  TestAFieldInADisabledBoxTakesNeitherTheFirstFocusNorTab();
  TestARegionInADisabledBoxTakesNoPress();
  TestAListInADisabledBoxStillScrollsByTheWheel();
  TestATextAreaInADisabledBoxStillScrollsByTheWheel();
  TestAScrollBarInADisabledBoxStillDrags();
  TestAButtonInADisabledBoxStillShowsItsTooltip();
  TestAControlWithItsRingOffStillTakesTheFocusByTab();
  TestAFieldWithItsRingOffStillTakesTheFocusByClick();
  TestAHiddenBoxAndItsContentAreNotShown();
  TestAFocusedFieldInAHiddenBoxLosesTheFocusAndTellsTheApp();
  TestAHiddenButtonTakesNoPress();
  TestAFieldInAHiddenBoxKeepsItsTextAndCaret();
  TestDraggingTheThumbAtAScaleOf2MovesTheListByTheSameShare();
  TestAnAreasCaretBlinksAndOnlyAChangeWantsAFrame();
  TestTextTheAppSetsScrollsTheAreaToTheTop();
  TestAPressHeldBelowTheAreaScrollsItAndGivesTheAppADragToTheLastLine();
  TestAPaddedAreaAtAScaleOf2LaysItsLinesOutInPixels();
  TestTheLinesShownFillTheHeightLessThePaddingInPixels();
  TestTheTextScrollsToItsEndAtTheBottomOfTheBoxLessItsPadding();
  TestAPressFindsTheBoundaryUnderItFromThePaddedCorner();
  TestAPressFindsTheLineUnderItFromTheScrolledOffset();
  TestTheCaretIsRevealedAtAScaleOf2WithAPadding();
  TestTheShownTextMovesOnlyWhenTheAreaScrolls();
  TestTextTypedInAFocusedAreaIsTheAppsToHandle();
  TestTheShownLinesAreTheParagraphsOfTheText();
  TestAPressIsGivenToTheAppAsAPointInAParagraph();
  TestADisabledAreaGivesTheAppNoPress();
  TestTheAreaScrollsTheLeastThatShowsTheCaretAfterAChange();
  TestASetPutsTheCaretAtTheStart();
  TestAnAreaKeepsTheCaretTheToolkitPutsThroughAnotherCommit();
  TestTheAppIsToldTheShownPartOfAnAreaWhenItChanges();
  TestAnAreasFocusIsTheTextInputsToHear();
  TestATallTextScrollsByTheWheelEvenWhenTheAreaIsDisabled();
  TestANewSceneWantsItsFirstFrameWhichDamagesTheWholeBuffer();
  TestANewFrameIsWantedByACommitAndDamagesWhatItChanged();
  TestACommitThatChangesNothingDamagesNothing();
  TestAVariantWantsAFrameAndDamagesTheWholeBuffer();
  TestAResizeLaysTheTreeOutAgainInTheNewContentBox();
  TestATreeIsLaidOutAgainWhenTheThemeChangesItsTokens();
  TestARestyledSceneWantsAFrameAndShowsTheNewLayoutersTexts();
  TestTheSceneDrawsOnlyWhatMeetsTheRegionItIsGiven();
  TestTheLastFrameIsTheOneTheSceneShows();
  TestAPointerEventAgainstTheShownFrameGivesTheAppItsRegionEvents();
  TestAListOfAThousandTextRowsShapesOnlyTheRowsItShows();
  TestADepthSixteenNestOfAutoRowsShapesEachTextOncePerPassThroughAResize();
  TestAKilobyteWordWrappedThroughAResizeIsShapedInConstantCalls();
  TestASceneWithAnAnimationWantsAFrameUntilItsEndIsShown();
  TestAPercentageOffsetAnimationFollowsAResizeWithNoCommit();
  TestTheProgressBarEndsEachRunOnTheTracksRightEdgeAtBothSizes();
  TestAListThatHoldsNoRowsWantsTheRowsAroundTheOnesItShows();
  TestTheSameRangeIsNotWantedAgainWhateverTheAppDoes();
  TestACommitThatRemovesARowOrChangesTheRowsMakesTheRangeDueAgain();
  TestATallerListWantsMoreRows();
  TestARemovedListTakesWhatItWasAskedWithIt();
  TestAListThatHoldsEveryRowItWantsAsksForNone();
  TestAWheelScrollOverAListMovesItsRowsEasedAndWantsAFrame();
  TestAScrollEventOverNoScrollOrListDoesNothing();
  TestTheInnermostScrollThatCanMoveThatWayTakesTheEvent();
  TestAScrollWithNoRoomPassesTheEventToTheOneOutside();
  TestAFingerMovesTheListAtOnceAndItsLiftGlidesUntilAPressStopsIt();
  TestAPressOutsideTheListLeavesItsGlideGoing();
  TestAFingerGestureStaysWithTheScrollItBeganOnAndItsLiftEndsIt();
  TestTheRowsAListWantsFollowItsOffset();
  TestAScrollToARowBelowBringsItsBottomToTheListsBottom();
  TestAScrollToAShownRowStaysAndOneAboveBringsItsTopToTheListsTop();
  TestAScrollToARowHigherThanTheListBringsItsTopToTheListsTop();
  TestAScrollToARowPastTheCountDoesNothing();
  TestScrollingAfterAScrollToARowMovesTheListAsBefore();
  TestTheTooltipShowsAfterThePointerRestsFiveHundredMilliseconds();
  TestTheTooltipIsPaddedAroundItsText();
  TestTheTooltipGoesOnLeavingAPressAndAKey();
  TestMovingToAnotherWidgetShowsItsTooltipAtOnce();
  TestTheTooltipGoesWhenItsWidgetIsHidden();
  TestABesideTooltipSitsAfterTheOtherNodesTrailingEdge();
  TestAScrollToANodeBringsItsTopToTheScrollsTop();
  TestAScrollToANodeNearTheEndStopsWhereTheContentEnds();
  TestAScrollToAGoneNodeMovesNothing();
  TestAWheelOverAScrollThatCannotMoveScrollsTheOneAroundIt();
  TestTheFocusMovingIntoAHiddenFieldScrollsTheLeastThatShowsIt();
  TestTheFocusMovingIntoAFieldInNestedScrollsScrollsEachOfThem();
  TestTheIndicatorShowsWhileTheListMovesAndFadesAfterEightHundredMilliseconds();
  TestARemovedListTakesItsScrollerAndItsDeadlinesWithIt();
  TestAScrollOrAPressOverAListRemovedSinceTheShownFrameDoesNothing();
  TestAListThatLosesRowsHoldsItsOffsetWithinTheContent();
  TestDraggingTheThumbMovesTheListAtOnceByTheThumbsShare();
  TestTheBarShowsWhileThePointerIsOverItWithTheStatesColoursAndThenFades();
  TestTheBarHasNoRowOrNodeHoverUnderItsBandAndAShownBarReplacesTheIndicator();
  TestAPressInTheTrackPagesAndHeldPagesAgainUntilTheThumbCoversThePointer();
  TestTheThumbOverThePressedPointerEndsTheRepeat();
  TestAListRemovedDuringADragEndsItAndItsDeadlines();
  TestAFocusRequestMovesTheFocusAndTellsOfTheFields();
  TestAFocusRequestWaitsForTheWindowsKeyboardFocus();
  TestAFocusRequestOfTheCommitThatMadeTheFieldIsTakenInTheFirstFrame();
  TestACommitThatDisablesOrRemovesTheFocusedFieldTellsOnlyOfTheFirst();
  TestTabFocusesTheFirstControlAndOnlyAFocusedWindowShowsItsRing();
  TestAFocusedControlThatIsRemovedLeavesNoFocusUntilTab();
  TestTabToAControlRemovedSinceTheShownFrameDoesNothing();
  TestADisabledFocusedButtonLosesTheFocus();
  TestSpaceOnAFocusedButtonGivesTheAppItsRegionEventsAndIsTaken();
  TestAClickOrSpaceOnASwitchGivesTheOwnerAFlipAndNoRegionEvent();
  TestADisabledSwitchGivesNoFlipAndEnterIsNotTaken();
  TestASwitchsKnobAndTrackMoveOverTheStateTimeWhenOnChanges();
  TestAFlipDamagesTheSwitchAndMovesItsKnob();
  TestEnterOnAFocusedFieldIsNotTakenAndSubmitsNothing();
  TestAHoverOrAPressWantsAFrameAndMovesTheButtonsFillOverTheStateTime();
  TestTypingInTheFocusedFieldIsNotTakenAndChangesNothing();
  TestTheCaretIsAtTheEndOfTheTextAndFollowsTheToolkit();
  TestATextWithTheCaretTheFrameShowedKeepsThatCaret();
  TestAFieldSetBeforeItsFocusShowsTheToolkitsCaret();
  TestASelectionTheToolkitSendsIsShown();
  TestAPressAndADragOnAFieldAreTextPointersAndMoveNoCaret();
  TestAFieldThatIsRemovedLosesItsEditorAndStartsAtTheEndAgain();
  TestTheTextScrollsSoTheCaretStaysInsideTheBox();
  TestTheFocusedFieldsCaretBlinksAndOnlyAChangeWantsAFrame();
  TestAWindowWithoutKeyboardFocusShowsNoCaretAndHasNoDeadline();
  TestAFieldThatTakesTheFocusByTabStartsShown();
  TestTheCaretIsShownForGoodTenSecondsAfterTheLastKey();
  TestTextTheAppSetsThatDiffersPutsTheCaretAtItsEndAndClearsTheSelection();
  TestACommitThatKeepsTheFieldsTextKeepsItsCaret();
  TestTheCursorIsTheTextShapeOverAFieldAndTheArrowElsewhere();
  TestTheShapeFollowsAFieldThatIsDisabledAndIsGivenAgainAfterAReconnect();
  TestHoveredGivesALeaveThenAnEnterAsThePointerCrossesTwoButtons();
  TestHoveredIsOnlyForButtonsThatAskedAndEndsWithTheButton();
  TestABoxThatReportsSizeIsToldItOnceAndAgainOnlyWhenItChanges();
  TestABoxThatAsksInTheFirstCommitIsToldItsSizeOnce();
  return check_status();
}
