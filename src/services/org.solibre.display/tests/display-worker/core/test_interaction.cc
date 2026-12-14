// Covers: toolkit-demo R20, R21, R22, R23, R25, R26, R29, R30, R31, R32, R50,
// scene-workers R29, R38, R39, R41, R72, R73, R74, R75; desktop R73;
// system-settings R12, R28
//
// Pointer events against the frame that is shown: the region or button under
// the point (the last in tree order, each box as drawn with its offsets and
// its ancestors' clips), a left press, release and click, a disabled control
// that sends nothing, a press whose control is removed or disabled before its
// release, and the hover.
#include "core/interaction.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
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
#include "core/keysyms.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "core/text_keys.h"
#include "core/text_layout.h"
#include "core/tokens.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "placed.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rule_unicode.h"

// The numbers are the cases' boxes and points.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Effects;
using solibre::display::FieldEdit;
using solibre::display::FrameInputs;
using solibre::display::Interaction;
using solibre::display::KeyInput;
using solibre::display::NodeId;
using solibre::display::NodeState;
using solibre::display::TextCommand;
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::display::AreaEdit;
using solibre::display::PixelRect;
using solibre::display::ResolvedFrame;
using solibre::display::ResolvedNode;
using solibre::display::SceneTrees;
using solibre::display::TextLayouter;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::protocol::app::RegionKind;
using solibre::display::testing::Added;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::Placed;
using solibre::display::testing::RuleUnicode;
using solibre::display::testing::SampleTheme;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;
// jscpd:ignore-end

// Window 1 (200 by 100) with region 5 at (10, 10) of 50 by 50, region 6 at
// (40, 40) of 50 by 50 over it, a box 7 at (100, 10) holding region 8 at
// (5, 5) of 20 by 20, an enabled button 9 at (100, 60) of 40 by 20, a
// clipping box 11 at (150, 10) of 20 by 20 holding region 12 of 100 by 100, an
// enabled field 13 at (10, 70) of 60 by 20, a disabled field 14 at (150, 60) of
// 40 by 20 and an enabled button 15 at (170, 40) of 20 by 15.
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
    SetField(13, 10, 70, 60, 20, true);
    SetField(14, 150, 60, 40, 20, false);
    SetButtonAt(15, 170, 40, 20, 15, true);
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
    SetButtonAt(node, 100, 60, 40, 20, enabled);
  }

  void SetField(std::uint32_t node, int x, int y, int w, int h, bool enabled) {
    Ensure(node, app::NodeKind::kField);
    auto field = Placed<app::SetField>(node, x, y, w, h);
    field.max_length = 20;
    field.enabled = enabled;
    Add(field);
  }

  void SetButtonAt(std::uint32_t node, int x, int y, int w, int h,
                   bool enabled) {
    Ensure(node, app::NodeKind::kButton);
    auto button = Placed<app::SetButton>(node, x, y, w, h);
    button.enabled = enabled;
    Add(button);
  }

  // A switch under the root.
  void SetSwitch(std::uint32_t node, int x, int y, int w, int h, bool enabled) {
    Ensure(node, app::NodeKind::kSwitch);
    auto set = Placed<app::SetSwitch>(node, x, y, w, h);
    set.enabled = enabled;
    Add(set);
  }

  // A slider under the root, from `min` to `max` at `value`.
  void SetSlider(std::uint32_t node, int x, int y, int w, int h, int min,
                 int max, int value, bool enabled) {
    Ensure(node, app::NodeKind::kSlider);
    auto set = Placed<app::SetSlider>(node, x, y, w, h);
    set.min = min;
    set.max = max;
    set.value = value;
    set.enabled = enabled;
    Add(set);
  }

  // A region under the root that is a pointer area's.
  void TrackRegion(std::uint32_t node, int x, int y, int w, int h) {
    Ensure(node, app::NodeKind::kRegion);
    auto set = Placed<app::SetRegion>(node, x, y, w, h);
    set.track = true;
    Add(set);
  }

  void Remove(std::uint32_t node) { Add(app::NodeRemove{1, node}); }

  void MoveRegion(std::uint32_t node, const std::string &offset_x) {
    auto region = Placed<app::SetRegion>(node, 10, 10, 50, 50);
    region.item.offset_x = offset_x;
    Add(region);
  }

 private:
  // Node `node` of `kind` under the root, once.
  void Ensure(std::uint32_t node, app::NodeKind kind) {
    if (!added_.contains(node)) {
      Add(app::NodeAdd{1, node, 0, kind, 0, 0});
      added_.insert(node);
    }
  }

  template <typename Message>
  void Add(Message message) {
    Expect(trees_.Apply(std::move(message)).has_value());
  }
  void Box(std::uint32_t node, int x, int y, int w, int h, bool clip) {
    Add(Added(node, app::NodeKind::kBox));
    auto box = Placed<app::SetBox>(node, x, y, w, h);
    box.container.clip = clip;
    Add(box);
  }
  void AddRegion(std::uint32_t node, std::uint32_t parent, int x, int y, int w,
                 int h) {
    Add(Added(node, app::NodeKind::kRegion, parent));
    auto region = Placed<app::SetRegion>(node, x, y, w, h);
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
                   worker::Button button = worker::Button::kLeft,
                   std::uint64_t time = 0) {
  return {1, kind, button, x * kPointsPerUnit, y * kPointsPerUnit, time};
}

worker::Pointer AtPoints(worker::PointerKind kind, int x, int y) {
  return {1, kind, worker::Button::kLeft, x, y, 0};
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

// Desktop R73: a click is counted by the input times of the presses, never by
// when the worker handles them.
constexpr std::uint64_t kMs = 1000;

// The region and count of a `clicked` event, or none.
using Counted = std::optional<std::pair<std::uint32_t, int>>;

// A left click at (x, y) pressed at `time` (microseconds) and released later;
// the `clicked` event's region and count, or none.
Counted Click(Interaction &interaction, const ResolvedFrame &frame, int x,
              int y, std::uint64_t time) {
  (void)interaction.OnPointer(
      At(worker::PointerKind::kPress, x, y, worker::Button::kLeft, time),
      frame);
  const Effects up =
      interaction.OnPointer(At(worker::PointerKind::kRelease, x, y,
                               worker::Button::kLeft, time + 30 * kMs),
                            frame);
  for (const app::Region &event : up.events) {
    if (event.kind == RegionKind::kClicked) {
      return std::pair{event.region, static_cast<int>(event.count)};
    }
  }
  return std::nullopt;
}

// The fixture's frame and an interaction over it, which the click tests press.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct ClickRig {
  Counted Click(int x, int y, std::uint64_t time) {
    return ::Click(interaction, frame, x, y, time);
  }

  Fixture fixture;
  ResolvedFrame frame = fixture.Frame();
  Interaction interaction{1};
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestOnlyAClickedEventCarriesACountAndAFirstClickIsOne() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  const Effects down = interaction.OnPointer(
      At(worker::PointerKind::kPress, 20, 20, worker::Button::kLeft, 5000),
      frame);
  Expect(down.events.at(0).count == 0);
  const Effects up = interaction.OnPointer(
      At(worker::PointerKind::kRelease, 20, 20, worker::Button::kLeft, 6000),
      frame);
  Expect(up.events.at(0).kind == RegionKind::kReleased);
  Expect(up.events.at(0).count == 0);
  Expect(up.events.at(1).kind == RegionKind::kClicked);
  Expect(up.events.at(1).count == 1);
}

void TestAClickWithinHalfASecondOfTheLastOnTheSameNodeCountsOneMore() {
  ClickRig rig;
  Expect(rig.Click(20, 20, 1000 * kMs) == Counted({5, 1}));
  Expect(rig.Click(20, 20, 1400 * kMs) == Counted({5, 2}));
  // The time is that of the previous click's press, so a third 300 ms after
  // the second is a third.
  Expect(rig.Click(20, 20, 1700 * kMs) == Counted({5, 3}));
}

void TestTheHalfSecondIsFromPressToPressAndIncludesItsEnd() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction exact(1);
  (void)Click(exact, frame, 20, 20, 1000 * kMs);
  Expect(Click(exact, frame, 20, 20, 1500 * kMs) == Counted({5, 2}));
  Interaction late(1);
  (void)Click(late, frame, 20, 20, 1000 * kMs);
  Expect(Click(late, frame, 20, 20, 1500 * kMs + 1) == Counted({5, 1}));
}

void TestAClickOnAnotherNodeStartsAgainAtOne() {
  ClickRig rig;
  Expect(rig.Click(20, 20, 1000 * kMs) == Counted({5, 1}));
  // Button 9, then region 5 again: the click before it was on another node.
  Expect(rig.Click(110, 70, 1100 * kMs) == Counted({9, 1}));
  Expect(rig.Click(20, 20, 1200 * kMs) == Counted({5, 1}));
}

void TestPressesSeventeenMsApartCountTwo() {
  ClickRig rig;
  // Interaction has no clock: only the input times count, however late the
  // worker handles the presses (Files' own late case is
  // TestASecondClickHandledLateButPressedInTimeOpensTheFolder).
  Expect(rig.Click(20, 20, 7000 * kMs) == Counted({5, 1}));
  Expect(rig.Click(20, 20, 7017 * kMs) == Counted({5, 2}));
}

void TestTheCountStopsAt255() {
  ClickRig rig;
  Counted last;
  for (std::uint64_t at = 0; at < 256; ++at) {
    last = rig.Click(20, 20, (1000 + at * 100) * kMs);
  }
  Expect(last == Counted({5, 255}));
  // One more is still 255, never 0.
  Expect(rig.Click(20, 20, (1000 + 256 * 100) * kMs) == Counted({5, 255}));
}

void TestAPressTimedBeforeTheLastClickCountsOne() {
  ClickRig rig;
  (void)rig.Click(20, 20, 2000 * kMs);
  // A press stamped earlier than the last one is not within 500 ms after it.
  Expect(rig.Click(20, 20, 1900 * kMs) == Counted({5, 1}));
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

using solibre::display::ControlStates;
namespace keys = solibre::display::keysym;

KeyInput Key(std::uint32_t keysym, bool pressed = true) {
  return {keysym, "", pressed};
}

// Whether the tree says each node is there and enabled, but those named.
std::function<NodeState(std::uint32_t)> Says(std::uint32_t node,
                                             NodeState state) {
  return [node, state](std::uint32_t id) {
    return id == node ? state : NodeState::kEnabled;
  };
}

bool Same(const ControlStates &a, const ControlStates &b) {
  return a.disabled == b.disabled && a.pressed == b.pressed &&
         a.hover == b.hover && a.focus == b.focus;
}

// Gives the window keyboard focus, which takes the first field (13).
void Gain(Interaction &interaction, const ResolvedFrame &frame) {
  (void)interaction.OnFocus(true, frame);
}

void TestAControlHasNoStatesUntilTheyHold() {
  const Interaction interaction(1);
  Expect(Same(interaction.States(9), ControlStates{}));
}

void TestAPressedButtonIsPressedWhileThePointerIsOverIt() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 110, 70), frame);
  Expect(interaction.States(9).pressed);
  const Effects off =
      interaction.OnPointer(At(worker::PointerKind::kMotion, 150, 95), frame);
  Expect(off.redraw);
  Expect(!interaction.States(9).pressed);
  Expect(interaction.OnPointer(At(worker::PointerKind::kMotion, 111, 71), frame)
             .redraw);
  Expect(interaction.States(9).pressed);
  (void)interaction.OnPointer(At(worker::PointerKind::kRelease, 111, 71),
                              frame);
  Expect(!interaction.States(9).pressed);
}

void TestAPressRedrawsAndSoDoesItsRelease() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(interaction.OnPointer(At(worker::PointerKind::kPress, 110, 70), frame)
             .redraw);
  Expect(
      interaction.OnPointer(At(worker::PointerKind::kRelease, 110, 70), frame)
          .redraw);
}

// Moves the pointer onto the button the fixture starts with.
void HoverTheButton(Interaction &interaction, const ResolvedFrame &frame) {
  (void)interaction.OnPointer(At(worker::PointerKind::kMotion, 110, 70), frame);
}

