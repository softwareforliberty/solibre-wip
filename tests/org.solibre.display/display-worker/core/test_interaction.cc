// Covers: toolkit-demo R21, R50, scene-workers R29
//
// Pointer events against the frame that is shown: the region or button under
// the point (the last in tree order, each box as drawn with its offsets and
// its ancestors' clips), a left press, release and click, a disabled control
// that sends nothing, a press whose control is removed or disabled before its
// release, and the hover.
#include "core/interaction.h"

#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "core/frame.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "core/text_layout.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rule_unicode.h"

// The numbers are the cases' boxes and points.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Effects;
using solibre::display::FrameInputs;
using solibre::display::Interaction;
using solibre::display::ResolvedFrame;
using solibre::display::SceneTrees;
using solibre::display::TextLayouter;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::protocol::app::RegionKind;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::RuleUnicode;
using solibre::display::testing::SampleTheme;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;

// Window 1 (200 by 100) with region 5 at (10, 10) of 50 by 50, region 6 at
// (40, 40) of 50 by 50 over it, a box 7 at (100, 10) holding region 8 at
// (5, 5) of 20 by 20, an enabled button 9 at (100, 60) of 40 by 20, and a
// clipping box 11 at (150, 10) of 20 by 20 holding region 12 of 100 by 100.
class Fixture {
 public:
  Fixture()
      : trees_(1), layouter_(shaper_, unicode_, 1), theme_(SampleTheme()) {
    Add(app::CreateWindow{1, "t", 200, 100, 64, 64, false});
    AddRegion(5, 0, 10, 10, 50, 50);
    AddRegion(6, 0, 40, 40, 50, 50);
    Box(7, 100, 10, 60, 60, false);
    AddRegion(8, 7, 5, 5, 20, 20);
    SetButton(9, true);
    Box(11, 150, 10, 20, 20, true);
    AddRegion(12, 11, 0, 0, 100, 100);
    (void)trees_.Commit();
  }

  // The frame shown for the committed tree.
  [[nodiscard]] ResolvedFrame Frame() {
    (void)trees_.Commit();
    const auto &tree = trees_.Committed(1)->tree;
    const solibre::display::Layout layout =
        solibre::display::LayOut(tree, {200, 100}, theme_, layouter_);
    ResolvedFrame frame;
    solibre::display::ResolveFrame(
        FrameInputs{&tree, &layout, &theme_, Variant::kLight, &layouter_},
        frame);
    return frame;
  }

  void SetButton(std::uint32_t node, bool enabled) {
    if (!added_.contains(node)) {
      Add(app::NodeAdd{1, node, 0, app::NodeKind::kButton, 0, 0});
      added_.insert(node);
    }
    app::SetButton button;
    button.window = 1;
    button.node = node;
    button.item.x = 100;
    button.item.y = 60;
    button.item.width = 40;
    button.item.height = 20;
    button.enabled = enabled;
    Add(button);
  }

  void Remove(std::uint32_t node) { Add(app::NodeRemove{1, node}); }

  void MoveRegion(std::uint32_t node, const std::string &offset_x) {
    app::SetRegion region;
    region.window = 1;
    region.node = node;
    region.item.x = 10;
    region.item.y = 10;
    region.item.width = 50;
    region.item.height = 50;
    region.item.offset_x = offset_x;
    Add(region);
  }

 private:
  template <typename Message>
  void Add(Message message) {
    Expect(trees_.Apply(std::move(message)).has_value());
  }
  void Box(std::uint32_t node, int x, int y, int w, int h, bool clip) {
    Add(app::NodeAdd{1, node, 0, app::NodeKind::kBox, 0, 0});
    app::SetBox box;
    box.window = 1;
    box.node = node;
    box.item.x = x;
    box.item.y = y;
    box.item.width = w;
    box.item.height = h;
    box.container.clip = clip;
    Add(box);
  }
  void AddRegion(std::uint32_t node, std::uint32_t parent, int x, int y, int w,
                 int h) {
    Add(app::NodeAdd{1, node, parent, app::NodeKind::kRegion, 0, 0});
    app::SetRegion region;
    region.window = 1;
    region.node = node;
    region.item.x = x;
    region.item.y = y;
    region.item.width = w;
    region.item.height = h;
    Add(region);
  }

  SceneTrees trees_;
  FakeShaper shaper_;
  RuleUnicode unicode_;
  TextLayouter layouter_;
  Theme theme_;
  std::set<std::uint32_t> added_;
};

// Points are 1/256 of a logical unit, as the spec says of `pointer`.
constexpr int kPointsPerUnit = 256;

worker::Pointer At(worker::PointerKind kind, int x, int y,
                   worker::Button button = worker::Button::kLeft) {
  return {1, kind, button, x * kPointsPerUnit, y * kPointsPerUnit};
}

worker::Pointer AtPoints(worker::PointerKind kind, int x, int y) {
  return {1, kind, worker::Button::kLeft, x, y};
}

