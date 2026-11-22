// Covers: scene-workers R29
//
// Pointer events as region events: the region under the point, last in tree
// order, a click that needs the release over the same region, and the
// offsets of regions inside boxes.
#include "core/regions.h"

#include <cstdint>
#include <utility>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "protocol/app.h"
#include "protocol/worker.h"

// The numbers are the cases' boxes and points.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::RegionTracker;
using solibre::display::SceneTrees;
using solibre::display::protocol::app::RegionKind;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;

// Window 1 (200 by 100) with region 5 at (10, 10) of 50 by 50, region 6 at
// (40, 40) of 50 by 50 over it, a box 7 at (100, 10) holding region 8 at
// (5, 5) of 20 by 20, and a text 9 and a surface 10 where regions are not.
class Fixture {
 public:
  Fixture() : trees_(1) {
    Add(app::CreateWindow{1, "t", 200, 100, 64, 64, false});
    AddRegion(5, 0, 10, 10, 50, 50);
    AddRegion(6, 0, 40, 40, 50, 50);
    Add(app::NodeAdd{1, 7, 0, app::NodeKind::kBox, 0, 0});
    app::SetBox box;
    box.window = 1;
    box.node = 7;
    box.item.x = 100;
    box.item.y = 10;
    box.item.width = 60;
    box.item.height = 60;
    Add(box);
    AddRegion(8, 7, 5, 5, 20, 20);
    (void)trees_.Commit();
  }

  [[nodiscard]] const solibre::display::Tree &Tree() const {
    return trees_.Committed(1)->tree;
  }

  [[nodiscard]] solibre::display::Layout Laid() const {
    return solibre::display::LayOut(Tree(), {200, 100});
  }