void TestTheHoverStateIsTheControlUnderThePointer() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  HoverTheButton(interaction, frame);
  Expect(interaction.States(9).hover);
  Expect(!interaction.States(13).hover);
  (void)interaction.OnPointer(At(worker::PointerKind::kLeave, 110, 70), frame);
  Expect(!interaction.States(9).hover);
}

void TestWhileAPressHoldsNoOtherControlIsHovered() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 110, 70), frame);
  (void)interaction.OnPointer(At(worker::PointerKind::kMotion, 20, 80), frame);
  Expect(!interaction.States(13).hover);
  Expect(!interaction.States(9).hover);
  (void)interaction.OnPointer(At(worker::PointerKind::kMotion, 111, 70), frame);
  Expect(interaction.States(9).hover);
}

void TestADisabledButtonIsHoveredButTakesNoPress() {
  Fixture fixture;
  fixture.SetButton(9, false);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  HoverTheButton(interaction, frame);
  Expect(interaction.States(9).hover);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 110, 70), frame);
  Expect(!interaction.States(9).pressed);
}

void TestRetainDropsAPressWhoseControlIsRemovedOrDisabled() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction disabled(1);
  (void)disabled.OnPointer(At(worker::PointerKind::kPress, 110, 70), frame);
  disabled.Retain(Says(9, NodeState::kDisabled));
  Expect(!disabled.States(9).pressed);
  Expect(disabled.OnPointer(At(worker::PointerKind::kRelease, 110, 70), frame)
             .events.empty());
  Interaction gone(1);
  (void)gone.OnPointer(At(worker::PointerKind::kMotion, 110, 70), frame);
  gone.Retain(Says(9, NodeState::kGone));
  Expect(!gone.Hovered().has_value());
}

void TestRetainKeepsWhatIsStillThere() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 110, 70), frame);
  interaction.Retain(Says(5, NodeState::kGone));
  Expect(interaction.States(9).pressed);
}

// Desktop R73: the toolkit reuses a removed node's id, so the click that a
// removed node made is forgotten, and the next click on that id is a first.
void TestAClickedNodeThatIsRemovedDoesNotCountForOneThatTakesItsId() {
  ClickRig rig;
  Expect(rig.Click(20, 20, 1000 * kMs) == Counted({5, 1}));
  rig.interaction.Retain(Says(5, NodeState::kGone));
  rig.interaction.Retain(Says(5, NodeState::kEnabled));
  Expect(rig.Click(20, 20, 1100 * kMs) == Counted({5, 1}));
}

void TestAPressOnAnEnabledFieldFocusesItAndOneOnAButtonDoesNot() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(!interaction.Focused().has_value());
  const Effects focused =
      interaction.OnPointer(At(worker::PointerKind::kPress, 20, 80), frame);
  Expect(focused.events.empty());
  Expect(focused.redraw);
  Expect(interaction.Focused() == 13);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 110, 70), frame);
  Expect(interaction.Focused() == 13);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 150, 95), frame);
  Expect(interaction.Focused() == 13);
}

void TestAPressOnADisabledFieldTakesNoFocus() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 160, 70), frame);
  Expect(!interaction.Focused().has_value());
}

void TestTheFocusStateNeedsKeyboardFocusInTheWindow() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 20, 80), frame);
  Expect(!interaction.States(13).focus);
  (void)interaction.OnFocus(true, frame);
  Expect(interaction.States(13).focus);
  Expect(!interaction.States(9).focus);
  (void)interaction.OnFocus(false, frame);
  Expect(!interaction.States(13).focus);
  Expect(interaction.Focused() == 13);
}

// A frame of 200 by 100 at scale 1 with no nodes.
ResolvedFrame BareFrame() {
  ResolvedFrame frame;
  frame.scale = 1;
  frame.content = {0, 0, 200, 100};
  return frame;
}

// A node that shows all of its `box`.
solibre::display::ResolvedNode ShownNode(std::uint32_t id, app::NodeKind kind,
                                         PixelRect box) {
  solibre::display::ResolvedNode shown;
  shown.id = id;
  shown.kind = kind;
  shown.device = box;
  shown.visible = box;
  return shown;
}

// A frame with a scroll 1 at (10, 10) of 100 by 80 holding a list 2 at (20, 20)
// of 60 by 40, a box 3 over the same place, a scroll 4 at (150, 10) of 40 by 40
// and a scroll 5 that is not drawn.
ResolvedFrame ScrollsFrame() {
  ResolvedFrame frame = BareFrame();
  frame.nodes = {ShownNode(0, app::NodeKind::kBox, frame.content),
                 ShownNode(1, app::NodeKind::kScroll, {10, 10, 100, 80}),
                 ShownNode(2, app::NodeKind::kList, {20, 20, 60, 40}),
                 ShownNode(3, app::NodeKind::kBox, {20, 20, 60, 40}),
                 ShownNode(4, app::NodeKind::kScroll, {150, 10, 40, 40}),
                 ShownNode(5, app::NodeKind::kScroll, {10, 10, 100, 80})};
  frame.nodes.at(5).visible = {};
  return frame;
}

using Targets = std::vector<std::uint32_t>;

// Covers: toolkit-demo R38: the scrolls and lists under the pointer, innermost
// first.
void TestTheScrollTargetsAreTheScrollsAndListsUnderThePointerInnermostFirst() {
  const ResolvedFrame frame = ScrollsFrame();
  Interaction interaction(1);
  Expect(interaction.ScrollTargets(frame).empty());
  (void)interaction.OnPointer(At(worker::PointerKind::kMotion, 30, 30), frame);
  Expect(interaction.ScrollTargets(frame) == (Targets{2, 1}));
  (void)interaction.OnPointer(At(worker::PointerKind::kMotion, 15, 15), frame);
  Expect(interaction.ScrollTargets(frame) == (Targets{1}));
  (void)interaction.OnPointer(At(worker::PointerKind::kMotion, 160, 20), frame);
  Expect(interaction.ScrollTargets(frame) == (Targets{4}));
  (void)interaction.OnPointer(At(worker::PointerKind::kMotion, 140, 95), frame);
  Expect(interaction.ScrollTargets(frame).empty());
}

void TestTheScrollTargetsFollowEveryKindOfPointerEventAndEndAtItsLeave() {
  const ResolvedFrame frame = ScrollsFrame();
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kEnter, 30, 30), frame);
  Expect(interaction.ScrollTargets(frame) == (Targets{2, 1}));
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 160, 20), frame);
  Expect(interaction.ScrollTargets(frame) == (Targets{4}));
  (void)interaction.OnPointer(At(worker::PointerKind::kRelease, 15, 15), frame);
  Expect(interaction.ScrollTargets(frame) == (Targets{1}));
  (void)interaction.OnPointer(At(worker::PointerKind::kLeave, 15, 15), frame);
  Expect(interaction.ScrollTargets(frame).empty());
}

void TestTheScrollTargetsUseTheFractionOfAPoint() {
  const ResolvedFrame frame = ScrollsFrame();
  Interaction interaction(1);
  // 9.99 units is left of the scroll at 10; 10.0 is in it.
  (void)interaction.OnPointer(
      AtPoints(worker::PointerKind::kMotion, 9 * 256 + 255, 20 * 256), frame);
  Expect(interaction.ScrollTargets(frame).empty());
  (void)interaction.OnPointer(
      AtPoints(worker::PointerKind::kMotion, 10 * 256, 20 * 256), frame);
  Expect(interaction.ScrollTargets(frame) == (Targets{1}));
}

// Covers: toolkit-demo R41: a move of the focus asks that the node it moved to
// be shown.
void TestAMoveOfTheFocusAsksToRevealTheNodeItMovedTo() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(interaction.OnKey(Key(keys::kTab), frame).reveal ==
         std::optional<std::uint32_t>(9));
  Expect(!interaction.OnKey(Key(keys::kTab, false), frame).reveal.has_value());
  Expect(interaction.OnKey(Key(keys::kTab), frame).reveal ==
         std::optional<std::uint32_t>(13));
  (void)interaction.OnKey(Key(keys::kShiftLeft), frame);
  Expect(interaction.OnKey(Key(keys::kTab), frame).reveal ==
         std::optional<std::uint32_t>(9));
}

void TestAPressThatFocusesAFieldAsksToRevealItButAPressOnItAgainDoesNot() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(interaction.OnPointer(At(worker::PointerKind::kPress, 20, 80), frame)
             .reveal == std::optional<std::uint32_t>(13));
  (void)interaction.OnPointer(At(worker::PointerKind::kRelease, 20, 80), frame);
  Expect(!interaction.OnPointer(At(worker::PointerKind::kPress, 25, 80), frame)
              .reveal.has_value());
  Expect(!interaction.OnPointer(At(worker::PointerKind::kPress, 25, 20), frame)
              .reveal.has_value());
}

void TestTheFirstFieldTakenWithTheKeyboardFocusIsRevealed() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(interaction.OnFocus(true, frame).reveal ==
         std::optional<std::uint32_t>(13));
  Expect(!interaction.OnFocus(false, frame).reveal.has_value());
  Expect(!interaction.OnFocus(true, frame).reveal.has_value());
}

void TestAFocusThatStaysDoesNotAskToRevealAnything() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnKey(Key(keys::kTab), frame);
  Expect(!interaction.OnKey(Key(keys::kTab, false), frame).reveal.has_value());
  Expect(!interaction.OnPointer(At(worker::PointerKind::kMotion, 5, 5), frame)
              .reveal.has_value());
}

// ----- The scroll bar's band (R72 to R75).

using solibre::display::BarCall;
using BarKind = BarCall::Kind;
using Bars = std::vector<BarKind>;

// A frame with a scroll 1 at (10, 10) of 100 by 80 whose bar has a band of
// 12 by 80 at its right edge and a thumb of 8 by 30 at (100, 20), a region 3
// at (90, 30) of 30 by 20 that the band is over, a region 4 at (15, 15) of 20
// by 20, a field 5 at (15, 60) of 60 by 20 and a scroll 7 at (90, 25) of 40 by
// 40 that has no band.
ResolvedFrame BarFrame() {
  ResolvedFrame frame = BareFrame();
  frame.nodes = {ShownNode(0, app::NodeKind::kBox, frame.content),
                 ShownNode(1, app::NodeKind::kScroll, {10, 10, 100, 80}),
                 ShownNode(3, app::NodeKind::kRegion, {90, 30, 30, 20}),
                 ShownNode(4, app::NodeKind::kRegion, {15, 15, 20, 20}),
                 ShownNode(5, app::NodeKind::kField, {15, 60, 60, 20}),
                 ShownNode(7, app::NodeKind::kScroll, {90, 25, 40, 40})};
  frame.nodes.at(1).band = {98, 10, 12, 80};
  frame.nodes.at(1).thumb = {100, 20, 8, 30};
  return frame;
}

Bars Kinds(const Effects &effects) {
  Bars kinds;
  for (const BarCall &call : effects.bars) {
    kinds.push_back(call.kind);
  }
  return kinds;
}

Effects Move(Interaction &interaction, const ResolvedFrame &frame, int x,
             int y) {
  return interaction.OnPointer(At(worker::PointerKind::kMotion, x, y), frame);
}

Effects Press(Interaction &interaction, const ResolvedFrame &frame, int x,
              int y, worker::Button button = worker::Button::kLeft) {
  return interaction.OnPointer(At(worker::PointerKind::kPress, x, y, button),
                               frame);
}

Effects Release(Interaction &interaction, const ResolvedFrame &frame, int x,
                int y, worker::Button button = worker::Button::kLeft) {
  return interaction.OnPointer(At(worker::PointerKind::kRelease, x, y, button),
                               frame);
}

// Covers: toolkit-demo R73: no node under the band is hovered while the
// pointer is in it, whether the bar shows or not, and the scroller is told when
// the pointer comes and goes.
void TestTheBandTakesTheHoverFromTheNodesUnderIt() {
  const ResolvedFrame frame = BarFrame();
  Interaction interaction(1);
  Expect(Kinds(Move(interaction, frame, 91, 35)).empty());
  Expect(interaction.Hovered() == 3);
  const Effects in = Move(interaction, frame, 100, 35);
  Expect(Kinds(in) == (Bars{BarKind::kOver}));
  Expect(in.bars.at(0).node == 1);
  Expect(!interaction.Hovered().has_value());
  Expect(Kinds(Move(interaction, frame, 102, 36)).empty());
  const Effects out = Move(interaction, frame, 91, 35);
  Expect(Kinds(out) == (Bars{BarKind::kLeave}));
  Expect(out.bars.at(0).node == 1);
  Expect(interaction.Hovered() == 3);
}

