// Covers: toolkit-demo R11, R46, R8, R20, R22, R23, R24, R25, R26, R28, R29,
// R30, R31, R32, R33, R34, R35, R43, R46, R50
//
// One window's live model: it lays its committed tree out and resolves it
// into the frame that is drawn, only when its tree, its size, its variant or
// its theme changed; its damage is the difference from the frame before, and
// a window with nothing changed wants no frame.
#include "core/window_scene.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <string>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "core/frame.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "core/text_layout.h"
#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rule_unicode.h"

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
using solibre::display::WindowScene;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::RuleUnicode;
using solibre::display::testing::SampleTheme;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;

constexpr std::int64_t kNow = 1000;
constexpr std::int64_t kMs = 1000;

// Window 1 of 100 by 80 and the scene over its committed tree.
class Rig {
 public:
  Rig()
      : trees_(1),
        layouter_(shaper_, unicode_, 1),
        theme_(SampleTheme()),
        styling_{&theme_, &layouter_} {
    Expect(trees_.Apply(app::CreateWindow{1, "t", 100, 80, 64, 64, false})
               .has_value());
    (void)trees_.Commit();
    scene_ = std::make_unique<WindowScene>(1, trees_.Committed(1)->tree);
  }

  // A box at (x, y) of 10 by 10, or a change to it.
  void Box(std::uint32_t node, int x, int y, const std::string &padding = "") {
    if (node != 0 && !added_.contains(node)) {
      Expect(trees_.Apply(app::NodeAdd{1, node, 0, app::NodeKind::kBox, 0, 0})
                 .has_value());
      added_.insert(node);
    }
    app::SetBox box;
    box.window = 1;
    box.node = node;
    box.item.x = x;
    box.item.y = y;
    box.item.width = 10;
    box.item.height = 10;
    box.container.fill = "card.fill";
    box.container.padding_left = padding;
    Expect(trees_.Apply(box).has_value());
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
  void Button(std::uint32_t node, int x, int y, bool enabled = true) {
    if (!added_.contains(node)) {
      Expect(
          trees_.Apply(app::NodeAdd{1, node, 0, app::NodeKind::kButton, 0, 0})
              .has_value());
      added_.insert(node);
    }
    app::SetButton button;
    button.window = 1;
    button.node = node;
    button.item.x = x;
    button.item.y = y;
    button.item.width = 30;
    button.item.height = 20;
    button.container.fill = "button.fill";
    button.enabled = enabled;
    Expect(trees_.Apply(button).has_value());
  }

  // A field of `width` by 20 at (x, y) that holds `text` and takes ten code
  // points.
  void Field(std::uint32_t node, int x, int y, const std::string &text = "",
             int width = 30, std::uint32_t seen = 0) {
    if (!added_.contains(node)) {
      Expect(trees_.Apply(app::NodeAdd{1, node, 0, app::NodeKind::kField, 0, 0})
                 .has_value());
      added_.insert(node);
    }
    app::SetField field;
    field.window = 1;
    field.node = node;
    field.item.x = x;
    field.item.y = y;
    field.item.width = width;
    field.item.height = 20;
    field.text = text;
    field.seen = seen;
    field.max_length = 10;
    field.enabled = true;
    Expect(trees_.Apply(field).has_value());
  }

  // From now on the hover fill is far from the plain one, so that part of the
  // way is a colour of its own.
  void RecolourHover() {
    theme_.light["c9"] = solibre::display::Colour{200, 100, 50, 255};
  }

  void Remove(std::uint32_t node) {
    Expect(trees_.Apply(app::NodeRemove{1, node}).has_value());
    added_.erase(node);
  }

  [[nodiscard]] SceneTrees &Trees() { return trees_; }
  [[nodiscard]] std::size_t RunCount() const {
    return shaper_.RunCalls().size();
  }

  [[nodiscard]] WindowScene &Scene() { return *scene_; }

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
  Expect(damage.Covers(PixelRect{0, 0, 100, 80}));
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
  Expect(damage.Covers(PixelRect{10, 10, 10, 10}));
  Expect(damage.Covers(PixelRect{30, 10, 10, 10}));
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
  Expect(rig.Frame().Covers(PixelRect{0, 0, 100, 80}));
  // The same variant again changes nothing.
  rig.Scene().SetVariant(Variant::kDark);
  Expect(!rig.Scene().WantsFrame(kNow));
}

void TestAResizeLaysTheTreeOutAgainInTheNewContentBox() {
  Rig rig;
  rig.Box(0, 0, 0);
  (void)rig.Frame();
  rig.Scene().Resize(SizeD{200, 160});
  Expect(rig.Scene().WantsFrame(kNow));
  const Region damage = rig.Frame();
  Expect(damage.Covers(PixelRect{0, 0, 200, 160}));
  Expect(BoxOf(rig, 0).width == 200);
  Expect(rig.Scene().Shown().content == (PixelRect{0, 0, 200, 160}));
}

void TestATreeIsLaidOutAgainWhenTheThemeChangesItsTokens() {
  Rig rig;
  rig.Box(5, 10, 10, "card.padding");
  Expect(rig.Trees()
             .Apply(app::NodeAdd{1, 6, 5, app::NodeKind::kRegion, 0, 0})
             .has_value());
  Expect(rig.Trees().Apply(app::SetRegion{1, 6, {}}).has_value());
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
  rig.Scene().Draw(whole, Region(PixelRect{0, 0, 100, 80}));
  Expect(whole.size() == 3);
  DrawList part;
  rig.Scene().Draw(part, Region(PixelRect{0, 0, 20, 20}));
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
             .Apply(app::Animate{1, node, app::Property::kOpacity, "0", "100",
                                 "100", app::Easing::kLinear, 1, false})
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
  Expect(last.Covers(PixelRect{10, 10, 10, 10}));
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
             .Apply(app::Animate{1, 5, app::Property::kOffset, "0% 0", "50% 0",
                                 "1000", app::Easing::kLinear, 1, false})
             .has_value());
  rig.Commit(kNow);
  (void)rig.Frame(kNow + 500 * kMs);
  // Halfway to 50% of 100.
  Expect(rig.Scene().Shown().nodes.at(1).box.x == 25);
  rig.Scene().Resize(SizeD{200, 80});
  (void)rig.Frame(kNow + 500 * kMs);
  Expect(rig.Scene().Shown().nodes.at(1).box.x == 50);
}