using Wanted = std::vector<std::pair<std::uint32_t, RegionKind>>;

// The events as `region:kind` pairs, to compare in one check.
Wanted Pairs(const Effects &effects) {
  Wanted pairs;
  for (const app::Region &event : effects.events) {
    pairs.emplace_back(event.region, event.kind);
  }
  return pairs;
}

void TestALeftPressOverARegionGivesPressed() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  const Effects effects =
      interaction.OnPointer(At(worker::PointerKind::kPress, 20, 20), frame);
  Expect(Pairs(effects) == Wanted{{5, RegionKind::kPressed}});
  Expect(effects.events.at(0).window == 1);
}

void TestTheLastRegionInTreeOrderThatHoldsThePointIsTheOne() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(Pairs(interaction.OnPointer(At(worker::PointerKind::kPress, 45, 45),
                                     frame)) ==
         Wanted{{6, RegionKind::kPressed}});
}

void TestARegionsBoxIsWhereItIsDrawn() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  // Region 8 is at (105, 15) in the window, 20 by 20.
  Expect(Pairs(interaction.OnPointer(At(worker::PointerKind::kPress, 106, 16),
                                     frame)) ==
         Wanted{{8, RegionKind::kPressed}});
  Interaction other(1);
  Expect(other.OnPointer(At(worker::PointerKind::kPress, 6, 6), frame)
             .events.empty());
}

void TestAPointOutsideEveryRegionGivesNothingAndTheEdgesAreHalfOpen() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  const auto press = [&](int x, int y) {
    Interaction fresh(1);
    return fresh.OnPointer(At(worker::PointerKind::kPress, x, y), frame)
        .events.size();
  };
  Expect(press(150, 90) == 0);
  Expect(press(9, 20) == 0);
  Expect(press(10, 10) == 1);
  Expect(press(59, 59) == 1);
  Expect(press(60, 20) == 0);
}

void TestRegionEdgesAreHeldToTheOnePointNotTheWholeUnit() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  const auto press = [&](int x, int y) {
    Interaction fresh(1);
    return fresh.OnPointer(AtPoints(worker::PointerKind::kPress, x, y), frame)
        .events.size();
  };
  Expect(press(10 * 256 - 1, 20 * 256) == 0);
  Expect(press(10 * 256, 20 * 256) == 1);
  Expect(press(60 * 256 - 128, 20 * 256) == 1);
  Expect(press(60 * 256, 20 * 256) == 0);
}

// The events of a release at the point, after a press at (20, 20).
Wanted ReleaseAfterAPress(Fixture &fixture, int x, int y) {
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 20, 20), frame);
  return Pairs(
      interaction.OnPointer(At(worker::PointerKind::kRelease, x, y), frame));
}

void TestAReleaseOverTheSameRegionGivesReleasedAndClicked() {
  Fixture fixture;
  Expect(ReleaseAfterAPress(fixture, 25, 25) ==
         Wanted{{5, RegionKind::kReleased}, {5, RegionKind::kClicked}});
}

void TestAReleaseElsewhereOrOverAnotherRegionGivesNoClick() {
  Fixture fixture;
  Expect(ReleaseAfterAPress(fixture, 150, 90) ==
         Wanted{{5, RegionKind::kReleased}});
  // (80, 80) is in region 6 and not in region 5.
  Expect(ReleaseAfterAPress(fixture, 80, 80) ==
         Wanted{{5, RegionKind::kReleased}});
}

void TestAReleaseWithNoPressOrAfterTheReleaseGivesNothing() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(interaction.OnPointer(At(worker::PointerKind::kRelease, 20, 20), frame)
             .events.empty());
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 150, 90), frame);
  Expect(interaction.OnPointer(At(worker::PointerKind::kRelease, 20, 20), frame)
             .events.empty());
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 20, 20), frame);
  (void)interaction.OnPointer(At(worker::PointerKind::kRelease, 20, 20), frame);
  Expect(interaction.OnPointer(At(worker::PointerKind::kRelease, 20, 20), frame)
             .events.empty());
}

void TestOnlyTheLeftButtonCounts() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  for (const worker::Button button :
       {worker::Button::kNone, worker::Button::kRight,
        worker::Button::kMiddle}) {
    Expect(
        interaction
            .OnPointer(At(worker::PointerKind::kPress, 20, 20, button), frame)
            .events.empty());
  }
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 20, 20), frame);
  Expect(interaction
             .OnPointer(At(worker::PointerKind::kRelease, 20, 20,
                           worker::Button::kRight),
                        frame)
             .events.empty());
  Expect(interaction.OnPointer(At(worker::PointerKind::kRelease, 20, 20), frame)
             .events.size() == 2);
}