void TestTheThumbIsHoveredWhileThePointerIsOverItAndNoPressHolds() {
  const ResolvedFrame frame = BarFrame();
  Interaction interaction(1);
  Expect(!interaction.ThumbHovered(1, false));
  Expect(Move(interaction, frame, 104, 30).redraw);
  Expect(interaction.ThumbHovered(1, false));
  Expect(Move(interaction, frame, 104, 70).redraw);
  Expect(!interaction.ThumbHovered(1, false));
  (void)Move(interaction, frame, 104, 30);
  (void)Press(interaction, frame, 104, 30);
  // A press holds: the thumb has its pressed colour, not its hover one.
  Expect(!interaction.ThumbHovered(1, false));
}

// Covers: toolkit-demo R73, R74: a left press on the thumb begins a drag, and
// the pointer's motion goes to it wherever it is, until the release.
void TestALeftPressOnTheThumbDragsItWhereverThePointerGoes() {
  const ResolvedFrame frame = BarFrame();
  Interaction interaction(1);
  (void)Press(interaction, frame, 20, 70);
  (void)Release(interaction, frame, 20, 70);
  Expect(interaction.Focused() == 5);
  (void)Move(interaction, frame, 104, 30);
  const Effects pressed = Press(interaction, frame, 104, 30);
  Expect(Kinds(pressed) == (Bars{BarKind::kDragBegin}));
  Expect(pressed.bars.at(0).node == 1 && pressed.bars.at(0).y == 30);
  Expect(pressed.redraw);
  Expect(pressed.events.empty());
  Expect(interaction.Focused() == 5);
  Expect(!interaction.Hovered().has_value());
  const Effects dragged = Move(interaction, frame, 300, 400);
  Expect(Kinds(dragged) == (Bars{BarKind::kDragTo}));
  Expect(dragged.bars.at(0).node == 1 && dragged.bars.at(0).y == 400);
  const Effects released = Release(interaction, frame, 300, 400);
  Expect(Kinds(released) == (Bars{BarKind::kDragEnd, BarKind::kLeave}));
  Expect(released.redraw);
  // The press is over: the pointer is not in the band any more.
  Expect(Kinds(Move(interaction, frame, 104, 30)) == (Bars{BarKind::kOver}));
}

void TestALeftPressInTheTrackAboveOrBelowTheThumbBeginsAPageAndFollowsThePointer() {
  const ResolvedFrame frame = BarFrame();
  Interaction interaction(1);
  (void)Move(interaction, frame, 104, 70);
  const Effects below = Press(interaction, frame, 104, 70);
  Expect(Kinds(below) == (Bars{BarKind::kPageBegin}));
  Expect(below.bars.at(0).y == 70);
  Expect(Kinds(Move(interaction, frame, 104, 80)) == (Bars{BarKind::kPageTo}));
  Expect(Kinds(Release(interaction, frame, 104, 80)) ==
         (Bars{BarKind::kPageEnd}));
  const Effects above = Press(interaction, frame, 104, 15);
  Expect(Kinds(above) == (Bars{BarKind::kPageBegin}));
  Expect(above.bars.at(0).y == 15);
  (void)Release(interaction, frame, 104, 15);
}

// Covers: toolkit-demo R73: a press of another button than the left does
// nothing there.
void TestAPressOfAnotherButtonInTheBandDoesNothing() {
  const ResolvedFrame frame = BarFrame();
  Interaction interaction(1);
  (void)Move(interaction, frame, 104, 35);
  const Effects right =
      Press(interaction, frame, 104, 35, worker::Button::kRight);
  Expect(right.bars.empty() && right.events.empty() && !right.redraw);
  const Effects up =
      Release(interaction, frame, 104, 35, worker::Button::kRight);
  Expect(up.bars.empty() && up.events.empty());
  const Effects middle =
      Press(interaction, frame, 104, 35, worker::Button::kMiddle);
  Expect(middle.bars.empty() && middle.events.empty());
  (void)Release(interaction, frame, 104, 35, worker::Button::kMiddle);
  Expect(Kinds(Press(interaction, frame, 104, 35)) ==
         (Bars{BarKind::kDragBegin}));
}

// Covers: toolkit-demo R73: a press that began outside the band keeps the
// pointer until its release, the band taking none of it.
void TestAPressThatBeganOutsideTheBandKeepsThePointerUntilItsRelease() {
  const ResolvedFrame frame = BarFrame();
  Interaction interaction(1);
  const Effects pressed = Press(interaction, frame, 95, 35);
  Expect(pressed.events.size() == 1);
  // The pointer goes into the band: nothing is told of it, and the region
  // that was pressed still has the pointer.
  Expect(Kinds(Move(interaction, frame, 104, 35)).empty());
  Expect(interaction.States(3).pressed);
  Expect(!interaction.ThumbHovered(1, false));
  const Effects released = Release(interaction, frame, 104, 35);
  Expect(released.events.size() == 2);
  // Once it is over, the band has the pointer again.
  Expect(Kinds(released) == (Bars{BarKind::kOver}));
  Expect(Kinds(Press(interaction, frame, 104, 35)) ==
         (Bars{BarKind::kDragBegin}));
}

void TestAPressOnNothingAlsoKeepsThePointerFromTheBand() {
  const ResolvedFrame frame = BarFrame();
  Interaction interaction(1);
  (void)Press(interaction, frame, 150, 95);
  Expect(Kinds(Move(interaction, frame, 104, 35)).empty());
  Expect(Kinds(Release(interaction, frame, 104, 35)) == (Bars{BarKind::kOver}));
  // A second button pressed while the first holds is part of the same hold.
  (void)Move(interaction, frame, 150, 95);
  (void)Press(interaction, frame, 150, 95);
  (void)Press(interaction, frame, 150, 95, worker::Button::kRight);
  (void)Release(interaction, frame, 150, 95);
  Expect(Kinds(Move(interaction, frame, 104, 35)).empty());
  (void)Release(interaction, frame, 104, 35, worker::Button::kRight);
  Expect(Kinds(Move(interaction, frame, 106, 36)).empty());
  Expect(Kinds(Press(interaction, frame, 104, 35)) ==
         (Bars{BarKind::kDragBegin}));
}

void TestALeaveDuringADragKeepsTheDragAndABarPressTakesNoOtherPress() {
  const ResolvedFrame frame = BarFrame();
  Interaction interaction(1);
  (void)Press(interaction, frame, 104, 30);
  const Effects left =
      interaction.OnPointer(At(worker::PointerKind::kLeave, 300, 400), frame);
  Expect(left.bars.empty());
  Expect(Kinds(Move(interaction, frame, 300, 410)) == (Bars{BarKind::kDragTo}));
  // Another button during the drag changes nothing.
  Expect(
      Press(interaction, frame, 300, 410, worker::Button::kRight).bars.empty());
  Expect(Release(interaction, frame, 300, 410, worker::Button::kRight)
             .bars.empty());
  Expect(Kinds(Move(interaction, frame, 300, 420)) == (Bars{BarKind::kDragTo}));
  Expect(Kinds(Release(interaction, frame, 300, 420)).front() ==
         BarKind::kDragEnd);
}

void TestARemovedNodeEndsItsBarPressAndForgetsItsHover() {
  const ResolvedFrame frame = BarFrame();
  Interaction interaction(1);
  (void)Press(interaction, frame, 104, 30);
  interaction.Retain([](NodeId id) {
    return id == 1 ? NodeState::kGone : NodeState::kEnabled;
  });
  Expect(Kinds(Move(interaction, frame, 300, 400)).empty());
  Expect(Release(interaction, frame, 300, 400).bars.empty());
  Interaction other(1);
  (void)Move(other, frame, 104, 30);
  other.Retain([](NodeId id) {
    return id == 1 ? NodeState::kGone : NodeState::kEnabled;
  });
  Expect(!other.ThumbHovered(1, false));
  Expect(Kinds(Move(other, frame, 91, 35)).empty());
}

// Covers: toolkit-demo R73: a scroll event over the band is its node's, before
// any node under it.
void TestAScrollOverTheBandIsForItsNodeBeforeTheOnesUnderIt() {
  const ResolvedFrame frame = BarFrame();
  Interaction interaction(1);
  (void)Move(interaction, frame, 95, 35);
  Expect(interaction.ScrollTargets(frame) == (Targets{7, 1}));
  (void)Move(interaction, frame, 104, 35);
  Expect(interaction.ScrollTargets(frame) == (Targets{1, 7}));
}

void TestTabMovesTheFocusInTreeOrderAndWraps() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  const Effects first = interaction.OnKey(Key(keys::kTab), frame);
  Expect(first.taken);
  Expect(first.redraw);
  Expect(interaction.Focused() == 9);
  (void)interaction.OnKey(Key(keys::kTab, false), frame);
  (void)interaction.OnKey(Key(keys::kTab), frame);
  Expect(interaction.Focused() == 13);
  (void)interaction.OnKey(Key(keys::kTab), frame);
  Expect(interaction.Focused() == 15);
  (void)interaction.OnKey(Key(keys::kTab), frame);
  Expect(interaction.Focused() == 9);
}

void TestShiftTabAndIsoLeftTabMoveTheFocusBackAndWrap() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnKey(Key(keys::kShiftLeft), frame);
  Expect(interaction.OnKey(Key(keys::kTab), frame).taken);
  Expect(interaction.Focused() == 15);
  (void)interaction.OnKey(Key(keys::kTab), frame);
  Expect(interaction.Focused() == 13);
  (void)interaction.OnKey(Key(keys::kShiftLeft, false), frame);
  Expect(interaction.OnKey(Key(keys::kIsoLeftTab), frame).taken);
  Expect(interaction.Focused() == 9);
}

void TestAKeyClickCountsOneAndStartsAgain() {
  ClickRig rig;
  Expect(rig.Click(110, 70, 1000 * kMs) == Counted({9, 1}));
  (void)rig.interaction.OnFocus(true, rig.frame);
  // Tab from the first field to the button 9, then Space: a click with no
  // input time.
  (void)rig.interaction.OnKey(Key(keys::kTab), rig.frame);
  (void)rig.interaction.OnKey(Key(keys::kTab), rig.frame);
  Expect(rig.interaction.Focused() == 9);
  (void)rig.interaction.OnKey(Key(keys::kSpace), rig.frame);
  const Effects up = rig.interaction.OnKey(Key(keys::kSpace, false), rig.frame);
  Expect(up.events.size() == 2);
  Expect(up.events.at(1).kind == RegionKind::kClicked);
  Expect(up.events.at(1).count == 1);
  Expect(rig.Click(110, 70, 1100 * kMs) == Counted({9, 1}));
}

void TestEitherShiftKeyAndOnlyWhileHeldMakesTabGoBack() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnKey(Key(keys::kShiftRight), frame);
  (void)interaction.OnKey(Key(keys::kTab), frame);
  Expect(interaction.Focused() == 15);
  (void)interaction.OnKey(Key(keys::kShiftRight, false), frame);
  (void)interaction.OnKey(Key(keys::kTab), frame);
  Expect(interaction.Focused() == 9);
}

void TestLosingKeyboardFocusClearsTheModifiers() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnKey(Key(keys::kShiftLeft), frame);
  (void)interaction.OnFocus(true, frame);
  (void)interaction.OnFocus(false, frame);
  (void)interaction.OnFocus(true, frame);
  const std::optional<std::uint32_t> was = interaction.Focused();
  (void)interaction.OnKey(Key(keys::kTab), frame);
  Expect(was == 13);
  Expect(interaction.Focused() == 15);
}

void TestTabIsLeftToTheAppWhenNothingIsFocusable() {
  Fixture fixture;
  fixture.SetButton(9, false);
  fixture.SetField(13, 10, 70, 60, 20, false);
  fixture.SetButtonAt(15, 170, 40, 20, 15, false);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  const Effects effects = interaction.OnKey(Key(keys::kTab), frame);
  Expect(!effects.taken);
  Expect(!interaction.Focused().has_value());
  Expect(!interaction.OnKey(Key(keys::kTab, false), frame).taken);
}