// `ProgressBar`: a row that stretches, holding a bar of grow 3 and a gap of
// grow 7, the bar's offset animated from 0% to 70% and back for ever.
void ExpectTheBarEndsEachRunOnTheTracksRightEdge(int width) {
  Rig rig;
  rig.Box(0, 0, 0);
  rig.Scene().Resize(SizeD{static_cast<double>(width), 80});
  app::SetBox track;
  track.window = 1;
  track.node = 0;
  track.direction = app::Direction::kRow;
  track.align = app::Align::kStretch;
  Expect(rig.Trees().Apply(track).has_value());
  for (std::uint32_t node = 1; node <= 2; ++node) {
    Expect(rig.Trees()
               .Apply(app::NodeAdd{1, node, 0, app::NodeKind::kBox, 0, 0})
               .has_value());
    app::SetBox part;
    part.window = 1;
    part.node = node;
    part.item.width = 0;
    part.item.grow = node == 1 ? 3 : 7;
    Expect(rig.Trees().Apply(part).has_value());
  }
  Expect(rig.Trees()
             .Apply(app::Animate{1, 1, app::Property::kOffset, "0% 0", "70% 0",
                                 "1200", app::Easing::kEaseInOut, 0, true})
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
  Expect(rig.Trees()
             .Apply(app::NodeAdd{1, 5, 0, app::NodeKind::kRegion, 0, 0})
             .has_value());
  app::SetRegion region;
  region.window = 1;
  region.node = 5;
  region.item.x = 10;
  region.item.y = 10;
  region.item.width = 20;
  region.item.height = 20;
  Expect(rig.Trees().Apply(region).has_value());
  rig.Commit();
  (void)rig.Frame();
  const solibre::display::protocol::worker::Pointer press{
      1, solibre::display::protocol::worker::PointerKind::kPress,
      solibre::display::protocol::worker::Button::kLeft, 15 * 256, 15 * 256};
  rig.Scene().OnPointer(press, kNow);
  const auto events = rig.Scene().TakeEvents();
  Expect(events.size() == 1 && events.at(0).region == 5 &&
         events.at(0).window == 1);
  Expect(rig.Scene().TakeEvents().empty());
  Expect(!rig.Scene().WantsFrame(kNow));
  rig.Scene().OnPointer(
      {1, solibre::display::protocol::worker::PointerKind::kMotion,
       solibre::display::protocol::worker::Button::kNone, 15 * 256, 15 * 256},
      kNow);
  Expect(rig.Scene().WantsFrame(kNow));
}

// Covers: toolkit-demo R69: the worst-case scenes through the scene and a
// resize do work linear in what they hold, counted in shaped runs.
void TestAListOfAThousandTextRowsShapesOnlyTheRowsItShows() {
  Rig rig;
  Expect(rig.Trees()
             .Apply(app::NodeAdd{1, 1, 0, app::NodeKind::kList, 0, 0})
             .has_value());
  app::SetList list;
  list.window = 1;
  list.node = 1;
  list.item.width = 100;
  list.item.height = 60;
  list.rows = 1000;
  list.row_height = 20;
  Expect(rig.Trees().Apply(list).has_value());
  for (std::uint32_t row = 0; row < 1000; ++row) {
    Expect(
        rig.Trees()
            .Apply(app::NodeAdd{1, 10 + row, 1, app::NodeKind::kText, row, 0})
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
  rig.Scene().Resize(SizeD{200, 100});
  (void)rig.Frame();
  Expect(rig.RunCount() - first <= 6);
}

void TestADepthSixteenNestOfAutoRowsShapesEachTextOncePerPassThroughAResize() {
  Rig rig;
  std::uint32_t parent = 0;
  std::uint32_t node = 1;
  for (int level = 0; level < 16; ++level) {
    Expect(rig.Trees()
               .Apply(app::NodeAdd{1, node, parent, app::NodeKind::kBox, 0, 0})
               .has_value());
    app::SetBox box;
    box.window = 1;
    box.node = node;
    box.direction = app::Direction::kRow;
    Expect(rig.Trees().Apply(box).has_value());
    Expect(
        rig.Trees()
            .Apply(app::NodeAdd{1, node + 1, node, app::NodeKind::kText, 0, 0})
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
  rig.Scene().Resize(SizeD{300, 100});
  (void)rig.Frame();
  // A resize shows texts that were out of the box, each shaped once more at
  // the width it is drawn at, and shapes no text twice.
  Expect(rig.RunCount() - first <= 16);
}

void TestAKilobyteWordWrappedThroughAResizeIsShapedInConstantCalls() {
  Rig rig;
  Expect(rig.Trees()
             .Apply(app::NodeAdd{1, 1, 0, app::NodeKind::kText, 0, 0})
             .has_value());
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
  Expect(rig.Trees()
             .Apply(app::NodeAdd{1, 1, 0, app::NodeKind::kList, 0, 0})
             .has_value());
  app::SetList list;
  list.window = 1;
  list.node = 1;
  list.item.width = 100;
  list.item.height = 60;
  list.rows = rows;
  list.row_height = 20;
  Expect(rig.Trees().Apply(list).has_value());
}

// The rows 0 to `last`, held by the list as texts with ids from 10.
void AddRows(Rig &rig, std::uint32_t last) {
  for (std::uint32_t row = 0; row <= last; ++row) {
    Expect(
        rig.Trees()
            .Apply(app::NodeAdd{1, 10 + row, 1, app::NodeKind::kText, row, 0})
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
  rig.Scene().Resize(SizeD{200, 100});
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
  Expect(rig.Trees().Apply(app::NodeRemove{1, 12}).has_value());
  rig.Commit();
  (void)rig.Frame();
  const auto removed = rig.Scene().TakeRowsWanted();
  Expect(removed.size() == 1 && removed.at(0).first == 0 &&
         removed.at(0).last == 5);
  // The row is still missing, and the same range is not sent again until the
  // rows change.
  (void)rig.Frame();
  Expect(rig.Scene().TakeRowsWanted().empty());
  app::SetList list;
  list.window = 1;
  list.node = 1;
  list.item.width = 100;
  list.item.height = 60;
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
  app::SetList list;
  list.window = 1;
  list.node = 1;
  list.item.width = 100;
  list.item.height = 80;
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
  Expect(rig.Trees().Apply(app::NodeRemove{1, 1}).has_value());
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
constexpr std::uint32_t kReturn = 0xff0d;

bool Key(Rig &rig, std::uint32_t keysym, bool pressed = true,
         std::int64_t now = kNow) {
  return rig.Scene().OnKey(
      solibre::display::protocol::worker::Key{1, keysym, "", pressed}, now);
}

void Pointer(Rig &rig, solibre::display::protocol::worker::PointerKind kind,
             int x, int y, std::int64_t now = kNow) {
  rig.Scene().OnPointer(
      {1, kind, solibre::display::protocol::worker::Button::kLeft, x * 256,
       y * 256},
      now);
}

void TestTabFocusesTheFirstControlAndOnlyAFocusedWindowShowsItsRing() {
  Rig rig;
  rig.Button(5, 10, 10);
  rig.Field(6, 50, 10);
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().OnFocus(true, kNow);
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

void TestAFocusedControlThatIsRemovedLeavesNoFocusUntilTab() {
  Rig rig;
  rig.Button(5, 10, 10);
  rig.Button(7, 50, 10);
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().OnFocus(true, kNow);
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

void TestADisabledFocusedButtonLosesTheFocus() {
  Rig rig;
  rig.Button(5, 10, 10);
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().OnFocus(true, kNow);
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
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().OnFocus(true, kNow);
  Expect(Key(rig, kTab));
  Expect(Key(rig, kSpace));
  Expect(rig.Scene().TakeEvents().size() == 1);
  Expect(Key(rig, kSpace, false));
  Expect(rig.Scene().TakeEvents().size() == 2);
  Expect(!Key(rig, 0xffbe));
}

void TestEnterOnAFocusedFieldIsSubmittedAndTaken() {
  Rig rig;
  rig.Field(6, 50, 10);
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().OnFocus(true, kNow);
  Expect(Key(rig, kReturn));
  const auto submitted = rig.Scene().TakeSubmitted();
  Expect(submitted.size() == 1);
  Expect(submitted.at(0).node == 6);
  Expect(rig.Scene().TakeSubmitted().empty());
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
constexpr std::uint32_t kControlLeft = 0xffe3;
constexpr std::uint32_t kLowerA = 0x61;

bool Type(Rig &rig, std::uint32_t keysym, const std::string &text,
          std::int64_t now = kNow) {
  return rig.Scene().OnKey(
      solibre::display::protocol::worker::Key{1, keysym, text, true}, now);
}

// A window whose field 6, "hello" in a box of 100, is focused, and the frame
// shown.
void FocusedField(Rig &rig) {
  rig.Field(6, 10, 10, "hello", 100);
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().OnFocus(true, kNow);
  (void)rig.Frame();
}

void TestTypingInTheFocusedFieldGivesItsNewTextAndTakesTheKey() {
  Rig rig;
  FocusedField(rig);
  Expect(Type(rig, kLowerA, "x"));
  const auto changes = rig.Scene().TakeChanges();
  Expect(changes.size() == 1);
  Expect(changes.at(0).node == 6);
  Expect(changes.at(0).text == "hellox");
  Expect(rig.Scene().TakeChanges().empty());
}

void TestTextRefusedForItsLengthChangesNothingButIsStillTaken() {
  Rig rig;
  rig.Field(6, 10, 10, "abcdefghij", 100);
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().OnFocus(true, kNow);
  Expect(Type(rig, kLowerA, "x"));
  Expect(rig.Scene().TakeChanges().empty());
}

void TestTheCaretIsAtTheEndOfTheTextAndFollowsTheArrowKeys() {
  Rig rig;
  FocusedField(rig);
  // Five letters of 10 pixels from the box's left, 10.
  Expect(Resolved(rig, 6).caret.x == 60);
  Expect(Type(rig, kLeft, ""));
  Expect(rig.Scene().WantsFrame(kNow));
  (void)rig.Frame();
  Expect(Resolved(rig, 6).caret.x == 50);
  Expect(rig.Scene().TakeChanges().empty());
}

void TestShiftAndControlAndSelectAllMakeASelectionTheFrameShows() {
  Rig rig;
  FocusedField(rig);
  Expect(Resolved(rig, 6).selection.empty());
  (void)rig.Scene().OnKey(
      solibre::display::protocol::worker::Key{1, kControlLeft, "", true}, kNow);
  Expect(Type(rig, kLowerA, "\x01"));
  (void)rig.Frame();
  Expect(Resolved(rig, 6).selection.size() == 1);
  Expect(Resolved(rig, 6).selection.at(0).x == 10);
  Expect(Resolved(rig, 6).selection.at(0).width == 50);
}

void TestAPressPutsTheCaretWhereItIsAndADragSelects() {
  Rig rig;
  FocusedField(rig);
  using Kind = solibre::display::protocol::worker::PointerKind;
  Pointer(rig, Kind::kPress, 31, 20);
  (void)rig.Frame();
  // The nearest boundary to x 31 is the one 30 from the field's left.
  Expect(Resolved(rig, 6).caret.x == 30);
  Pointer(rig, Kind::kMotion, 52, 20);
  (void)rig.Frame();
  Expect(Resolved(rig, 6).selection.size() == 1);
  Expect(Resolved(rig, 6).selection.at(0).x == 30);
  Expect(Resolved(rig, 6).selection.at(0).width == 20);
  Pointer(rig, Kind::kRelease, 52, 20);
}

void TestASecondQuickPressSelectsTheWordUnderIt() {
  Rig rig;
  FocusedField(rig);
  using Kind = solibre::display::protocol::worker::PointerKind;
  Pointer(rig, Kind::kPress, 31, 20, kNow);
  Pointer(rig, Kind::kRelease, 31, 20, kNow);
  Pointer(rig, Kind::kPress, 31, 20, kNow + 100 * kMs);
  (void)rig.Frame();
  Expect(Resolved(rig, 6).selection.size() == 1);
  Expect(Resolved(rig, 6).selection.at(0).width == 50);
}

void TestAFieldThatIsRemovedLosesItsEditorAndStartsAtTheEndAgain() {
  Rig rig;
  FocusedField(rig);
  Expect(Type(rig, kLeft, ""));
  rig.Remove(6);
  rig.Commit();
  (void)rig.Frame();
  rig.Field(6, 10, 10, "hello", 100);
  rig.Commit();
  (void)rig.Frame();
  // No control is focused until Tab gives one.
  Expect(!Type(rig, kLeft, ""));
  Expect(Type(rig, 0xff09, ""));
  Expect(Type(rig, kLeft, ""));
  (void)rig.Frame();
  // The one step left of the end, as a new editor takes it.
  Expect(Resolved(rig, 6).caret.x == 50);
}

void TestTheTextScrollsSoTheCaretStaysInsideTheBox() {
  Rig rig;
  rig.Field(6, 10, 10, "abcdefgh", 50);
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().OnFocus(true, kNow);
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
  rig.Commit();
  (void)rig.Frame();
  rig.Scene().OnFocus(true, kNow);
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
  Expect(Type(rig, kLeft, "", kNow + 7 * kSecond + 700 * kMs));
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

// What the worker does with an edit: writes its text into the tree.
void ApplyChanges(Rig &rig) {
  for (const auto &change : rig.Scene().TakeChanges()) {
    Expect(rig.Trees().ApplyEdit(1, change.node, change.text).has_value());
  }
}

// Covers: toolkit-demo R34: the next edit reads the text the last one wrote,
// the caret stays after what was typed and the edit is shown in the next frame.
void TestAnEditWrittenIntoTheTreeIsShownAndTheNextEditBuildsOnIt() {
  Rig rig;
  FocusedField(rig);
  Expect(Type(rig, kLeft, ""));
  Expect(Type(rig, kLowerA, "X"));
  Expect(rig.Scene().WantsFrame(kNow));
  ApplyChanges(rig);
  (void)rig.Frame();
  // "hellXo": the caret after the X.
  Expect(Resolved(rig, 6).caret.x == 10 + 50);
  Expect(Type(rig, kLowerA, "Y"));
  const auto changes = rig.Scene().TakeChanges();
  Expect(changes.size() == 1);
  Expect(changes.at(0).text == "hellXYo");
}

// Covers: toolkit-demo R35, spike-1 bug-reviewer 16: text the app sets that
// differs puts the caret at the end and clears the selection.
void TestTextTheAppSetsThatDiffersPutsTheCaretAtItsEndAndClearsTheSelection() {
  Rig rig;
  FocusedField(rig);
  Expect(Type(rig, kLeft, ""));
  (void)rig.Scene().OnKey(
      solibre::display::protocol::worker::Key{1, kControlLeft, "", true}, kNow);
  Expect(Type(rig, kLowerA, "\x01"));
  (void)rig.Frame();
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
  Expect(Type(rig, kLeft, ""));
  rig.Field(6, 10, 10, "hello", 80);
  rig.Commit();
  (void)rig.Frame();
  Expect(Resolved(rig, 6).caret.x == 10 + 40);
}

// Covers: toolkit-demo R35: the app echoing the text of an edit changes
// nothing, and amending it with the edit's serial moves the caret to the end.
void TestTheAppEchoingAnEditsTextKeepsTheCaretAndAmendingItMovesTheCaret() {
  Rig rig;
  FocusedField(rig);
  Expect(Type(rig, kLeft, ""));
  Expect(Type(rig, kLowerA, "X"));
  ApplyChanges(rig);
  (void)rig.Frame();
  Expect(Type(rig, kLeft, ""));
  rig.Field(6, 10, 10, "hellXo", 100, 1);
  rig.Commit();
  (void)rig.Frame();
  Expect(Resolved(rig, 6).caret.x == 10 + 40);
  rig.Field(6, 10, 10, "hellZZ", 100, 1);
  rig.Commit();
  (void)rig.Frame();
  Expect(Resolved(rig, 6).caret.x == 10 + 60);
}

using CursorShape = solibre::display::protocol::worker::CursorShape;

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

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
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
  TestTabFocusesTheFirstControlAndOnlyAFocusedWindowShowsItsRing();
  TestAFocusedControlThatIsRemovedLeavesNoFocusUntilTab();
  TestADisabledFocusedButtonLosesTheFocus();
  TestSpaceOnAFocusedButtonGivesTheAppItsRegionEventsAndIsTaken();
  TestEnterOnAFocusedFieldIsSubmittedAndTaken();
  TestAHoverOrAPressWantsAFrameAndMovesTheButtonsFillOverTheStateTime();
  TestTypingInTheFocusedFieldGivesItsNewTextAndTakesTheKey();
  TestTextRefusedForItsLengthChangesNothingButIsStillTaken();
  TestTheCaretIsAtTheEndOfTheTextAndFollowsTheArrowKeys();
  TestShiftAndControlAndSelectAllMakeASelectionTheFrameShows();
  TestAPressPutsTheCaretWhereItIsAndADragSelects();
  TestASecondQuickPressSelectsTheWordUnderIt();
  TestAFieldThatIsRemovedLosesItsEditorAndStartsAtTheEndAgain();
  TestTheTextScrollsSoTheCaretStaysInsideTheBox();
  TestTheFocusedFieldsCaretBlinksAndOnlyAChangeWantsAFrame();
  TestAWindowWithoutKeyboardFocusShowsNoCaretAndHasNoDeadline();
  TestAFieldThatTakesTheFocusByTabStartsShown();
  TestTheCaretIsShownForGoodTenSecondsAfterTheLastKey();
  TestAnEditWrittenIntoTheTreeIsShownAndTheNextEditBuildsOnIt();
  TestTextTheAppSetsThatDiffersPutsTheCaretAtItsEndAndClearsTheSelection();
  TestACommitThatKeepsTheFieldsTextKeepsItsCaret();
  TestTheAppEchoingAnEditsTextKeepsTheCaretAndAmendingItMovesTheCaret();
  TestTheCursorIsTheTextShapeOverAFieldAndTheArrowElsewhere();
  TestTheShapeFollowsAFieldThatIsDisabledAndIsGivenAgainAfterAReconnect();
  return check_status();
}