 private:
  template <typename Message>
  void Add(Message message) {
    Expect(trees_.Apply(std::move(message)).has_value());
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
};

// Points are 1/256 of a logical unit, as the spec says of `pointer`.
constexpr int kPointsPerUnit = 256;

// A pointer event at a whole logical position.
worker::Pointer At(worker::PointerKind kind, int x, int y,
                   worker::Button button = worker::Button::kLeft) {
  return {1, kind, button, x * kPointsPerUnit, y * kPointsPerUnit};
}

// A pointer event at a position given in points.
worker::Pointer AtPoints(worker::PointerKind kind, int x, int y) {
  return {1, kind, worker::Button::kLeft, x, y};
}

using Events = std::vector<app::Region>;

// The events as `region:kind` pairs, to compare in one check.
std::vector<std::pair<std::uint32_t, RegionKind>> Pairs(const Events &events) {
  std::vector<std::pair<std::uint32_t, RegionKind>> pairs;
  for (const app::Region &event : events) {
    pairs.emplace_back(event.region, event.kind);
  }
  return pairs;
}

using Wanted = std::vector<std::pair<std::uint32_t, RegionKind>>;

void TestALeftPressOverARegionGivesPressed() {
  const Fixture fixture;
  RegionTracker tracker;
  const Events events =
      tracker.OnPointer(1, fixture.Tree(), fixture.Laid(),
                        At(worker::PointerKind::kPress, 20, 20));
  Expect(Pairs(events) == Wanted{{5, RegionKind::kPressed}});
  Expect(events.at(0).window == 1);
}

void TestTheLastRegionInTreeOrderThatHoldsThePointIsTheOne() {
  const Fixture fixture;
  RegionTracker tracker;
  // (45, 45) is in both 5 and 6; 6 comes after.
  Expect(Pairs(tracker.OnPointer(1, fixture.Tree(), fixture.Laid(),
                                 At(worker::PointerKind::kPress, 45, 45))) ==
         Wanted{{6, RegionKind::kPressed}});
}

void TestARegionsBoxIsRelativeToItsParentsBox() {
  const Fixture fixture;
  RegionTracker tracker;
  // Region 8 is at (105, 15) in the window, 20 by 20.
  Expect(Pairs(tracker.OnPointer(1, fixture.Tree(), fixture.Laid(),
                                 At(worker::PointerKind::kPress, 106, 16))) ==
         Wanted{{8, RegionKind::kPressed}});
  // Its place relative to its parent is not a place in the window.
  RegionTracker other;
  Expect(other
             .OnPointer(1, fixture.Tree(), fixture.Laid(),
                        At(worker::PointerKind::kPress, 6, 6))
             .empty());
}

void TestAPointOutsideEveryRegionGivesNothing() {
  const Fixture fixture;
  RegionTracker tracker;
  Expect(tracker
             .OnPointer(1, fixture.Tree(), fixture.Laid(),
                        At(worker::PointerKind::kPress, 150, 90))
             .empty());
  // The edges: a box holds its left and top edges, not its right and bottom.
  Expect(tracker
             .OnPointer(1, fixture.Tree(), fixture.Laid(),
                        At(worker::PointerKind::kPress, 9, 20))
             .empty());
  Expect(tracker
             .OnPointer(1, fixture.Tree(), fixture.Laid(),
                        At(worker::PointerKind::kPress, 10, 10))
             .size() == 1);
}

void TestTheRightAndBottomEdgesAreOutside() {
  const Fixture fixture;
  RegionTracker tracker;
  Expect(tracker
             .OnPointer(1, fixture.Tree(), fixture.Laid(),
                        At(worker::PointerKind::kPress, 59, 59))
             .size() == 1);
  RegionTracker other;
  Expect(other
             .OnPointer(1, fixture.Tree(), fixture.Laid(),
                        At(worker::PointerKind::kPress, 60, 20))
             .empty());
}

// The events of a release at the point, after a press at (20, 20) that a
// tracker took.
Events ReleaseAfterAPress(const Fixture &fixture, int x, int y) {
  RegionTracker tracker;
  (void)tracker.OnPointer(1, fixture.Tree(), fixture.Laid(),
                          At(worker::PointerKind::kPress, 20, 20));
  return tracker.OnPointer(1, fixture.Tree(), fixture.Laid(),
                           At(worker::PointerKind::kRelease, x, y));
}

void TestAReleaseOverTheSameRegionGivesReleasedAndClicked() {
  const Fixture fixture;
  const Events events = ReleaseAfterAPress(fixture, 25, 25);
  Expect(Pairs(events) ==
         Wanted{{5, RegionKind::kReleased}, {5, RegionKind::kClicked}});
}

void TestAReleaseElsewhereGivesReleasedToTheSameRegionAndNoClick() {
  const Fixture fixture;
  const Events events = ReleaseAfterAPress(fixture, 150, 90);
  Expect(Pairs(events) == Wanted{{5, RegionKind::kReleased}});
}

void TestAReleaseOverAnotherRegionIsNoClickOfIt() {
  const Fixture fixture;
  RegionTracker tracker;
  (void)tracker.OnPointer(1, fixture.Tree(), fixture.Laid(),
                          At(worker::PointerKind::kPress, 20, 20));
  // (80, 80) is in region 6 and not in region 5.
  Expect(Pairs(tracker.OnPointer(1, fixture.Tree(), fixture.Laid(),
                                 At(worker::PointerKind::kRelease, 80, 80))) ==
         Wanted{{5, RegionKind::kReleased}});
}

void TestAReleaseWithNoPressGivesNothing() {
  const Fixture fixture;
  RegionTracker tracker;
  Expect(tracker
             .OnPointer(1, fixture.Tree(), fixture.Laid(),
                        At(worker::PointerKind::kRelease, 20, 20))
             .empty());
}

void TestRegionEdgesAreHeldToTheOnePointNotTheWholeUnit() {
  const Fixture fixture;
  // Region 5 starts at 10 units: a point short of it is outside, and a point
  // short of the end at 60 units is inside.
  RegionTracker outside;
  Expect(outside
             .OnPointer(
                 1, fixture.Tree(), fixture.Laid(),
                 AtPoints(worker::PointerKind::kPress, 10 * 256 - 1, 20 * 256))
             .empty());
  RegionTracker inside;
  Expect(Pairs(inside.OnPointer(
             1, fixture.Tree(), fixture.Laid(),
             AtPoints(worker::PointerKind::kPress, 10 * 256, 20 * 256))) ==
         Wanted{{5, RegionKind::kPressed}});
  RegionTracker end;
  Expect(Pairs(end.OnPointer(
             1, fixture.Tree(), fixture.Laid(),
             AtPoints(worker::PointerKind::kPress, 60 * 256 - 1, 20 * 256))) ==
         Wanted{{5, RegionKind::kPressed}});
  RegionTracker nearly;
  Expect(Pairs(nearly.OnPointer(1, fixture.Tree(), fixture.Laid(),
                                AtPoints(worker::PointerKind::kPress,
                                         60 * 256 - 128, 20 * 256))) ==
         Wanted{{5, RegionKind::kPressed}});
  RegionTracker past;
  Expect(
      past.OnPointer(1, fixture.Tree(), fixture.Laid(),
                     AtPoints(worker::PointerKind::kPress, 60 * 256, 20 * 256))
          .empty());
}

void TestAPressOverNoRegionStartsNothingToRelease() {
  const Fixture fixture;
  RegionTracker tracker;
  (void)tracker.OnPointer(1, fixture.Tree(), fixture.Laid(),
                          At(worker::PointerKind::kPress, 150, 90));
  Expect(tracker
             .OnPointer(1, fixture.Tree(), fixture.Laid(),
                        At(worker::PointerKind::kRelease, 20, 20))
             .empty());
}

void TestTheReleaseEndsThePress() {
  const Fixture fixture;
  RegionTracker tracker;
  (void)tracker.OnPointer(1, fixture.Tree(), fixture.Laid(),
                          At(worker::PointerKind::kPress, 20, 20));
  (void)tracker.OnPointer(1, fixture.Tree(), fixture.Laid(),
                          At(worker::PointerKind::kRelease, 20, 20));
  Expect(tracker
             .OnPointer(1, fixture.Tree(), fixture.Laid(),
                        At(worker::PointerKind::kRelease, 20, 20))
             .empty());
}

void TestOnlyTheLeftButtonCounts() {
  const Fixture fixture;
  RegionTracker tracker;
  for (const worker::Button button :
       {worker::Button::kNone, worker::Button::kRight,
        worker::Button::kMiddle}) {
    Expect(tracker
               .OnPointer(1, fixture.Tree(), fixture.Laid(),
                          At(worker::PointerKind::kPress, 20, 20, button))
               .empty());
  }
  // A right release does not end a left press, which a left release does.
  (void)tracker.OnPointer(1, fixture.Tree(), fixture.Laid(),
                          At(worker::PointerKind::kPress, 20, 20));
  Expect(tracker
             .OnPointer(1, fixture.Tree(), fixture.Laid(),
                        At(worker::PointerKind::kRelease, 20, 20,
                           worker::Button::kRight))
             .empty());
  Expect(tracker
             .OnPointer(1, fixture.Tree(), fixture.Laid(),
                        At(worker::PointerKind::kRelease, 20, 20))
             .size() == 2);
}

void TestMotionEnterAndLeaveGiveNothing() {
  const Fixture fixture;
  RegionTracker tracker;
  for (const worker::PointerKind kind :
       {worker::PointerKind::kEnter, worker::PointerKind::kMotion,
        worker::PointerKind::kLeave}) {
    Expect(
        tracker.OnPointer(1, fixture.Tree(), fixture.Laid(), At(kind, 20, 20))
            .empty());
  }
}

void TestAReleaseForAnotherWindowIsNotThePressesAndForgettingEndsIt() {
  const Fixture fixture;
  RegionTracker tracker;
  (void)tracker.OnPointer(1, fixture.Tree(), fixture.Laid(),
                          At(worker::PointerKind::kPress, 20, 20));
  worker::Pointer other = At(worker::PointerKind::kRelease, 20, 20);
  other.window = 2;
  Expect(tracker.OnPointer(2, fixture.Tree(), fixture.Laid(), other).empty());
  tracker.Forget(2);
  tracker.Forget(1);
  Expect(tracker
             .OnPointer(1, fixture.Tree(), fixture.Laid(),
                        At(worker::PointerKind::kRelease, 20, 20))
             .empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestALeftPressOverARegionGivesPressed();
  TestTheLastRegionInTreeOrderThatHoldsThePointIsTheOne();
  TestARegionsBoxIsRelativeToItsParentsBox();
  TestAPointOutsideEveryRegionGivesNothing();
  TestTheRightAndBottomEdgesAreOutside();
  TestAReleaseOverTheSameRegionGivesReleasedAndClicked();
  TestAReleaseElsewhereGivesReleasedToTheSameRegionAndNoClick();
  TestAReleaseOverAnotherRegionIsNoClickOfIt();
  TestAReleaseWithNoPressGivesNothing();
  TestRegionEdgesAreHeldToTheOnePointNotTheWholeUnit();
  TestAPressOverNoRegionStartsNothingToRelease();
  TestTheReleaseEndsThePress();
  TestOnlyTheLeftButtonCounts();
  TestMotionEnterAndLeaveGiveNothing();
  TestAReleaseForAnotherWindowIsNotThePressesAndForgettingEndsIt();
  return check_status();
}