void TestTheModifierKeysAndOtherKeysGoToTheApp() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(!interaction.OnKey(Key(keys::kShiftLeft), frame).taken);
  Expect(!interaction.OnKey(Key(keys::kControlRight), frame).taken);
  Expect(!interaction.OnKey(Key(0xffbe), frame).taken);
  Expect(!interaction.OnKey(Key(0xffbe, false), frame).taken);
}

void TestTheReleaseOfATakenKeyIsTakenAndOnlyOnce() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnKey(Key(keys::kTab), frame);
  Expect(interaction.OnKey(Key(keys::kTab, false), frame).taken);
  Expect(!interaction.OnKey(Key(keys::kTab, false), frame).taken);
}

void TestTheFirstFieldTakesTheFocusWhenTheWindowFirstGainsKeyboardFocus() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  const Effects gained = interaction.OnFocus(true, frame);
  Expect(gained.redraw);
  Expect(interaction.Focused() == 13);
  Expect(interaction.KeyboardFocus());
  // Later, the focus is where it was left.
  (void)interaction.OnKey(Key(keys::kTab), frame);
  (void)interaction.OnFocus(false, frame);
  (void)interaction.OnFocus(true, frame);
  Expect(interaction.Focused() == 15);
}

void TestAWindowWithNoFieldGainsKeyboardFocusWithNoFocusedControl() {
  Fixture fixture;
  fixture.SetField(13, 10, 70, 60, 20, false);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnFocus(true, frame);
  Expect(!interaction.Focused().has_value());
}

void TestAFirstFocusWaitsForTheFirstFrame() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  const ResolvedFrame none;
  Interaction interaction(1);
  (void)interaction.OnFocus(true, none);
  Expect(!interaction.Focused().has_value());
  Expect(interaction.OnFrame(frame).redraw);
  Expect(interaction.Focused() == 13);
  Expect(!interaction.OnFrame(frame).redraw);
}

void TestARemovedOrDisabledFocusLeavesNoFocusUntilTabOrAPress() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction removed(1);
  (void)removed.OnKey(Key(keys::kTab), frame);
  removed.Retain(Says(9, NodeState::kGone));
  Expect(!removed.Focused().has_value());
  (void)removed.OnKey(Key(keys::kTab), frame);
  Expect(removed.Focused() == 9);
  Interaction disabled(1);
  (void)disabled.OnKey(Key(keys::kTab), frame);
  disabled.Retain(Says(9, NodeState::kDisabled));
  Expect(!disabled.Focused().has_value());
}

// The events of a key as `region:kind` pairs.
Wanted KeyPairs(const Effects &effects) { return Pairs(effects); }

// A window whose focus is button 9, by Tab.
void FocusTheButton(Interaction &interaction, const ResolvedFrame &frame) {
  (void)interaction.OnKey(Key(keys::kTab), frame);
  (void)interaction.OnKey(Key(keys::kTab, false), frame);
  Expect(interaction.Focused() == 9);
}

void TestSpaceOnAFocusedButtonPressesItUntilTheKeyIsReleased() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  FocusTheButton(interaction, frame);
  const Effects down = interaction.OnKey(Key(keys::kSpace), frame);
  Expect(down.taken);
  Expect(KeyPairs(down) == Wanted{{9, RegionKind::kPressed}});
  Expect(interaction.States(9).pressed);
  const Effects up = interaction.OnKey(Key(keys::kSpace, false), frame);
  Expect(up.taken);
  Expect(KeyPairs(up) ==
         Wanted{{9, RegionKind::kReleased}, {9, RegionKind::kClicked}});
  Expect(!interaction.States(9).pressed);
}

void TestEnterAndKeypadEnterPressAFocusedButtonToo() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  FocusTheButton(interaction, frame);
  for (const std::uint32_t key : {keys::kReturn, keys::kKeypadEnter}) {
    Expect(KeyPairs(interaction.OnKey(Key(key), frame)) ==
           Wanted{{9, RegionKind::kPressed}});
    Expect(KeyPairs(interaction.OnKey(Key(key, false), frame)) ==
           Wanted{{9, RegionKind::kReleased}, {9, RegionKind::kClicked}});
  }
}

void TestAHeldKeysRepeatIsTakenAndPressesNothingMore() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  FocusTheButton(interaction, frame);
  (void)interaction.OnKey(Key(keys::kSpace), frame);
  const Effects repeat = interaction.OnKey(Key(keys::kSpace), frame);
  Expect(repeat.taken);
  Expect(repeat.events.empty());
}

void TestSpaceWithNoFocusedButtonGoesToTheApp() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(!interaction.OnKey(Key(keys::kSpace), frame).taken);
  Expect(!interaction.OnKey(Key(keys::kSpace, false), frame).taken);
  Expect(!interaction.OnKey(Key(keys::kReturn), frame).taken);
}

void TestTheFocusLeavingBeforeTheReleaseEndsThePressWithNoClick() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  FocusTheButton(interaction, frame);
  (void)interaction.OnKey(Key(keys::kSpace), frame);
  const Effects moved = interaction.OnKey(Key(keys::kTab), frame);
  Expect(KeyPairs(moved) == Wanted{{9, RegionKind::kReleased}});
  Expect(!interaction.States(9).pressed);
  const Effects up = interaction.OnKey(Key(keys::kSpace, false), frame);
  Expect(up.taken);
  Expect(up.events.empty());
}

void TestAPressOnAFieldMovesTheFocusAndEndsAKeyPressToo() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  FocusTheButton(interaction, frame);
  (void)interaction.OnKey(Key(keys::kSpace), frame);
  Expect(KeyPairs(interaction.OnPointer(At(worker::PointerKind::kPress, 20, 80),
                                        frame)) ==
         Wanted{{9, RegionKind::kReleased}});
}

void TestLosingKeyboardFocusBeforeTheReleaseEndsThePressWithNoClick() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  FocusTheButton(interaction, frame);
  (void)interaction.OnKey(Key(keys::kSpace), frame);
  const Effects lost = interaction.OnFocus(false, frame);
  Expect(KeyPairs(lost) == Wanted{{9, RegionKind::kReleased}});
  Expect(interaction.OnKey(Key(keys::kSpace, false), frame).events.empty());
}

void TestARemovedOrDisabledButtonSendsNothingMoreForAKeyPress() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  for (const NodeState state : {NodeState::kGone, NodeState::kDisabled}) {
    Interaction interaction(1);
    FocusTheButton(interaction, frame);
    (void)interaction.OnKey(Key(keys::kSpace), frame);
    interaction.Retain(Says(9, state));
    const Effects up = interaction.OnKey(Key(keys::kSpace, false), frame);
    Expect(up.taken);
    Expect(up.events.empty());
  }
}

void TestEnterOnAFocusedFieldSubmitsItAndTakesTheKey() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Gain(interaction, frame);
  const Effects down = interaction.OnKey(Key(keys::kReturn), frame);
  Expect(down.taken);
  Expect(down.events.empty());
  Expect(down.submitted.size() == 1);
  Expect(down.submitted.at(0).window == 1);
  Expect(down.submitted.at(0).node == 13);
  const Effects up = interaction.OnKey(Key(keys::kReturn, false), frame);
  Expect(up.taken);
  Expect(up.submitted.empty());
}

void TestOtherKeysOnAFocusedFieldOrButtonGoToTheApp() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Gain(interaction, frame);
  Expect(!interaction.OnKey(Key(0xffbe), frame).taken);
  (void)interaction.OnKey(Key(keys::kTab), frame);
  (void)interaction.OnKey(Key(keys::kTab), frame);
  Expect(interaction.Focused() == 9);
  Expect(!interaction.OnKey(Key(0xffbe), frame).taken);
}

// A key with its text.
KeyInput Typed(std::uint32_t keysym, std::string_view text) {
  return {keysym, text, true};
}

using KeyTable = std::vector<std::pair<std::uint32_t, TextCommand>>;

// The keys that edit a field and a text area alike, with no modifier held.
KeyTable EditingKeys() {
  return {{keys::kLeft, TextCommand::kLeft},
          {keys::kRight, TextCommand::kRight},
          {keys::kHome, TextCommand::kLineStart},
          {keys::kEnd, TextCommand::kLineEnd},
          {keys::kBackSpace, TextCommand::kBackspace},
          {keys::kDelete, TextCommand::kDelete}};
}

// Checks that each key is taken and is the one field edit of its command.
void ExpectEachKeyIsTheEdit(Interaction &interaction,
                            const ResolvedFrame &frame, const KeyTable &table) {
  for (const auto &[keysym, field_key] : table) {
    const Effects effects = interaction.OnKey(Key(keysym), frame);
    Expect(effects.taken);
    Expect(effects.edits.size() == 1);
    Expect(effects.edits.at(0).key == field_key);
  }
}

void TestFieldKeysOnAFocusedFieldAreTakenAndBecomeEdits() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Gain(interaction, frame);
  for (const auto &[keysym, field_key] : EditingKeys()) {
    const Effects effects = interaction.OnKey(Key(keysym), frame);
    Expect(effects.taken);
    Expect(effects.events.empty());
    Expect(effects.edits.size() == 1);
    Expect(effects.edits.at(0).kind == FieldEdit::Kind::kKey);
    Expect(effects.edits.at(0).node == 13);
    Expect(effects.edits.at(0).key == field_key);
    Expect(!effects.edits.at(0).shift);
    Expect(interaction.OnKey(Key(keysym, false), frame).taken);
  }
}

void TestShiftAltAndSuperSelectTheEditsKeyAndShift() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Gain(interaction, frame);
  (void)interaction.OnKey(Key(keys::kShiftLeft), frame);
  Effects effects = interaction.OnKey(Key(keys::kLeft), frame);
  Expect(effects.edits.at(0).shift);
  (void)interaction.OnKey(Key(keys::kShiftLeft, false), frame);
  (void)interaction.OnKey(Key(keys::kAltRight), frame);
  ExpectEachKeyIsTheEdit(interaction, frame,
                         {{keys::kLeft, TextCommand::kWordLeft},
                          {keys::kRight, TextCommand::kWordRight},
                          {keys::kBackSpace, TextCommand::kWordBackspace},
                          {keys::kDelete, TextCommand::kWordDelete}});
  (void)interaction.OnKey(Key(keys::kAltRight, false), frame);
  (void)interaction.OnKey(Key(keys::kSuperLeft), frame);
  ExpectEachKeyIsTheEdit(interaction, frame,
                         {{keys::kLeft, TextCommand::kLineStart},
                          {keys::kRight, TextCommand::kLineEnd},
                          {keys::kUp, TextCommand::kTextStart},
                          {keys::kDown, TextCommand::kTextEnd},
                          {keys::kLowerA, TextCommand::kSelectAll},
                          {keys::kUpperA, TextCommand::kSelectAll},
                          {keys::kLowerZ, TextCommand::kUndo}});
  (void)interaction.OnKey(Key(keys::kShiftLeft), frame);
  effects = interaction.OnKey(Key(keys::kUpperZ), frame);
  Expect(effects.edits.at(0).key == TextCommand::kRedo);
  Expect(effects.edits.at(0).shift);
}

void TestEitherSuperKeyAndEitherAltKeyCountAndAltGrAndMetaDoNot() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Gain(interaction, frame);
  (void)interaction.OnKey(Key(keys::kSuperRight), frame);
  Expect(interaction.OnKey(Key(keys::kLowerA), frame).edits.size() == 1);
  (void)interaction.OnKey(Key(keys::kSuperRight, false), frame);
  (void)interaction.OnKey(Key(keys::kAltLeft), frame);
  Expect(interaction.OnKey(Key(keys::kLeft), frame).edits.at(0).key ==
         TextCommand::kWordLeft);
  (void)interaction.OnKey(Key(keys::kAltLeft, false), frame);
  (void)interaction.OnKey(Key(keys::kIsoLevel3Shift), frame);
  Expect(interaction.OnKey(Key(keys::kLeft), frame).edits.at(0).key ==
         TextCommand::kLeft);
  (void)interaction.OnKey(Key(keys::kIsoLevel3Shift, false), frame);
  (void)interaction.OnKey(Key(keys::kMetaLeft), frame);
  Expect(interaction.OnKey(Key(keys::kLeft), frame).edits.at(0).key ==
         TextCommand::kLeft);
}