void TestAButtonSendsPressedThenReleasedAndClickedWhileStillOverIt() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(Pairs(interaction.OnPointer(At(worker::PointerKind::kPress, 110, 70),
                                     frame)) ==
         Wanted{{9, RegionKind::kPressed}});
  Expect(Pairs(interaction.OnPointer(At(worker::PointerKind::kRelease, 120, 70),
                                     frame)) ==
         Wanted{{9, RegionKind::kReleased}, {9, RegionKind::kClicked}});
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 110, 70), frame);
  Expect(Pairs(interaction.OnPointer(At(worker::PointerKind::kRelease, 190, 90),
                                     frame)) ==
         Wanted{{9, RegionKind::kReleased}});
}

void TestADisabledButtonSendsNothing() {
  Fixture fixture;
  fixture.SetButton(9, false);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(interaction.OnPointer(At(worker::PointerKind::kPress, 110, 70), frame)
             .events.empty());
  Expect(
      interaction.OnPointer(At(worker::PointerKind::kRelease, 110, 70), frame)
          .events.empty());
}

void TestAPressWhoseButtonIsRemovedOrDisabledFirstSendsNothingMore() {
  Fixture fixture;
  const ResolvedFrame pressed = fixture.Frame();
  Interaction removed(1);
  Expect(removed.OnPointer(At(worker::PointerKind::kPress, 110, 70), pressed)
             .events.size() == 1);
  fixture.Remove(9);
  const ResolvedFrame gone = fixture.Frame();
  Expect(removed.OnPointer(At(worker::PointerKind::kRelease, 110, 70), gone)
             .events.empty());

  Fixture other;
  const ResolvedFrame before = other.Frame();
  Interaction disabled(1);
  Expect(disabled.OnPointer(At(worker::PointerKind::kPress, 110, 70), before)
             .events.size() == 1);
  other.SetButton(9, false);
  const ResolvedFrame after = other.Frame();
  Expect(disabled.OnPointer(At(worker::PointerKind::kRelease, 110, 70), after)
             .events.empty());
}

void TestAnOffsetMovesWhereARegionIsHitAndAClipLimitsIt() {
  Fixture fixture;
  fixture.MoveRegion(5, "100");
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  // Region 5 is drawn at (110, 10) now; where it was holds nothing.
  Expect(interaction.OnPointer(At(worker::PointerKind::kPress, 20, 20), frame)
             .events.empty());
  Expect(Pairs(interaction.OnPointer(At(worker::PointerKind::kPress, 140, 50),
                                     frame)) ==
         Wanted{{5, RegionKind::kPressed}});
  // Region 12 is 100 by 100 inside a clipping box of 20 by 20.
  Interaction clipped(1);
  Expect(clipped.OnPointer(At(worker::PointerKind::kPress, 190, 50), frame)
             .events.empty());
  Expect(Pairs(clipped.OnPointer(At(worker::PointerKind::kPress, 155, 15),
                                 frame)) == Wanted{{12, RegionKind::kPressed}});
}

void TestTheHoverFollowsThePointerOverRegionsAndButtons() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(!interaction.Hovered().has_value());
  const Effects entered =
      interaction.OnPointer(At(worker::PointerKind::kMotion, 110, 70), frame);
  Expect(entered.events.empty());
  Expect(entered.redraw);
  Expect(interaction.Hovered() == 9);
  // The same place again changes nothing.
  Expect(
      !interaction.OnPointer(At(worker::PointerKind::kMotion, 111, 70), frame)
           .redraw);
  Expect(interaction.OnPointer(At(worker::PointerKind::kMotion, 150, 95), frame)
             .redraw);
  Expect(!interaction.Hovered().has_value());
  (void)interaction.OnPointer(At(worker::PointerKind::kEnter, 110, 70), frame);
  Expect(interaction.Hovered() == 9);
  Expect(interaction.OnPointer(At(worker::PointerKind::kLeave, 110, 70), frame)
             .redraw);
  Expect(!interaction.Hovered().has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestALeftPressOverARegionGivesPressed();
  TestTheLastRegionInTreeOrderThatHoldsThePointIsTheOne();
  TestARegionsBoxIsWhereItIsDrawn();
  TestAPointOutsideEveryRegionGivesNothingAndTheEdgesAreHalfOpen();
  TestRegionEdgesAreHeldToTheOnePointNotTheWholeUnit();
  TestAReleaseOverTheSameRegionGivesReleasedAndClicked();
  TestAReleaseElsewhereOrOverAnotherRegionGivesNoClick();
  TestAReleaseWithNoPressOrAfterTheReleaseGivesNothing();
  TestOnlyTheLeftButtonCounts();
  TestAButtonSendsPressedThenReleasedAndClickedWhileStillOverIt();
  TestADisabledButtonSendsNothing();
  TestAPressWhoseButtonIsRemovedOrDisabledFirstSendsNothingMore();
  TestAnOffsetMovesWhereARegionIsHitAndAClipLimitsIt();
  TestTheHoverFollowsThePointerOverRegionsAndButtons();
  return check_status();
}