void TestAControlCombinationIsNotTakenAndGoesToTheApp() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Gain(interaction, frame);
  (void)interaction.OnKey(Key(keys::kControlRight), frame);
  for (const std::uint32_t keysym :
       {keys::kLeft, keys::kBackSpace, keys::kLowerA, keys::kLowerZ}) {
    const Effects effects = interaction.OnKey(Key(keysym), frame);
    Expect(!effects.taken);
    Expect(effects.edits.empty());
  }
}

void TestTypedTextWithSuperOrAltHeldIsNotInserted() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Gain(interaction, frame);
  (void)interaction.OnKey(Key(keys::kSuperLeft), frame);
  Expect(interaction.OnKey(Typed(keys::kLowerA + 1, "b"), frame).edits.empty());
  (void)interaction.OnKey(Key(keys::kSuperLeft, false), frame);
  (void)interaction.OnKey(Key(keys::kAltLeft), frame);
  Expect(interaction.OnKey(Typed(keys::kLowerA + 1, "b"), frame).edits.empty());
}

void TestPrintableTextOnAFocusedFieldIsInsertedAndTaken() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Gain(interaction, frame);
  const Effects effects = interaction.OnKey(Typed(keys::kLowerA, "a"), frame);
  Expect(effects.taken);
  Expect(effects.edits.size() == 1);
  Expect(effects.edits.at(0).kind == FieldEdit::Kind::kInsert);
  Expect(effects.edits.at(0).node == 13);
  Expect(effects.edits.at(0).text == "a");
  Expect(interaction.OnKey(Key(keys::kLowerA, false), frame).taken);
  Expect(interaction.OnKey(Typed(0xe9, "é"), frame).edits.at(0).text == "é");
}

void TestKeysThatAreNeitherTextNorFieldKeysGoToTheApp() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Gain(interaction, frame);
  // Control with a letter, an escape, a function key, a key with no text.
  (void)interaction.OnKey(Key(keys::kControlLeft), frame);
  Expect(!interaction.OnKey(Typed(0x78, "\x18"), frame).taken);
  (void)interaction.OnKey(Key(keys::kControlLeft, false), frame);
  Expect(!interaction.OnKey(Typed(0xff1b, "\x1b"), frame).taken);
  Expect(!interaction.OnKey(Key(0xffbe), frame).taken);
  Expect(!interaction.OnKey(Typed(0xff51 + 1, ""), frame).taken);
}

void TestFieldKeysAndTextAreTheAppsWhenNoFieldIsFocused() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(!interaction.OnKey(Key(keys::kLeft), frame).taken);
  Expect(!interaction.OnKey(Typed(keys::kLowerA, "a"), frame).taken);
  FocusTheButton(interaction, frame);
  const Effects on_button = interaction.OnKey(Key(keys::kLeft), frame);
  Expect(!on_button.taken);
  Expect(on_button.edits.empty());
  Expect(!interaction.OnKey(Typed(keys::kLowerA, "a"), frame).taken);
}

void TestAPressOnAFieldIsAnEditAtItsPointAndAShiftPressSaysSo() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  const Effects press =
      interaction.OnPointer(At(worker::PointerKind::kPress, 20, 80), frame);
  Expect(press.events.empty());
  Expect(press.edits.size() == 1);
  Expect(press.edits.at(0).kind == FieldEdit::Kind::kPress);
  Expect(press.edits.at(0).node == 13);
  Expect(press.edits.at(0).x == 20);
  Expect(!press.edits.at(0).shift);
  (void)interaction.OnPointer(At(worker::PointerKind::kRelease, 20, 80), frame);
  (void)interaction.OnKey(Key(keys::kShiftRight), frame);
  Expect(interaction.OnPointer(At(worker::PointerKind::kPress, 30, 80), frame)
             .edits.at(0)
             .shift);
}

void TestMotionWithAFieldPressedDragsEvenOutsideItAndStopsAtTheRelease() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(interaction.OnPointer(At(worker::PointerKind::kMotion, 30, 80), frame)
             .edits.empty());
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 20, 80), frame);
  const Effects drag =
      interaction.OnPointer(At(worker::PointerKind::kMotion, 150, 5), frame);
  Expect(drag.edits.size() == 1);
  Expect(drag.edits.at(0).kind == FieldEdit::Kind::kDrag);
  Expect(drag.edits.at(0).node == 13);
  Expect(drag.edits.at(0).x == 150);
  (void)interaction.OnPointer(At(worker::PointerKind::kRelease, 20, 80), frame);
  Expect(interaction.OnPointer(At(worker::PointerKind::kMotion, 40, 80), frame)
             .edits.empty());
}

void TestAPressOnAButtonOrARegionMakesNoEdit() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(interaction.OnPointer(At(worker::PointerKind::kPress, 110, 70), frame)
             .edits.empty());
  Expect(interaction.OnPointer(At(worker::PointerKind::kMotion, 20, 80), frame)
             .edits.empty());
}

// Text areas, which the scene's trees don't hold yet: the fixture's frame
// with an enabled area 30 at (100, 80) of 80 by 20 whose scroll bar band is
// its right 5 pixels, and a disabled area 31 at (180, 0) of 20 by 10.
constexpr std::uint32_t kArea = 30;
constexpr std::uint32_t kDisabledArea = 31;

ResolvedNode AreaNode(std::uint32_t id, PixelRect box, bool enabled) {
  ResolvedNode node;
  node.id = id;
  node.kind = app::NodeKind::kTextArea;
  node.enabled = enabled;
  node.device = box;
  node.visible = box;
  node.clip = box;
  return node;
}

ResolvedFrame WithAreas(ResolvedFrame frame) {
  ResolvedNode area = AreaNode(kArea, {100, 80, 80, 20}, true);
  area.band = {175, 80, 5, 20};
  area.thumb = {175, 80, 5, 10};
  frame.nodes.push_back(area);
  frame.nodes.push_back(AreaNode(kDisabledArea, {180, 0, 20, 10}, false));
  return frame;
}

// The area focused by a press on it, and the pointer released.
void FocusTheArea(Interaction &interaction, const ResolvedFrame &frame) {
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 120, 90), frame);
  (void)interaction.OnPointer(At(worker::PointerKind::kRelease, 120, 90),
                              frame);
  Expect(interaction.Focused() == kArea);
}

// The one area edit of an effect, a failed check for another count.
AreaEdit OnlyAreaEdit(const Effects &effects) {
  Expect(effects.area_edits.size() == 1);
  return effects.area_edits.empty() ? AreaEdit{} : effects.area_edits.front();
}

void TestAPressOnAnEnabledTextAreaFocusesItAndGivesAPressEdit() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  const Effects effects = interaction.OnPointer(
      At(worker::PointerKind::kPress, 120, 90, worker::Button::kLeft, 7000),
      frame);
  Expect(interaction.Focused() == kArea);
  Expect(effects.events.empty() && effects.edits.empty());
  const AreaEdit edit = OnlyAreaEdit(effects);
  Expect(edit.kind == AreaEdit::Kind::kPress && edit.node == kArea);
  Expect(edit.x == 120 && edit.y == 90 && edit.time == 7000);
  Expect(!edit.shift);
}

void TestAPressWithShiftSaysSo() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  (void)interaction.OnKey(Key(keys::kShiftLeft), frame);
  const Effects effects =
      interaction.OnPointer(At(worker::PointerKind::kPress, 120, 90), frame);
  Expect(OnlyAreaEdit(effects).shift);
}

void TestMotionWithTheAreaPressedDragsAndTheReleaseEndsIt() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 120, 90), frame);
  const AreaEdit drag = OnlyAreaEdit(
      interaction.OnPointer(At(worker::PointerKind::kMotion, 50, 95), frame));
  Expect(drag.kind == AreaEdit::Kind::kDrag && drag.node == kArea);
  Expect(drag.x == 50 && drag.y == 95);
  const AreaEdit release = OnlyAreaEdit(
      interaction.OnPointer(At(worker::PointerKind::kRelease, 50, 95), frame));
  Expect(release.kind == AreaEdit::Kind::kRelease && release.node == kArea);
  Expect(interaction.OnPointer(At(worker::PointerKind::kMotion, 60, 95), frame)
             .area_edits.empty());
}

void TestADisabledTextAreaTakesNoPressAndNoFocus() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  const Effects effects =
      interaction.OnPointer(At(worker::PointerKind::kPress, 190, 5), frame);
  Expect(effects.area_edits.empty());
  Expect(interaction.Focused() != kDisabledArea);
}

void TestAPressOnTheAreasScrollBarIsTheBarsAndNotTheAreas() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  const Effects effects =
      interaction.OnPointer(At(worker::PointerKind::kPress, 177, 85), frame);
  Expect(effects.area_edits.empty());
  Expect(!effects.bars.empty() && effects.bars.back().node == kArea);
  Expect(effects.bars.back().kind == BarCall::Kind::kDragBegin);
  Expect(interaction.Focused() != kArea);
}

void TestTheAreaIsHoveredButNotOverItsScrollBar() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  (void)Move(interaction, frame, 120, 90);
  Expect(interaction.Hovered() == kArea);
  (void)Move(interaction, frame, 177, 90);
  Expect(!interaction.Hovered().has_value());
}

void TestTheCursorIsTheIBeamOverAFieldOrAnEnabledAreaAndTheArrowOtherwise() {
  using solibre::display::CursorOver;
  using Shape = worker::CursorShape;
  const ResolvedNode enabled = AreaNode(kArea, {0, 0, 10, 10}, true);
  const ResolvedNode disabled = AreaNode(kArea, {0, 0, 10, 10}, false);
  ResolvedNode field = enabled;
  field.kind = app::NodeKind::kField;
  ResolvedNode button = enabled;
  button.kind = app::NodeKind::kButton;
  Expect(CursorOver(&enabled) == Shape::kText);
  Expect(CursorOver(&field) == Shape::kText);
  Expect(CursorOver(&disabled) == Shape::kArrow);
  Expect(CursorOver(&button) == Shape::kArrow);
  Expect(CursorOver(nullptr) == Shape::kArrow);
}

void TestTextAreasAreScrollTargetsUnderThePointer() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  (void)Move(interaction, frame, 120, 90);
  Expect(interaction.ScrollTargets(frame) == std::vector<std::uint32_t>{kArea});
  (void)Move(interaction, frame, 177, 90);
  Expect(interaction.ScrollTargets(frame).front() == kArea);
  (void)Move(interaction, frame, 190, 5);
  Expect(interaction.ScrollTargets(frame) ==
         std::vector<std::uint32_t>{kDisabledArea});
}

void TestAWindowsFirstFocusGoesToItsFirstFieldOrTextArea() {
  ResolvedFrame only;
  only.scale = 1;
  only.nodes.push_back(AreaNode(kArea, {0, 0, 100, 100}, true));
  Interaction interaction(1);
  Gain(interaction, only);
  Expect(interaction.Focused() == kArea);
  ResolvedFrame disabled;
  disabled.scale = 1;
  disabled.nodes.push_back(AreaNode(kArea, {0, 0, 100, 100}, false));
  Interaction other(1);
  Gain(other, disabled);
  Expect(!other.Focused().has_value());
}

void TestAreaKeysOnAFocusedAreaAreTakenAndBecomeEdits() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  FocusTheArea(interaction, frame);
  KeyTable table = EditingKeys();
  table.insert(table.end(), {{keys::kUp, TextCommand::kUp},
                             {keys::kDown, TextCommand::kDown},
                             {keys::kPageUp, TextCommand::kPageUp},
                             {keys::kPageDown, TextCommand::kPageDown}});
  for (const auto &[keysym, command] : table) {
    const Effects effects = interaction.OnKey(Key(keysym), frame);
    Expect(effects.taken && effects.edits.empty());
    const AreaEdit edit = OnlyAreaEdit(effects);
    Expect(edit.kind == AreaEdit::Kind::kKey && edit.node == kArea);
    Expect(edit.key == command && !edit.shift);
    // A key's repeat and its release are the worker's too.
    Expect(interaction.OnKey(Key(keysym), frame).taken);
    Expect(interaction.OnKey(Key(keysym, false), frame).taken);
  }
}

void TestSuperAltAndShiftSelectTheAreasKey() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  FocusTheArea(interaction, frame);
  (void)interaction.OnKey(Key(keys::kSuperRight), frame);
  Expect(OnlyAreaEdit(interaction.OnKey(Key(keys::kUp), frame)).key ==
         TextCommand::kTextStart);
  Expect(OnlyAreaEdit(interaction.OnKey(Key(keys::kLowerA), frame)).key ==
         TextCommand::kSelectAll);
  Expect(OnlyAreaEdit(interaction.OnKey(Key(keys::kLowerZ), frame)).key ==
         TextCommand::kUndo);
  (void)interaction.OnKey(Key(keys::kShiftLeft), frame);
  const AreaEdit redo =
      OnlyAreaEdit(interaction.OnKey(Key(keys::kUpperZ), frame));
  Expect(redo.key == TextCommand::kRedo && redo.shift);
  (void)interaction.OnKey(Key(keys::kShiftLeft, false), frame);
  (void)interaction.OnKey(Key(keys::kSuperRight, false), frame);
  (void)interaction.OnKey(Key(keys::kAltLeft), frame);
  Expect(OnlyAreaEdit(interaction.OnKey(Key(keys::kLeft), frame)).key ==
         TextCommand::kWordLeft);
  Expect(OnlyAreaEdit(interaction.OnKey(Key(keys::kBackSpace), frame)).key ==
         TextCommand::kWordBackspace);
  (void)interaction.OnKey(Key(keys::kAltLeft, false), frame);
  (void)interaction.OnKey(Key(keys::kShiftLeft), frame);
  Expect(OnlyAreaEdit(interaction.OnKey(Key(keys::kDown), frame)).shift);
}

void TestEnterAndTabInsertTextInAnAreaAndItNeverSubmits() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  FocusTheArea(interaction, frame);
  Effects effects = interaction.OnKey(Key(keys::kReturn), frame);
  Expect(effects.taken && effects.submitted.empty());
  AreaEdit edit = OnlyAreaEdit(effects);
  Expect(edit.kind == AreaEdit::Kind::kInsert && edit.text == "\n");
  Expect(OnlyAreaEdit(interaction.OnKey(Key(keys::kKeypadEnter), frame)).text ==
         "\n");
  effects = interaction.OnKey(Key(keys::kTab), frame);
  Expect(effects.taken);
  edit = OnlyAreaEdit(effects);
  Expect(edit.kind == AreaEdit::Kind::kInsert && edit.text == "\t");
  Expect(interaction.Focused() == kArea);
  Expect(interaction.OnKey(Key(keys::kTab, false), frame).taken);
}

void TestShiftTabInAnAreaMovesTheFocusBack() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  FocusTheArea(interaction, frame);
  (void)interaction.OnKey(Key(keys::kShiftLeft), frame);
  const Effects effects = interaction.OnKey(Key(keys::kTab), frame);
  Expect(effects.taken && effects.area_edits.empty());
  Expect(interaction.Focused() != kArea && interaction.Focused().has_value());
  (void)interaction.OnKey(Key(keys::kShiftLeft, false), frame);
  FocusTheArea(interaction, frame);
  const Effects iso = interaction.OnKey(Key(keys::kIsoLeftTab), frame);
  Expect(iso.taken && iso.area_edits.empty());
  Expect(interaction.Focused() != kArea);
}

void TestPrintableTextOnAFocusedAreaIsInsertedAndTaken() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  FocusTheArea(interaction, frame);
  const Effects effects = interaction.OnKey(Typed(keys::kLowerA, "a"), frame);
  Expect(effects.taken && effects.edits.empty());
  const AreaEdit edit = OnlyAreaEdit(effects);
  Expect(edit.kind == AreaEdit::Kind::kInsert && edit.text == "a");
  Expect(interaction.OnKey(Key(keys::kLowerA, false), frame).taken);
  Expect(OnlyAreaEdit(interaction.OnKey(Typed(0xe9, "\xC3\xA9"), frame)).text ==
         "\xC3\xA9");
}

void TestAControlKeyOrTextWithSuperOrAltGoesToTheAppFromAnArea() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  FocusTheArea(interaction, frame);
  (void)interaction.OnKey(Key(keys::kControlLeft), frame);
  for (const std::uint32_t keysym :
       {keys::kLeft, keys::kUp, keys::kLowerA, keys::kBackSpace}) {
    const Effects effects = interaction.OnKey(Key(keysym), frame);
    Expect(!effects.taken && effects.area_edits.empty());
  }
  Expect(!interaction.OnKey(Typed(0x78, "\x18"), frame).taken);
  (void)interaction.OnKey(Key(keys::kControlLeft, false), frame);
  (void)interaction.OnKey(Key(keys::kSuperLeft), frame);
  Expect(!interaction.OnKey(Typed(0x78, "x"), frame).taken);
  (void)interaction.OnKey(Key(keys::kSuperLeft, false), frame);
  (void)interaction.OnKey(Key(keys::kAltRight), frame);
  Expect(!interaction.OnKey(Typed(0x78, "x"), frame).taken);
  Expect(!interaction.OnKey(Key(0xffbe), frame).taken);
}

void TestAFocusedFieldDoesNotTakeTheAreaKeys() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  Gain(interaction, frame);
  Expect(interaction.Focused() == 13);
  for (const std::uint32_t keysym :
       {keys::kUp, keys::kDown, keys::kPageUp, keys::kPageDown}) {
    const Effects effects = interaction.OnKey(Key(keysym), frame);
    Expect(!effects.taken && effects.edits.empty() &&
           effects.area_edits.empty());
  }
}

void TestAnAreaThatIsDisabledOrGoneLosesTheFocus() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  FocusTheArea(interaction, frame);
  interaction.Retain(Says(kArea, NodeState::kDisabled));
  Expect(!interaction.Focused().has_value());
}

// ----- Switches (system-settings R12).

// Switch 20 is enabled and 21 disabled, both below the other controls.
constexpr std::uint32_t kSwitch = 20;
constexpr std::uint32_t kDisabledSwitch = 21;

ResolvedFrame WithSwitches(Fixture &fixture) {
  fixture.SetSwitch(kSwitch, 100, 82, 40, 16, true);
  fixture.SetSwitch(kDisabledSwitch, 150, 82, 40, 16, false);
  return fixture.Frame();
}

// The window's focus is the switch, by Tab.
void FocusTheSwitch(Interaction &interaction, const ResolvedFrame &frame) {
  for (int tabs = 0; tabs < 4; ++tabs) {
    (void)interaction.OnKey(Key(keys::kTab), frame);
    (void)interaction.OnKey(Key(keys::kTab, false), frame);
  }
  Expect(interaction.Focused() == kSwitch);
}

using Flips = std::vector<NodeId>;

// Covers: system-settings R12: a left click flips an enabled switch and sends
// no region event.
void TestALeftClickOnAnEnabledSwitchFlipsIt() {
  Fixture fixture;
  const ResolvedFrame frame = WithSwitches(fixture);
  Interaction interaction(1);
  const Effects down =
      interaction.OnPointer(At(worker::PointerKind::kPress, 110, 90), frame);
  Expect(down.flips.empty() && down.events.empty() && down.redraw);
  Expect(interaction.States(kSwitch).pressed);
  const Effects up =
      interaction.OnPointer(At(worker::PointerKind::kRelease, 110, 90), frame);
  Expect(up.flips == Flips{kSwitch});
  Expect(up.events.empty() && up.redraw);
  Expect(!interaction.States(kSwitch).pressed);
}

// Covers: system-settings R12: a release off the switch flips nothing, the
// pressed state following the pointer as a button's does.
void TestAReleaseOffTheSwitchDoesNotFlipIt() {
  Fixture fixture;
  const ResolvedFrame frame = WithSwitches(fixture);
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 110, 90), frame);
  (void)interaction.OnPointer(At(worker::PointerKind::kMotion, 120, 40), frame);
  Expect(!interaction.States(kSwitch).pressed);
  const Effects up =
      interaction.OnPointer(At(worker::PointerKind::kRelease, 120, 40), frame);
  Expect(up.flips.empty());
}

// Covers: system-settings R12: only the left button flips.
void TestOnlyTheLeftButtonFlipsASwitch() {
  Fixture fixture;
  const ResolvedFrame frame = WithSwitches(fixture);
  Interaction interaction(1);
  (void)interaction.OnPointer(
      At(worker::PointerKind::kPress, 110, 90, worker::Button::kRight), frame);
  const Effects up = interaction.OnPointer(
      At(worker::PointerKind::kRelease, 110, 90, worker::Button::kRight),
      frame);
  Expect(up.flips.empty());
}

// Covers: system-settings R12: hover and pressed as a button's.
void TestASwitchIsHoveredAndPressedAsAButtonIs() {
  Fixture fixture;
  const ResolvedFrame frame = WithSwitches(fixture);
  Interaction interaction(1);
  Expect(interaction.OnPointer(At(worker::PointerKind::kMotion, 110, 90), frame)
             .redraw);
  Expect(interaction.Hovered() == kSwitch);
  Expect(interaction.States(kSwitch).hover);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 110, 90), frame);
  Expect(interaction.States(kSwitch).hover);
  Expect(interaction.States(kSwitch).pressed);
}

// Covers: system-settings R12: a press leaves the focus.
void TestAPressOnASwitchLeavesTheFocus() {
  Fixture fixture;
  const ResolvedFrame frame = WithSwitches(fixture);
  Interaction interaction(1);
  Gain(interaction, frame);
  Expect(interaction.Focused() == 13);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 110, 90), frame);
  Expect(interaction.Focused() == 13);
}

// Covers: system-settings R12: a disabled switch neither flips nor takes
// focus.
void TestADisabledSwitchNeitherFlipsNorTakesFocus() {
  Fixture fixture;
  const ResolvedFrame frame = WithSwitches(fixture);
  Interaction interaction(1);
  const Effects down =
      interaction.OnPointer(At(worker::PointerKind::kPress, 160, 90), frame);
  Expect(down.flips.empty() && !down.redraw);
  Expect(!interaction.States(kDisabledSwitch).pressed);
  const Effects up =
      interaction.OnPointer(At(worker::PointerKind::kRelease, 160, 90), frame);
  Expect(up.flips.empty());
  // Tab goes round the enabled controls alone.
  for (int tabs = 0; tabs < 6; ++tabs) {
    (void)interaction.OnKey(Key(keys::kTab), frame);
    (void)interaction.OnKey(Key(keys::kTab, false), frame);
    Expect(interaction.Focused() != kDisabledSwitch);
  }
}

// Covers: system-settings R12: Tab reaches an enabled switch, in tree order.
void TestTabReachesAnEnabledSwitch() {
  Fixture fixture;
  const ResolvedFrame frame = WithSwitches(fixture);
  Interaction interaction(1);
  FocusTheSwitch(interaction, frame);
  (void)interaction.OnKey(Key(keys::kTab), frame);
  Expect(interaction.Focused() == 9);
}

// Covers: system-settings R12: Space pressed and released on a focused switch
// flips it, and the key is taken throughout.
void TestSpaceOnAFocusedSwitchFlipsItAtTheRelease() {
  Fixture fixture;
  const ResolvedFrame frame = WithSwitches(fixture);
  Interaction interaction(1);
  FocusTheSwitch(interaction, frame);
  const Effects down = interaction.OnKey(Key(keys::kSpace), frame);
  Expect(down.taken && down.flips.empty() && down.events.empty());
  Expect(interaction.States(kSwitch).pressed);
  const Effects repeat = interaction.OnKey(Key(keys::kSpace), frame);
  Expect(repeat.taken && repeat.flips.empty());
  const Effects up = interaction.OnKey(Key(keys::kSpace, false), frame);
  Expect(up.taken && up.flips == Flips{kSwitch} && up.events.empty());
  Expect(!interaction.States(kSwitch).pressed);
}

// Covers: system-settings R12: Enter isn't taken on a switch.
void TestEnterIsNotTakenOnASwitch() {
  Fixture fixture;
  const ResolvedFrame frame = WithSwitches(fixture);
  Interaction interaction(1);
  FocusTheSwitch(interaction, frame);
  for (const std::uint32_t key : {keys::kReturn, keys::kKeypadEnter}) {
    const Effects down = interaction.OnKey(Key(key), frame);
    Expect(!down.taken && down.flips.empty());
    const Effects up = interaction.OnKey(Key(key, false), frame);
    Expect(!up.taken && up.flips.empty());
  }
  Expect(!interaction.States(kSwitch).pressed);
}

// Covers: system-settings R12: the focus leaving the switch between Space's
// press and release cancels the flip.
void TestTheFocusLeavingBeforeTheReleaseDoesNotFlipTheSwitch() {
  Fixture fixture;
  const ResolvedFrame frame = WithSwitches(fixture);
  Interaction interaction(1);
  FocusTheSwitch(interaction, frame);
  (void)interaction.OnKey(Key(keys::kSpace), frame);
  const Effects moved = interaction.OnKey(Key(keys::kTab), frame);
  Expect(moved.flips.empty() && moved.events.empty());
  Expect(!interaction.States(kSwitch).pressed);
  const Effects up = interaction.OnKey(Key(keys::kSpace, false), frame);
  Expect(up.taken && up.flips.empty());
}

// Covers: system-settings R12: the window losing keyboard focus between
// Space's press and release cancels the flip.
void TestLosingKeyboardFocusBeforeTheReleaseDoesNotFlipTheSwitch() {
  Fixture fixture;
  const ResolvedFrame frame = WithSwitches(fixture);
  Interaction interaction(1);
  FocusTheSwitch(interaction, frame);
  (void)interaction.OnKey(Key(keys::kSpace), frame);
  const Effects lost = interaction.OnFocus(false, frame);
  Expect(lost.flips.empty() && lost.events.empty() && lost.redraw);
  Expect(interaction.OnKey(Key(keys::kSpace, false), frame).flips.empty());
}

// Covers: system-settings R12: a switch removed or disabled between the press
// and the release flips nothing.
void TestARemovedOrDisabledSwitchDoesNotFlipAtTheRelease() {
  Fixture fixture;
  const ResolvedFrame frame = WithSwitches(fixture);
  for (const NodeState state : {NodeState::kGone, NodeState::kDisabled}) {
    Interaction interaction(1);
    FocusTheSwitch(interaction, frame);
    (void)interaction.OnKey(Key(keys::kSpace), frame);
    interaction.Retain(Says(kSwitch, state));
    Expect(interaction.OnKey(Key(keys::kSpace, false), frame).flips.empty());
    (void)interaction.OnPointer(At(worker::PointerKind::kPress, 110, 90),
                                frame);
    interaction.Retain(Says(kSwitch, state));
    Expect(
        interaction.OnPointer(At(worker::PointerKind::kRelease, 110, 90), frame)
            .flips.empty());
  }
}

// jscpd:ignore-start (each case builds its own frame)
// ----- Sliders (image-editor R4) and pointer areas (image-editor R2).

// Slider 30 is enabled, from 0 to 100 at 40, 160 wide at (20, 0), so its knob
// center runs from 28 to 172; slider 31 is disabled.
constexpr std::uint32_t kSlider = 30;
constexpr std::uint32_t kDisabledSlider = 31;

ResolvedFrame WithSliders(Fixture &fixture) {
  fixture.SetSlider(kSlider, 20, 0, 160, 24, 0, 100, 40, true);
  fixture.SetSlider(kDisabledSlider, 20, 30, 160, 24, 0, 100, 40, false);
  return fixture.Frame();
}

using Slides = std::vector<std::pair<NodeId, int>>;

Slides SlidesOf(const Effects &effects) {
  Slides slides;
  for (const auto &change : effects.slides) {
    slides.emplace_back(change.node, change.value);
  }
  return slides;
}

void TestAResolvedSliderHoldsItsRangeAndValue() {
  Fixture fixture;
  const ResolvedFrame frame = WithSliders(fixture);
  for (const ResolvedNode &node : frame.nodes) {
    if (node.id == kSlider) {
      Expect(node.slider_min == 0 && node.slider_max == 100 &&
             node.slider_value == 40 && node.enabled);
    }
    if (node.id == kDisabledSlider) {
      Expect(!node.enabled);
    }
  }
}

void TestALeftPressOnASliderSetsTheValueUnderThePointerAndFocusesIt() {
  Fixture fixture;
  const ResolvedFrame frame = WithSliders(fixture);
  Interaction interaction(1);
  const Effects down =
      interaction.OnPointer(At(worker::PointerKind::kPress, 100, 12), frame);
  Expect(SlidesOf(down) == Slides{{kSlider, 50}});
  Expect(down.events.empty() && down.flips.empty() && down.redraw);
  Expect(interaction.Focused() == kSlider);
  Expect(interaction.States(kSlider).pressed);
  // The ends of the track are the range's ends, and past them are held.
  Expect(SlidesOf(interaction.OnPointer(
             At(worker::PointerKind::kMotion, 28, 12), frame)) ==
         Slides{{kSlider, 0}});
  Expect(SlidesOf(interaction.OnPointer(
             At(worker::PointerKind::kMotion, 172, 12), frame)) ==
         Slides{{kSlider, 100}});
  Expect(SlidesOf(interaction.OnPointer(At(worker::PointerKind::kMotion, 5, 90),
                                        frame)) == Slides{{kSlider, 0}});
  Expect(SlidesOf(interaction.OnPointer(
             At(worker::PointerKind::kMotion, 400, 90), frame)) ==
         Slides{{kSlider, 100}});
}

void TestADragOfASliderEndsAtTheRelease() {
  Fixture fixture;
  const ResolvedFrame frame = WithSliders(fixture);
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 100, 12), frame);
  const Effects up =
      interaction.OnPointer(At(worker::PointerKind::kRelease, 100, 12), frame);
  Expect(up.slides.empty() && up.events.empty() && up.redraw);
  Expect(!interaction.States(kSlider).pressed);
  Expect(interaction.OnPointer(At(worker::PointerKind::kMotion, 60, 12), frame)
             .slides.empty());
}

void TestOnlyTheLeftButtonSetsASlider() {
  Fixture fixture;
  const ResolvedFrame frame = WithSliders(fixture);
  Interaction interaction(1);
  Expect(interaction
             .OnPointer(At(worker::PointerKind::kPress, 100, 12,
                           worker::Button::kRight),
                        frame)
             .slides.empty());
  Expect(!interaction.Focused().has_value());
}

void TestADisabledSliderTakesNoPressAndNoFocus() {
  Fixture fixture;
  const ResolvedFrame frame = WithSliders(fixture);
  Interaction interaction(1);
  const Effects down =
      interaction.OnPointer(At(worker::PointerKind::kPress, 100, 42), frame);
  Expect(down.slides.empty() && !interaction.Focused().has_value());
  for (int tabs = 0; tabs < 8; ++tabs) {
    (void)interaction.OnKey(Key(keys::kTab), frame);
    (void)interaction.OnKey(Key(keys::kTab, false), frame);
    Expect(interaction.Focused() != kDisabledSlider);
  }
}

void TestAFocusedSliderTakesItsKeys() {
  Fixture fixture;
  const ResolvedFrame frame = WithSliders(fixture);
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 100, 12), frame);
  (void)interaction.OnPointer(At(worker::PointerKind::kRelease, 100, 12),
                              frame);
  const auto key = [&](std::uint32_t keysym) {
    const Effects pressed = interaction.OnKey(Key(keysym), frame);
    Expect(pressed.taken);
    Expect(interaction.OnKey(Key(keysym, false), frame).taken);
    return SlidesOf(pressed);
  };
  // The frame still shows 40, so each key is from that.
  Expect(key(keys::kLeft) == Slides{{kSlider, 39}});
  Expect(key(keys::kDown) == Slides{{kSlider, 39}});
  Expect(key(keys::kRight) == Slides{{kSlider, 41}});
  Expect(key(keys::kUp) == Slides{{kSlider, 41}});
  Expect(key(keys::kHome) == Slides{{kSlider, 0}});
  Expect(key(keys::kEnd) == Slides{{kSlider, 100}});
}

void TestASliderKeyIsNotTakenWithNoSliderFocusedOrForAnotherKey() {
  Fixture fixture;
  const ResolvedFrame frame = WithSliders(fixture);
  Interaction interaction(1);
  Expect(!interaction.OnKey(Key(keys::kRight), frame).taken);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 100, 12), frame);
  const Effects other = interaction.OnKey(Key(keys::kPageUp), frame);
  Expect(!other.taken && other.slides.empty());
}

void TestARemovedSliderLosesItsPressAndFocus() {
  Fixture fixture;
  (void)WithSliders(fixture);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 100, 12), frame);
  interaction.Retain([](NodeId id) {
    return id == kSlider ? NodeState::kGone : NodeState::kEnabled;
  });
  Expect(!interaction.Focused().has_value());
  Expect(!interaction.States(kSlider).pressed);
}

constexpr std::uint32_t kTracked = 40;

using Pointers = std::vector<std::string>;

// The pointers of the effects as `kind button x,y` text.
Pointers PointersOf(const Effects &effects) {
  Pointers made;
  for (const app::Pointer &pointer : effects.pointers) {
    static constexpr std::array<const char *, 3> kKinds = {"press", "motion",
                                                           "release"};
    made.push_back(
        std::string(kKinds.at(static_cast<std::size_t>(pointer.kind))) +
        (pointer.button == app::PointerButton::kLeft ? " left " : " right ") +
        std::to_string(pointer.x) + "," + std::to_string(pointer.y) +
        (pointer.shift ? " shift" : ""));
  }
  return made;
}

// A pointer area at (110, 30), 70 by 25, over the other nodes.
ResolvedFrame WithATrackedRegion(Fixture &fixture) {
  fixture.TrackRegion(kTracked, 110, 30, 70, 25);
  return fixture.Frame();
}

void TestAResolvedTrackedRegionSaysSo() {
  Fixture fixture;
  const ResolvedFrame frame = WithATrackedRegion(fixture);
  for (const ResolvedNode &node : frame.nodes) {
    Expect(node.track == (node.id == kTracked));
  }
}

void TestAPressDragAndReleaseOnATrackedRegionGivePointers() {
  Fixture fixture;
  const ResolvedFrame frame = WithATrackedRegion(fixture);
  Interaction interaction(1);
  const Effects down =
      interaction.OnPointer(At(worker::PointerKind::kPress, 115, 35), frame);
  Expect(PointersOf(down) == Pointers{"press left 5,5"});
  Expect(down.events.empty());
  Expect(down.pointers.at(0).window == 1 && down.pointers.at(0).region == 40);
  Expect(PointersOf(interaction.OnPointer(
             At(worker::PointerKind::kMotion, 120, 40), frame)) ==
         Pointers{"motion left 10,10"});
  const Effects up =
      interaction.OnPointer(At(worker::PointerKind::kRelease, 125, 41), frame);
  Expect(PointersOf(up) == Pointers{"release left 15,11"});
  Expect(up.events.empty());
  // Nothing after the release.
  Expect(PointersOf(interaction.OnPointer(
                        At(worker::PointerKind::kMotion, 130, 42), frame))
             .empty());
}

void TestMotionOfADragGoesWhereverThePointerIsWithPlacesBeyondTheRegion() {
  Fixture fixture;
  const ResolvedFrame frame = WithATrackedRegion(fixture);
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 115, 35), frame);
  Expect(PointersOf(interaction.OnPointer(
             At(worker::PointerKind::kMotion, 100, 20), frame)) ==
         Pointers{"motion left -10,-10"});
  Expect(PointersOf(interaction.OnPointer(
             At(worker::PointerKind::kMotion, 190, 98), frame)) ==
         Pointers{"motion left 80,68"});
  // A place is in units, fractions floored.
  Expect(PointersOf(
             interaction.OnPointer(AtPoints(worker::PointerKind::kMotion,
                                            111 * 256 + 128, 31 * 256 + 255),
                                   frame)) == Pointers{"motion left 1,1"});
}

void TestARightPressDragsToo() {
  Fixture fixture;
  const ResolvedFrame frame = WithATrackedRegion(fixture);
  Interaction interaction(1);
  Expect(PointersOf(interaction.OnPointer(
             At(worker::PointerKind::kPress, 115, 35, worker::Button::kRight),
             frame)) == Pointers{"press right 5,5"});
  // The left button's release and press during it send nothing.
  Expect(PointersOf(interaction.OnPointer(At(worker::PointerKind::kPress, 116,
                                             36, worker::Button::kLeft),
                                          frame))
             .empty());
  Expect(PointersOf(interaction.OnPointer(At(worker::PointerKind::kRelease, 116,
                                             36, worker::Button::kLeft),
                                          frame))
             .empty());
  Expect(PointersOf(interaction.OnPointer(
             At(worker::PointerKind::kRelease, 117, 37, worker::Button::kRight),
             frame)) == Pointers{"release right 7,7"});
}

void TestAMiddlePressAndMotionWithNoDragSendNothing() {
  Fixture fixture;
  const ResolvedFrame frame = WithATrackedRegion(fixture);
  Interaction interaction(1);
  Expect(PointersOf(interaction.OnPointer(
                        At(worker::PointerKind::kMotion, 115, 35), frame))
             .empty());
  const Effects middle = interaction.OnPointer(
      At(worker::PointerKind::kPress, 115, 35, worker::Button::kMiddle), frame);
  Expect(middle.pointers.empty() && middle.events.empty());
  Expect(PointersOf(interaction.OnPointer(
                        At(worker::PointerKind::kMotion, 116, 36), frame))
             .empty());
  Expect(interaction
             .OnPointer(At(worker::PointerKind::kRelease, 116, 36,
                           worker::Button::kMiddle),
                        frame)
             .pointers.empty());
}

void TestShiftHeldIsCarriedByEachPointer() {
  Fixture fixture;
  const ResolvedFrame frame = WithATrackedRegion(fixture);
  Interaction interaction(1);
  (void)interaction.OnKey(Key(keys::kShiftLeft), frame);
  Expect(PointersOf(interaction.OnPointer(
             At(worker::PointerKind::kPress, 115, 35), frame)) ==
         Pointers{"press left 5,5 shift"});
  (void)interaction.OnKey(Key(keys::kShiftLeft, false), frame);
  Expect(PointersOf(interaction.OnPointer(
             At(worker::PointerKind::kMotion, 116, 35), frame)) ==
         Pointers{"motion left 6,5"});
}

void TestATrackedRegionSendsNoRegionEvents() {
  Fixture fixture;
  const ResolvedFrame frame = WithATrackedRegion(fixture);
  Interaction interaction(1);
  Expect(interaction.OnPointer(At(worker::PointerKind::kPress, 115, 35), frame)
             .events.empty());
  Expect(
      interaction.OnPointer(At(worker::PointerKind::kRelease, 115, 35), frame)
          .events.empty());
}

void TestADragEndsWithNothingSentWhenItsRegionIsRemoved() {
  Fixture fixture;
  const ResolvedFrame frame = WithATrackedRegion(fixture);
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 115, 35), frame);
  interaction.Retain([](NodeId id) {
    return id == kTracked ? NodeState::kGone : NodeState::kEnabled;
  });
  Expect(PointersOf(interaction.OnPointer(
                        At(worker::PointerKind::kMotion, 116, 36), frame))
             .empty());
  Expect(PointersOf(interaction.OnPointer(
                        At(worker::PointerKind::kRelease, 116, 36), frame))
             .empty());
}

void TestARegionThatIsNotTrackedStillSendsRegionEvents() {
  Fixture fixture;
  const ResolvedFrame frame = WithATrackedRegion(fixture);
  Interaction interaction(1);
  const Effects down =
      interaction.OnPointer(At(worker::PointerKind::kPress, 20, 20), frame);
  Expect(Pairs(down) == Wanted{{5, RegionKind::kPressed}});
  Expect(down.pointers.empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// jscpd:ignore-end

int main() {
  TestAResolvedSliderHoldsItsRangeAndValue();
  TestALeftPressOnASliderSetsTheValueUnderThePointerAndFocusesIt();
  TestADragOfASliderEndsAtTheRelease();
  TestOnlyTheLeftButtonSetsASlider();
  TestADisabledSliderTakesNoPressAndNoFocus();
  TestAFocusedSliderTakesItsKeys();
  TestASliderKeyIsNotTakenWithNoSliderFocusedOrForAnotherKey();
  TestARemovedSliderLosesItsPressAndFocus();
  TestAResolvedTrackedRegionSaysSo();
  TestAPressDragAndReleaseOnATrackedRegionGivePointers();
  TestMotionOfADragGoesWhereverThePointerIsWithPlacesBeyondTheRegion();
  TestARightPressDragsToo();
  TestAMiddlePressAndMotionWithNoDragSendNothing();
  TestShiftHeldIsCarriedByEachPointer();
  TestATrackedRegionSendsNoRegionEvents();
  TestADragEndsWithNothingSentWhenItsRegionIsRemoved();
  TestARegionThatIsNotTrackedStillSendsRegionEvents();
  TestOnlyAClickedEventCarriesACountAndAFirstClickIsOne();
  TestAClickWithinHalfASecondOfTheLastOnTheSameNodeCountsOneMore();
  TestTheHalfSecondIsFromPressToPressAndIncludesItsEnd();
  TestAClickOnAnotherNodeStartsAgainAtOne();
  TestPressesSeventeenMsApartCountTwo();
  TestTheCountStopsAt255();
  TestAPressTimedBeforeTheLastClickCountsOne();
  TestAKeyClickCountsOneAndStartsAgain();
  TestTheBandTakesTheHoverFromTheNodesUnderIt();
  TestTheThumbIsHoveredWhileThePointerIsOverItAndNoPressHolds();
  TestALeftPressOnTheThumbDragsItWhereverThePointerGoes();
  TestALeftPressInTheTrackAboveOrBelowTheThumbBeginsAPageAndFollowsThePointer();
  TestAPressOfAnotherButtonInTheBandDoesNothing();
  TestAPressThatBeganOutsideTheBandKeepsThePointerUntilItsRelease();
  TestAPressOnNothingAlsoKeepsThePointerFromTheBand();
  TestALeaveDuringADragKeepsTheDragAndABarPressTakesNoOtherPress();
  TestARemovedNodeEndsItsBarPressAndForgetsItsHover();
  TestAScrollOverTheBandIsForItsNodeBeforeTheOnesUnderIt();
  TestTheScrollTargetsAreTheScrollsAndListsUnderThePointerInnermostFirst();
  TestTheScrollTargetsFollowEveryKindOfPointerEventAndEndAtItsLeave();
  TestTheScrollTargetsUseTheFractionOfAPoint();
  TestAMoveOfTheFocusAsksToRevealTheNodeItMovedTo();
  TestAPressThatFocusesAFieldAsksToRevealItButAPressOnItAgainDoesNot();
  TestTheFirstFieldTakenWithTheKeyboardFocusIsRevealed();
  TestAFocusThatStaysDoesNotAskToRevealAnything();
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
  TestAControlHasNoStatesUntilTheyHold();
  TestAPressedButtonIsPressedWhileThePointerIsOverIt();
  TestAPressRedrawsAndSoDoesItsRelease();
  TestTheHoverStateIsTheControlUnderThePointer();
  TestWhileAPressHoldsNoOtherControlIsHovered();
  TestADisabledButtonIsHoveredButTakesNoPress();
  TestRetainDropsAPressWhoseControlIsRemovedOrDisabled();
  TestRetainKeepsWhatIsStillThere();
  TestAClickedNodeThatIsRemovedDoesNotCountForOneThatTakesItsId();
  TestAPressOnAnEnabledFieldFocusesItAndOneOnAButtonDoesNot();
  TestAPressOnADisabledFieldTakesNoFocus();
  TestTheFocusStateNeedsKeyboardFocusInTheWindow();
  TestTabMovesTheFocusInTreeOrderAndWraps();
  TestShiftTabAndIsoLeftTabMoveTheFocusBackAndWrap();
  TestEitherShiftKeyAndOnlyWhileHeldMakesTabGoBack();
  TestLosingKeyboardFocusClearsTheModifiers();
  TestTabIsLeftToTheAppWhenNothingIsFocusable();
  TestTheModifierKeysAndOtherKeysGoToTheApp();
  TestTheReleaseOfATakenKeyIsTakenAndOnlyOnce();
  TestTheFirstFieldTakesTheFocusWhenTheWindowFirstGainsKeyboardFocus();
  TestAWindowWithNoFieldGainsKeyboardFocusWithNoFocusedControl();
  TestAFirstFocusWaitsForTheFirstFrame();
  TestARemovedOrDisabledFocusLeavesNoFocusUntilTabOrAPress();
  TestSpaceOnAFocusedButtonPressesItUntilTheKeyIsReleased();
  TestEnterAndKeypadEnterPressAFocusedButtonToo();
  TestAHeldKeysRepeatIsTakenAndPressesNothingMore();
  TestSpaceWithNoFocusedButtonGoesToTheApp();
  TestTheFocusLeavingBeforeTheReleaseEndsThePressWithNoClick();
  TestAPressOnAFieldMovesTheFocusAndEndsAKeyPressToo();
  TestLosingKeyboardFocusBeforeTheReleaseEndsThePressWithNoClick();
  TestARemovedOrDisabledButtonSendsNothingMoreForAKeyPress();
  TestEnterOnAFocusedFieldSubmitsItAndTakesTheKey();
  TestOtherKeysOnAFocusedFieldOrButtonGoToTheApp();
  TestFieldKeysOnAFocusedFieldAreTakenAndBecomeEdits();
  TestShiftAltAndSuperSelectTheEditsKeyAndShift();
  TestEitherSuperKeyAndEitherAltKeyCountAndAltGrAndMetaDoNot();
  TestAControlCombinationIsNotTakenAndGoesToTheApp();
  TestTypedTextWithSuperOrAltHeldIsNotInserted();
  TestPrintableTextOnAFocusedFieldIsInsertedAndTaken();
  TestKeysThatAreNeitherTextNorFieldKeysGoToTheApp();
  TestFieldKeysAndTextAreTheAppsWhenNoFieldIsFocused();
  TestAPressOnAFieldIsAnEditAtItsPointAndAShiftPressSaysSo();
  TestMotionWithAFieldPressedDragsEvenOutsideItAndStopsAtTheRelease();
  TestAPressOnAButtonOrARegionMakesNoEdit();
  TestAPressOnAnEnabledTextAreaFocusesItAndGivesAPressEdit();
  TestAPressWithShiftSaysSo();
  TestMotionWithTheAreaPressedDragsAndTheReleaseEndsIt();
  TestADisabledTextAreaTakesNoPressAndNoFocus();
  TestAPressOnTheAreasScrollBarIsTheBarsAndNotTheAreas();
  TestTheAreaIsHoveredButNotOverItsScrollBar();
  TestTheCursorIsTheIBeamOverAFieldOrAnEnabledAreaAndTheArrowOtherwise();
  TestTextAreasAreScrollTargetsUnderThePointer();
  TestAWindowsFirstFocusGoesToItsFirstFieldOrTextArea();
  TestAreaKeysOnAFocusedAreaAreTakenAndBecomeEdits();
  TestSuperAltAndShiftSelectTheAreasKey();
  TestEnterAndTabInsertTextInAnAreaAndItNeverSubmits();
  TestShiftTabInAnAreaMovesTheFocusBack();
  TestPrintableTextOnAFocusedAreaIsInsertedAndTaken();
  TestAControlKeyOrTextWithSuperOrAltGoesToTheAppFromAnArea();
  TestAFocusedFieldDoesNotTakeTheAreaKeys();
  TestAnAreaThatIsDisabledOrGoneLosesTheFocus();
  TestALeftClickOnAnEnabledSwitchFlipsIt();
  TestAReleaseOffTheSwitchDoesNotFlipIt();
  TestOnlyTheLeftButtonFlipsASwitch();
  TestASwitchIsHoveredAndPressedAsAButtonIs();
  TestAPressOnASwitchLeavesTheFocus();
  TestADisabledSwitchNeitherFlipsNorTakesFocus();
  TestTabReachesAnEnabledSwitch();
  TestSpaceOnAFocusedSwitchFlipsItAtTheRelease();
  TestEnterIsNotTakenOnASwitch();
  TestTheFocusLeavingBeforeTheReleaseDoesNotFlipTheSwitch();
  TestLosingKeyboardFocusBeforeTheReleaseDoesNotFlipTheSwitch();
  TestARemovedOrDisabledSwitchDoesNotFlipAtTheRelease();
  return check_status();
}
