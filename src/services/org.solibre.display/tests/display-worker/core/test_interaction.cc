// Covers: toolkit-demo R20, R21, R22, R23, R25, R26, R29, R30, R31, R32, R50,
// scene-workers R29, R38, R39, R41, R72, R73, R74, R75; desktop R73;
// system-settings R12, R28; files-app R37, R42, R43, R44; toolkit-parts R3,
// R4, R51, R74
//
// Pointer events against the frame that is shown: the region or button under
// the point (the last in tree order, each box as drawn with its offsets and
// its ancestors' clips), a left press, release and click, a disabled control
// that sends nothing, a press whose control is removed or disabled before its
// release, and the hover.
#include "core/interaction.h"

// jscpd:ignore-start (each test names the headers it uses)
#include <algorithm>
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
#include "core/layout.h"
#include "core/scene_tree.h"
#include "core/tokens.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "placed.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rule_unicode.h"
#include "scene/grid_keys.h"
#include "scene/keysyms.h"
#include "scene/text_layout.h"
// jscpd:ignore-end

// The numbers are the cases' boxes and points.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Effects;
using solibre::display::FieldFocus;
using solibre::display::FrameInputs;
using solibre::display::Interaction;
using solibre::display::KeyInput;
using solibre::display::NodeId;
using solibre::display::NodeState;
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::display::AreaEdit;
using solibre::display::PixelRect;
using solibre::display::ResolvedFrame;
using solibre::display::ResolvedNode;
using solibre::display::SceneTrees;
using solibre::display::ScrollAxis;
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
  // With `split`, the window holds a split view instead: a row 20 of a pane
  // 21 (50 wide), a divider 22 (1 wide, within 20 and 120) and a box 23 with a
  // button 24 at (4, 10) of 40 by 20.
  explicit Fixture(bool split = false)
      : trees_(1), layouter_(shaper_, unicode_, 1), theme_(SampleTheme()) {
    Add(app::CreateWindow{.window = 1,
                          .title = "t",
                          .width = 200,
                          .height = 100,
                          .min_width = 64,
                          .min_height = 64,
                          .resizable = false});
    if (split) {
      AddSplit();
      (void)trees_.Commit();
      return;
    }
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
    const solibre::display::Layout layout = solibre::display::LayOut(
        tree, {.width = 200, .height = 100}, theme_, layouter_);
    ResolvedFrame frame;
    solibre::display::ResolveFrame(FrameInputs{.tree = &tree,
                                               .layout = &layout,
                                               .theme = &theme_,
                                               .variant = Variant::kLight,
                                               .text = &layouter_},
                                   frame);
    return frame;
  }

  void SetButton(std::uint32_t node, bool enabled) {
    SetButtonAt(node, 100, 60, 40, 20, enabled);
  }

  // Button 9 again, with the role `link`.
  void SetLink(bool enabled) {
    auto button = Placed<app::SetButton>(9, 100, 60, 40, 20);
    button.item.enabled = enabled;
    button.item.role = "link";
    Add(button);
  }

  void SetField(std::uint32_t node, int x, int y, int w, int h, bool enabled,
                bool first_focus = true) {
    Ensure(node, app::NodeKind::kField);
    auto field = Placed<app::SetField>(node, x, y, w, h);
    field.max_length = 20;
    field.item.enabled = enabled;
    field.first_focus = first_focus;
    Add(field);
  }

  void SetButtonAt(std::uint32_t node, int x, int y, int w, int h,
                   bool enabled) {
    Ensure(node, app::NodeKind::kButton);
    auto button = Placed<app::SetButton>(node, x, y, w, h);
    button.item.enabled = enabled;
    Add(button);
  }

  // A switch under the root.
  void SetSwitch(std::uint32_t node, int x, int y, int w, int h, bool enabled) {
    Ensure(node, app::NodeKind::kSwitch);
    auto set = Placed<app::SetSwitch>(node, x, y, w, h);
    set.item.enabled = enabled;
    Add(set);
  }

  // A text under the root at (100, 0), 40 by 8, linked to `control`.
  void SetLabel(std::uint32_t node, std::int32_t control, bool enabled = true) {
    Ensure(node, app::NodeKind::kText);
    auto set = Placed<app::SetText>(node, 100, 0, 40, 8);
    set.text = "Name";
    set.label_for = control;
    set.item.enabled = enabled;
    Add(set);
  }

  // A text under `parent` at (0, 25), 15 by 8, linked to `control`.
  void SetLabelIn(std::uint32_t node, std::uint32_t parent,
                  std::int32_t control) {
    Add(Added(node, app::NodeKind::kText, parent));
    added_.insert(node);
    auto set = Placed<app::SetText>(node, 0, 25, 15, 8);
    set.text = "Name";
    set.label_for = control;
    set.item.enabled = true;
    Add(set);
  }

  // A box under `parent` that reports the presses of `buttons`.
  void SetPointerBox(std::uint32_t node, std::uint32_t parent, int x, int y,
                     int w, int h, std::uint8_t buttons = 7,
                     bool enabled = true) {
    if (!added_.contains(node)) {
      Add(Added(node, app::NodeKind::kBox, parent));
      added_.insert(node);
    }
    auto box = Placed<app::SetBox>(node, x, y, w, h);
    box.pointer_buttons = buttons;
    box.item.enabled = enabled;
    Add(box);
  }

  // A slider's shape under the root: a box that takes the focus and the left
  // button.
  void SetSliderBox(std::uint32_t node, int x, int y, int w, int h) {
    Ensure(node, app::NodeKind::kBox);
    auto box = Placed<app::SetBox>(node, x, y, w, h);
    box.focusable = true;
    box.pointer_buttons = 1;
    Add(box);
  }

  // A button under `parent`.
  void SetButtonIn(std::uint32_t node, std::uint32_t parent, int x, int y,
                   int w, int h) {
    Add(Added(node, app::NodeKind::kButton, parent));
    added_.insert(node);
    auto button = Placed<app::SetButton>(node, x, y, w, h);
    button.item.enabled = true;
    Add(button);
  }

  // A focusable box under the root.
  void SetFocusableBox(std::uint32_t node, int x, int y, int w, int h) {
    Ensure(node, app::NodeKind::kBox);
    auto box = Placed<app::SetBox>(node, x, y, w, h);
    box.focusable = true;
    Add(box);
  }

  // A box 26 at (100, 82) of 80 by 16 holding the radio options 27 and 28,
  // the first of them selected, with the box and the options enabled or not.
  void SetRadioGroup(bool enabled = true) {
    Ensure(26, app::NodeKind::kBox);
    auto box = Placed<app::SetBox>(26, 100, 82, 80, 16);
    box.direction = app::Direction::kRow;
    box.item.enabled = enabled;
    Add(box);
    for (const std::uint32_t option : {27U, 28U}) {
      Add(Added(option, app::NodeKind::kChoice, 26));
      auto set =
          Placed<app::SetChoice>(option, option == 27 ? 0 : 30, 0, 25, 16);
      set.shape = app::ChoiceShape::kRadio;
      set.state = option == 27 ? app::ChoiceState::kOn : app::ChoiceState::kOff;
      Add(set);
    }
  }

  // A checkbox or radio option under the root.
  void SetChoice(std::uint32_t node, int x, app::ChoiceShape shape,
                 app::ChoiceState state, bool enabled = true) {
    Ensure(node, app::NodeKind::kChoice);
    auto set = Placed<app::SetChoice>(node, x, 82, 25, 16);
    set.shape = shape;
    set.state = state;
    set.item.enabled = enabled;
    Add(set);
  }

  // The split's divider again, enabled or not, at `width`.
  void SetDivider(bool enabled, int width = 50) {
    auto divider = Placed<app::SetDivider>(22, 0, 0, 1, 100);
    divider.pane = 21;
    divider.width = width;
    divider.min = 20;
    divider.max = 120;
    divider.item.enabled = enabled;
    Add(divider);
  }

  void Remove(std::uint32_t node) {
    Add(app::NodeRemove{.window = 1, .node = node});
  }

  // An overlaid box 30 of 20 by 10 on box 7's bottom leading corner, (100, 60)
  // to (120, 70), over button 9, holding a button 31 of 10 by 5 at its corner.
  void AddOverlay() {
    Add(Added(30, app::NodeKind::kBox, 7));
    auto box = Placed<app::SetBox>(30, 0, 0, 20, 10);
    box.item.overlay = app::Overlay::kBottomStart;
    Add(box);
    Add(Added(31, app::NodeKind::kButton, 30));
    Add(Placed<app::SetButton>(31, 0, 0, 10, 5));
  }

  void MoveRegion(std::uint32_t node, const std::string &offset_x) {
    auto region = Placed<app::SetRegion>(node, 10, 10, 50, 50);
    region.item.offset_x = offset_x;
    Add(region);
  }

 private:
  // Node `node` of `kind` under the root, once.
  void Ensure(std::uint32_t node, app::NodeKind kind) {
    if (!added_.contains(node)) {
      Add(app::NodeAdd{.window = 1,
                       .node = node,
                       .parent = 0,
                       .kind = kind,
                       .row = 0,
                       .before = 0});
      added_.insert(node);
    }
  }

  template <typename Message>
  void Add(Message message) {
    Expect(trees_.Apply(std::move(message)).has_value());
  }
  void AddSplit() {
    Add(Added(20, app::NodeKind::kBox));
    auto row = Placed<app::SetBox>(20, 0, 0, 200, 100);
    row.direction = app::Direction::kRow;
    Add(row);
    Add(Added(21, app::NodeKind::kBox, 20));
    Add(Placed<app::SetBox>(21, 0, 0, 50, 100));
    Add(Added(22, app::NodeKind::kDivider, 20));
    SetDivider(true);
    Add(Added(23, app::NodeKind::kBox, 20));
    Add(Placed<app::SetBox>(23, 0, 0, 100, 100));
    Add(Added(24, app::NodeKind::kButton, 23));
    auto button = Placed<app::SetButton>(24, 4, 10, 40, 20);
    button.item.enabled = true;
    Add(button);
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
    const auto region = Placed<app::SetRegion>(node, x, y, w, h);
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
  return {.window = 1,
          .kind = kind,
          .button = button,
          .x = x * kPointsPerUnit,
          .y = y * kPointsPerUnit,
          .time = time};
}

worker::Pointer AtPoints(worker::PointerKind kind, int x, int y) {
  return {.window = 1,
          .kind = kind,
          .button = worker::Button::kLeft,
          .x = x,
          .y = y,
          .time = 0};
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

// Covers: toolkit-polish R27: a press inside an overlaid node reaches nothing
// beneath it, only what the overlay holds.
void TestAPressInsideAnOverlayReachesNothingBeneathIt() {
  Fixture fixture;
  fixture.AddOverlay();
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  // Over the overlay's box and button 9: nothing is pressed.
  Expect(Pairs(interaction.OnPointer(At(worker::PointerKind::kPress, 115, 68),
                                     frame))
             .empty());
  // Over the overlay's own button.
  Expect(Pairs(interaction.OnPointer(At(worker::PointerKind::kPress, 102, 62),
                                     frame)) ==
         Wanted{{31, RegionKind::kPressed}});
  // Beside the overlay, button 9 is as it was.
  Expect(Pairs(interaction.OnPointer(At(worker::PointerKind::kPress, 130, 65),
                                     frame)) ==
         Wanted{{9, RegionKind::kPressed}});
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
  return {.keysym = keysym, .text = "", .pressed = pressed};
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
  frame.content = {.x = 0, .y = 0, .width = 200, .height = 100};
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

// Where the frames' scroll 1 is: at (10, 10), of 100 by 80.
constexpr PixelRect kScroll1Box{.x = 10, .y = 10, .width = 100, .height = 80};

// The bare frame holding its root box 0, the scroll 1 of `kScroll1Box`, then
// `rest`.
ResolvedFrame FrameWithScroll1(
    const std::vector<solibre::display::ResolvedNode> &rest) {
  ResolvedFrame frame = BareFrame();
  frame.nodes = {ShownNode(0, app::NodeKind::kBox, frame.content),
                 ShownNode(1, app::NodeKind::kScroll, kScroll1Box)};
  frame.nodes.insert(frame.nodes.end(), rest.begin(), rest.end());
  return frame;
}

// A frame with a scroll 1 at (10, 10) of 100 by 80 holding a list 2 at (20, 20)
// of 60 by 40, a box 3 over the same place, a scroll 4 at (150, 10) of 40 by 40
// and a scroll 5 that is not drawn.
ResolvedFrame ScrollsFrame() {
  ResolvedFrame frame = FrameWithScroll1(
      {ShownNode(2, app::NodeKind::kList,
                 {.x = 20, .y = 20, .width = 60, .height = 40}),
       ShownNode(3, app::NodeKind::kBox,
                 {.x = 20, .y = 20, .width = 60, .height = 40}),
       ShownNode(4, app::NodeKind::kScroll,
                 {.x = 150, .y = 10, .width = 40, .height = 40}),
       ShownNode(5, app::NodeKind::kScroll, kScroll1Box)});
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

// ----- Boxes that report presses (canvas-slider R5 to R8).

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

using BoxKind = app::BoxPointerKind;
using Sent = std::vector<std::pair<std::uint32_t, BoxKind>>;

// The node and kind of each `box-pointer` the effects ask for.
Sent BoxesOf(const Effects &effects) {
  Sent sent;
  for (const app::BoxPointer &pointer : effects.box_pointers) {
    sent.emplace_back(pointer.node, pointer.kind);
  }
  return sent;
}

// The box 40 at (60, 0) of 35 by 35 with the box 41 at (65, 5) of 10 by 10
// in it, and the button 42 at (80, 20) of 10 by 10, also in box 40.
void SetAreas(Fixture &fixture, std::uint8_t inner = 7,
              bool inner_enabled = true) {
  fixture.SetPointerBox(40, 0, 60, 0, 35, 35);
  fixture.SetPointerBox(41, 40, 5, 5, 10, 10, inner, inner_enabled);
  fixture.SetButtonIn(42, 40, 20, 20, 10, 10);
}

// Whether a right press and release on box 41 of the areas reach no box.
bool RightPressIsSilent(std::uint8_t inner, bool inner_enabled) {
  Fixture fixture;
  SetAreas(fixture, inner, inner_enabled);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  const Effects down = Press(interaction, frame, 66, 6, worker::Button::kRight);
  const Effects up = Release(interaction, frame, 66, 6, worker::Button::kRight);
  return down.box_pointers.empty() && up.box_pointers.empty();
}

// Covers: canvas-slider R5, R7, R11, R19: a press on a box is reported, stays
// pressed wherever the pointer goes, and moves no focus.
void TestAPressOnABoxIsReportedUntilItsReleaseAndMovesNoFocus() {
  Fixture fixture;
  SetAreas(fixture);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnFocus(true, frame);
  const std::optional<std::uint32_t> focused = interaction.Focused();
  const Effects down = Press(interaction, frame, 62, 30);
  Expect(BoxesOf(down) == Sent{{40, BoxKind::kPress}});
  Expect(down.redraw && down.events.empty());
  Expect(interaction.Focused() == focused);
  const Effects away = Move(interaction, frame, 20, 20);
  Expect(BoxesOf(away) == Sent{{40, BoxKind::kDrag}});
  Expect(interaction.States(40).pressed);
  Expect(!interaction.States(5).hover);
  const Effects up = Release(interaction, frame, 20, 20);
  Expect(BoxesOf(up) == Sent{{40, BoxKind::kRelease}});
  Expect(up.redraw && !interaction.States(40).pressed);
  Expect(interaction.States(5).hover);
  Expect(Move(interaction, frame, 62, 30).box_pointers.empty());
}

// Covers: canvas-slider R17: a press on a slider's box, which can have the
// focus, moves none, from the press to the release.
void TestAPressOnASliderBoxMovesNoFocus() {
  Fixture fixture;
  fixture.SetSliderBox(31, 60, 0, 35, 35);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnFocus(true, frame);
  const std::optional<std::uint32_t> focused = interaction.Focused();
  Expect(focused.has_value() && focused != 31U);
  Expect(BoxesOf(Press(interaction, frame, 62, 30)) ==
         Sent{{31, BoxKind::kPress}});
  Expect(interaction.Focused() == focused);
  (void)Move(interaction, frame, 70, 30);
  (void)Release(interaction, frame, 70, 30);
  Expect(interaction.Focused() == focused);
}

// Covers: canvas-slider R5, R6: only the innermost box under the press hears
// it, with the event's own modifiers, and when it is disabled or takes no
// press of the button, none does.
void TestOnlyTheInnermostBoxUnderThePressHearsIt() {
  Fixture fixture;
  SetAreas(fixture);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  worker::Pointer press = At(worker::PointerKind::kPress, 66, 6);
  press.modifiers = 9;
  const Effects down = interaction.OnPointer(press, frame);
  Expect(BoxesOf(down) == Sent{{41, BoxKind::kPress}});
  Expect(!down.box_pointers.empty() &&
         down.box_pointers.front().modifiers == 9);
  Expect(RightPressIsSilent(7, false));
  Expect(RightPressIsSilent(1, true));
}

// Covers: canvas-slider R5, R11: a right or middle press reaches a box, and a
// control in it takes its own presses of any button.
void TestAControlInABoxTakesItsOwnPressesOfAnyButton() {
  Fixture fixture;
  SetAreas(fixture);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(BoxesOf(Press(interaction, frame, 62, 30, worker::Button::kMiddle)) ==
         Sent{{40, BoxKind::kPress}});
  (void)Release(interaction, frame, 62, 30, worker::Button::kMiddle);
  Expect(Press(interaction, frame, 85, 25, worker::Button::kRight)
             .box_pointers.empty());
  (void)Release(interaction, frame, 85, 25, worker::Button::kRight);
  const Effects down = Press(interaction, frame, 85, 25);
  Expect(down.box_pointers.empty() && down.events.size() == 1);
}

// Covers: canvas-slider R5, R11: a linked label in a box takes its own presses
// of any button, as a control does.
void TestALinkedLabelInABoxTakesItsOwnPressesOfAnyButton() {
  Fixture fixture;
  SetAreas(fixture);
  fixture.SetLabelIn(43, 40, 13);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  for (const worker::Button button :
       {worker::Button::kLeft, worker::Button::kRight,
        worker::Button::kMiddle}) {
    Expect(Press(interaction, frame, 65, 28, button).box_pointers.empty());
    Expect(Release(interaction, frame, 65, 28, button).box_pointers.empty());
  }
}

// Covers: canvas-slider R8: while a press on a box holds, presses and
// releases of other buttons give nothing anywhere.
void TestWhileABoxIsPressedOtherButtonsGiveNothing() {
  Fixture fixture;
  SetAreas(fixture);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)Press(interaction, frame, 62, 30, worker::Button::kRight);
  const Effects second = Press(interaction, frame, 85, 25);
  Expect(second.box_pointers.empty() && second.events.empty());
  const Effects over = Release(interaction, frame, 85, 25);
  Expect(over.box_pointers.empty() && over.events.empty());
  Expect(BoxesOf(Release(interaction, frame, 62, 30, worker::Button::kRight)) ==
         Sent{{40, BoxKind::kRelease}});
}

// Covers: canvas-slider R8: a button already held on another control leaves a
// press on a box with nothing, and its release too.
void TestAPressOnABoxWhileAnotherButtonIsHeldGivesNothing() {
  Fixture fixture;
  SetAreas(fixture);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)Press(interaction, frame, 85, 25);
  Expect(Press(interaction, frame, 62, 30, worker::Button::kRight)
             .box_pointers.empty());
  Expect(Move(interaction, frame, 62, 30).box_pointers.empty());
  Expect(Release(interaction, frame, 62, 30, worker::Button::kRight)
             .box_pointers.empty());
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
  ResolvedFrame frame = FrameWithScroll1(
      {ShownNode(3, app::NodeKind::kRegion,
                 {.x = 90, .y = 30, .width = 30, .height = 20}),
       ShownNode(4, app::NodeKind::kRegion,
                 {.x = 15, .y = 15, .width = 20, .height = 20}),
       ShownNode(5, app::NodeKind::kField,
                 {.x = 15, .y = 60, .width = 60, .height = 20}),
       ShownNode(7, app::NodeKind::kScroll,
                 {.x = 90, .y = 25, .width = 40, .height = 40})});
  frame.nodes.at(1).scroll_y.band = {
      .x = 98, .y = 10, .width = 12, .height = 80};
  frame.nodes.at(1).scroll_y.thumb = {
      .x = 100, .y = 20, .width = 8, .height = 30};
  return frame;
}

Bars Kinds(const Effects &effects) {
  Bars kinds;
  for (const BarCall &call : effects.bars) {
    kinds.push_back(call.kind);
  }
  return kinds;
}

// Covers: canvas-slider R9: a box disabled or left without the button held
// gets one `cancel`, after which the button still down starts nothing and its
// release sends nothing.
void TestAPressThatLosesItsBoxIsCancelledOnce() {
  using solibre::display::NodeState;
  for (const auto &[state, buttons] :
       {std::pair{NodeState::kDisabled, std::uint8_t{7}},
        std::pair{NodeState::kGone, std::uint8_t{7}},
        std::pair{NodeState::kEnabled, std::uint8_t{0}},
        std::pair{NodeState::kEnabled, std::uint8_t{6}}}) {
    Fixture fixture;
    SetAreas(fixture);
    const ResolvedFrame frame = fixture.Frame();
    Interaction interaction(1);
    (void)Press(interaction, frame, 62, 30);
    const auto retain = [&] {
      return interaction.Retain([&](std::uint32_t) { return state; },
                                [&](std::uint32_t) { return buttons; });
    };
    const Effects ended = retain();
    Expect(BoxesOf(ended) == Sent{{40, BoxKind::kCancel}});
    Expect(ended.redraw && !interaction.States(40).pressed);
    Expect(retain().box_pointers.empty());
    Expect(Move(interaction, frame, 63, 30).box_pointers.empty());
    Expect(Press(interaction, frame, 62, 30, worker::Button::kRight)
               .box_pointers.empty());
    Expect(Release(interaction, frame, 62, 30, worker::Button::kRight)
               .box_pointers.empty());
    Expect(Release(interaction, frame, 62, 30).box_pointers.empty());
  }
}

// Covers: canvas-slider R11: a press in a scroll bar's band goes to the bar,
// not to a box under it.
void TestAPressInAScrollBarsBandIsNotABoxes() {
  ResolvedFrame frame = BarFrame();
  frame.nodes.push_back(ShownNode(
      9, app::NodeKind::kBox, {.x = 90, .y = 70, .width = 20, .height = 20}));
  frame.nodes.back().pointer_buttons = 7;
  Interaction interaction(1);
  const Effects band = Press(interaction, frame, 100, 75);
  Expect(band.box_pointers.empty() && !band.bars.empty());
  (void)Release(interaction, frame, 100, 75);
  Expect(BoxesOf(Press(interaction, frame, 92, 75)) ==
         Sent{{9, BoxKind::kPress}});
}

// Covers: canvas-slider R21: each of a two-way view's bars is hovered alone,
// so crossing from one to the other leaves the first and enters the second.
void TestCrossingFromOneBarToTheOtherLeavesOneAndEntersTheOther() {
  ResolvedFrame frame = BarFrame();
  frame.nodes.at(1).scroll_x.band = {
      .x = 10, .y = 78, .width = 88, .height = 12};
  Interaction interaction(1);
  const Effects down = Move(interaction, frame, 100, 35);
  Expect(Kinds(down) == (Bars{BarKind::kOver}));
  Expect(!down.bars.back().horizontal);
  const Effects across = Move(interaction, frame, 40, 84);
  Expect(Kinds(across) == (Bars{BarKind::kLeave, BarKind::kOver}));
  Expect(across.bars.size() == 2 && !across.bars.front().horizontal &&
         across.bars.back().horizontal);
  const Effects left = Move(interaction, frame, 40, 40);
  Expect(Kinds(left) == (Bars{BarKind::kLeave}));
  Expect(left.bars.size() == 1 && left.bars.front().horizontal);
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
  Expect(!interaction.ThumbHovered(1, ScrollAxis::kY));
  Expect(Move(interaction, frame, 104, 30).redraw);
  Expect(interaction.ThumbHovered(1, ScrollAxis::kY));
  Expect(Move(interaction, frame, 104, 70).redraw);
  Expect(!interaction.ThumbHovered(1, ScrollAxis::kY));
  (void)Move(interaction, frame, 104, 30);
  (void)Press(interaction, frame, 104, 30);
  // A press holds: the thumb has its pressed colour, not its hover one.
  Expect(!interaction.ThumbHovered(1, ScrollAxis::kY));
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

// Covers: canvas-slider R9: a core that restarts loses the release, so a
// thumb's drag ends.
void TestForgottenPressesEndAThumbsDrag() {
  const ResolvedFrame frame = BarFrame();
  Interaction interaction(1);
  (void)Move(interaction, frame, 104, 30);
  (void)Press(interaction, frame, 104, 30);

  const Effects forgotten = interaction.ForgetPresses(frame);

  Expect(Kinds(forgotten) == (Bars{BarKind::kDragEnd}));
  Expect(Kinds(Move(interaction, frame, 104, 40)).empty());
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
  Expect(!interaction.ThumbHovered(1, ScrollAxis::kY));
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
  Expect(!other.ThumbHovered(1, ScrollAxis::kY));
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

// Covers: toolkit-parts R74
void TestTheCursorIsThePointerOverAnEnabledLinkAndTheArrowOverOtherButtons() {
  const auto shape = [](Fixture &fixture, std::uint32_t node) {
    const ResolvedFrame frame = fixture.Frame();
    for (const ResolvedNode &entry : frame.nodes) {
      if (entry.id == node) {
        return solibre::display::CursorOver(&entry);
      }
    }
    return worker::CursorShape::kText;
  };
  Fixture fixture;
  fixture.SetLink(true);
  Expect(shape(fixture, 9) == worker::CursorShape::kPointer);
  // A button of no role, and a disabled link, have the arrow.
  Expect(shape(fixture, 15) == worker::CursorShape::kArrow);
  fixture.SetLink(false);
  Expect(shape(fixture, 9) == worker::CursorShape::kArrow);
}

// Covers: toolkit-parts R3, R4
constexpr std::uint8_t kSuperBit = 1;
constexpr std::uint8_t kShiftBit = 2;
constexpr std::uint8_t kAltBit = 4;
constexpr std::uint8_t kCtrlBit = 8;

void TestTheHeldModifiersAreFourBitsOfEitherKeyOfAPair() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(interaction.HeldModifiers() == 0);
  (void)interaction.OnKey(Key(keys::kSuperRight), frame);
  (void)interaction.OnKey(Key(keys::kShiftLeft), frame);
  Expect(interaction.HeldModifiers() == (kSuperBit | kShiftBit));
  (void)interaction.OnKey(Key(keys::kAltLeft), frame);
  (void)interaction.OnKey(Key(keys::kControlRight), frame);
  Expect(interaction.HeldModifiers() ==
         (kSuperBit | kShiftBit | kAltBit | kCtrlBit));
  (void)interaction.OnKey(Key(keys::kShiftLeft, false), frame);
  Expect(interaction.HeldModifiers() == (kSuperBit | kAltBit | kCtrlBit));
  // AltGr is not Alt.
  (void)interaction.OnKey(Key(keys::kIsoLevel3Shift), frame);
  Expect(interaction.HeldModifiers() == (kSuperBit | kAltBit | kCtrlBit));
  (void)interaction.OnFocus(true, frame);
  (void)interaction.OnFocus(false, frame);
  Expect(interaction.HeldModifiers() == 0);
}

void TestAClickCarriesTheModifiersHeldAtItsRelease() {
  ClickRig rig;
  (void)rig.interaction.OnKey(Key(keys::kShiftLeft), rig.frame);
  (void)rig.interaction.OnKey(Key(keys::kControlLeft), rig.frame);
  (void)rig.interaction.OnPointer(
      At(worker::PointerKind::kPress, 20, 20, worker::Button::kLeft, 1000),
      rig.frame);
  // Shift is let go before the release: the click has the Control alone.
  (void)rig.interaction.OnKey(Key(keys::kShiftLeft, false), rig.frame);
  const Effects up = rig.interaction.OnPointer(
      At(worker::PointerKind::kRelease, 20, 20, worker::Button::kLeft, 2000),
      rig.frame);
  Expect(up.events.at(0).kind == RegionKind::kReleased);
  Expect(up.events.at(1).kind == RegionKind::kClicked);
  Expect(up.events.at(1).modifiers == kCtrlBit);
}

void TestAClickWithNoModifierHeldCarriesNone() {
  ClickRig rig;
  const Effects down = rig.interaction.OnPointer(
      At(worker::PointerKind::kPress, 20, 20, worker::Button::kLeft, 1000),
      rig.frame);
  Expect(down.events.at(0).modifiers == 0);
  const Effects up = rig.interaction.OnPointer(
      At(worker::PointerKind::kRelease, 20, 20, worker::Button::kLeft, 2000),
      rig.frame);
  Expect(up.events.at(1).modifiers == 0);
}

void TestAKeyClickCarriesTheModifiersHeldAtTheKeysRelease() {
  ClickRig rig;
  (void)rig.interaction.OnFocus(true, rig.frame);
  (void)rig.interaction.OnKey(Key(keys::kTab), rig.frame);
  (void)rig.interaction.OnKey(Key(keys::kTab), rig.frame);
  Expect(rig.interaction.Focused() == 9);
  (void)rig.interaction.OnKey(Key(keys::kSpace), rig.frame);
  (void)rig.interaction.OnKey(Key(keys::kAltRight), rig.frame);
  const Effects up = rig.interaction.OnKey(Key(keys::kSpace, false), rig.frame);
  Expect(up.events.at(1).kind == RegionKind::kClicked);
  Expect(up.events.at(1).modifiers == kAltBit);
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

// Covers: files-app R42: the window's first field passes over a field that
// stays out of first focus, a window of only such fields gains keyboard focus
// with no focused control, and a press still focuses the field.
void TestTheFirstFocusPassesOverAFieldThatStaysOut() {
  Fixture fixture;
  fixture.SetField(16, 80, 70, 40, 20, true);
  fixture.SetField(13, 10, 70, 60, 20, true, false);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnFocus(true, frame);
  Expect(interaction.Focused() == 16);

  Fixture only;
  only.SetField(13, 10, 70, 60, 20, true, false);
  const ResolvedFrame lone = only.Frame();
  Interaction none(1);
  (void)none.OnFocus(true, lone);
  Expect(none.KeyboardFocus() && !none.Focused().has_value());
  const Effects pressed =
      none.OnPointer(At(worker::PointerKind::kPress, 20, 80), lone);
  Expect(none.Focused() == 13);
  Expect(pressed.field_focus ==
         std::vector<FieldFocus>{{.node = 13, .focused = true}});
}

// A window of fields 13 and 16, which stay out of first focus, with button 9.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct FocusRig {
  FocusRig() {
    fixture.SetField(13, 10, 70, 60, 20, true, false);
    fixture.SetField(16, 80, 70, 40, 20, true, false);
    frame = fixture.Frame();
  }
  Fixture fixture;
  ResolvedFrame frame;
  Interaction interaction{1};
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Covers: files-app R37, R44: a request takes an enabled field of the frame
// at once while the window has keyboard focus, and tells of the two fields.
void TestAFocusRequestTakesAFieldAtOnceWithKeyboardFocus() {
  FocusRig rig;
  (void)rig.interaction.OnFocus(true, rig.frame);
  const Effects first = rig.interaction.RequestFocus(13, rig.frame);
  Expect(rig.interaction.Focused() == 13);
  Expect(first.field_focus ==
         std::vector<FieldFocus>{{.node = 13, .focused = true}});
  Expect(first.redraw && first.reveal == std::optional<NodeId>(13));
  const Effects second = rig.interaction.RequestFocus(16, rig.frame);
  Expect(rig.interaction.Focused() == 16);
  const std::vector<FieldFocus> moved{{.node = 13, .focused = false},
                                      {.node = 16, .focused = true}};
  Expect(second.field_focus == moved);
  const Effects again = rig.interaction.RequestFocus(16, rig.frame);
  Expect(again.field_focus.empty() && !again.redraw);
}

// Covers: toolkit-showcase R4: a request takes any enabled control that takes
// the focus, a button too.
void TestAFocusRequestTakesAnEnabledButtonToo() {
  FocusRig rig;
  (void)rig.interaction.OnFocus(true, rig.frame);
  (void)rig.interaction.RequestFocus(13, rig.frame);
  (void)rig.interaction.RequestFocus(9, rig.frame);
  Expect(rig.interaction.Focused() == 9);
}

// Covers: files-app R37: a disabled field, a vanished one and a node that
// is no control take no focus, and nothing else changes.
void TestAFocusRequestForAnotherNodeTakesNone() {
  FocusRig rig;
  (void)rig.interaction.OnFocus(true, rig.frame);
  (void)rig.interaction.RequestFocus(13, rig.frame);
  for (const NodeId node : {14U, 99U, 5U}) {
    const Effects effects = rig.interaction.RequestFocus(node, rig.frame);
    Expect(rig.interaction.Focused() == 13);
    Expect(effects.field_focus.empty() && !effects.redraw);
  }
}

// Covers: files-app R37: without keyboard focus a request is kept and taken
// when the window gains it, in place of the first field, the last request
// winning.
void TestAFocusRequestWaitsForKeyboardFocusInPlaceOfTheFirstField() {
  Fixture fixture;
  fixture.SetField(16, 80, 70, 40, 20, true);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  const Effects waiting = interaction.RequestFocus(16, frame);
  Expect(!interaction.Focused().has_value() && waiting.field_focus.empty());
  (void)interaction.RequestFocus(13, frame);
  const Effects gained = interaction.OnFocus(true, frame);
  Expect(interaction.Focused() == 13);
  Expect(gained.field_focus ==
         std::vector<FieldFocus>{{.node = 13, .focused = true}});
  Expect(gained.reveal == std::optional<NodeId>(13));
  // It was spent: later the focus is where it was left.
  (void)interaction.OnFocus(false, frame);
  Expect(interaction.OnFocus(true, frame).field_focus.empty());
  Expect(interaction.Focused() == 13);
}

void TestAKeptFocusRequestForAFieldThatIsGoneTakesNoneAndNoFirstField() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.RequestFocus(14, frame);
  (void)interaction.OnFocus(true, frame);
  Expect(!interaction.Focused().has_value());
  Interaction vanished(1);
  (void)vanished.RequestFocus(99, frame);
  (void)vanished.OnFocus(true, frame);
  Expect(!vanished.Focused().has_value());
}

// Covers: files-app R43: a clear leaves no focused control, tells of the
// field it took the focus from, and drops a request kept.
void TestAClearLeavesNoFocusedControl() {
  FocusRig rig;
  (void)rig.interaction.OnFocus(true, rig.frame);
  (void)rig.interaction.RequestFocus(16, rig.frame);
  const Effects cleared = rig.interaction.ClearFocus(rig.frame);
  Expect(!rig.interaction.Focused().has_value());
  Expect(cleared.field_focus ==
         std::vector<FieldFocus>{{.node = 16, .focused = false}});
  Expect(cleared.redraw);
  const Effects nothing = rig.interaction.ClearFocus(rig.frame);
  Expect(nothing.field_focus.empty() && !nothing.redraw);

  Interaction waiting(1);
  (void)waiting.RequestFocus(16, rig.frame);
  (void)waiting.ClearFocus(rig.frame);
  (void)waiting.OnFocus(true, rig.frame);
  Expect(!waiting.Focused().has_value());
}

void TestAClearOfAButtonsFocusTellsOfNoField() {
  FocusRig rig;
  (void)rig.interaction.OnKey(Key(keys::kTab), rig.frame);
  Expect(rig.interaction.Focused() == 9);
  const Effects cleared = rig.interaction.ClearFocus(rig.frame);
  Expect(!rig.interaction.Focused().has_value());
  Expect(cleared.field_focus.empty() && cleared.redraw);
}

// Covers: files-app R44: a field's focus changes by Tab, a press, the first
// focus and a commit that disables it, each told, and never by the window's
// keyboard focus or a field that is gone.
void TestEachCauseOfAFieldsFocusChangeIsTold() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(interaction.OnFocus(true, frame).field_focus ==
         std::vector<FieldFocus>{{.node = 13, .focused = true}});
  Expect(interaction.OnFocus(false, frame).field_focus.empty());
  Expect(interaction.OnFocus(true, frame).field_focus.empty());
  const Effects tab = interaction.OnKey(Key(keys::kTab), frame);
  Expect(tab.field_focus ==
         std::vector<FieldFocus>{{.node = 13, .focused = false}});
  const Effects press =
      interaction.OnPointer(At(worker::PointerKind::kPress, 20, 80), frame);
  Expect(press.field_focus ==
         std::vector<FieldFocus>{{.node = 13, .focused = true}});
  const Effects disabled = interaction.Retain(Says(13, NodeState::kDisabled));
  Expect(disabled.field_focus ==
         std::vector<FieldFocus>{{.node = 13, .focused = false}});
  Expect(!interaction.Focused().has_value());

  Interaction removed(1);
  (void)removed.OnFocus(true, frame);
  Expect(removed.Retain(Says(13, NodeState::kGone)).field_focus.empty());
  Expect(!removed.Focused().has_value());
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

// Covers: file-tracking R39: Enter on a focused field is the app's key, which
// the toolkit's text input turns into a submission; the worker submits none.
void TestEnterOnAFocusedFieldIsNotTakenAndSubmitsNothing() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Gain(interaction, frame);
  const Effects down = interaction.OnKey(Key(keys::kReturn), frame);
  Expect(!down.taken);
  Expect(down.events.empty());
  const Effects up = interaction.OnKey(Key(keys::kReturn, false), frame);
  Expect(!up.taken);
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
  return {.keysym = keysym, .text = text, .pressed = true};
}

using KeyTable = std::vector<std::uint32_t>;

// The keys that edit a field and a text area alike, with no modifier held.
KeyTable EditingKeys() {
  return {keys::kLeft, keys::kRight,     keys::kHome,
          keys::kEnd,  keys::kBackSpace, keys::kDelete};
}

// Covers: file-tracking R39: a plain field edits nothing in the worker: no
// editing key, typed text or modified key is taken or becomes an edit, so each
// goes to the app as a `key`, which the toolkit's text input answers.
void TestAPlainFieldTakesNoKeyAndMakesNoEdit() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Gain(interaction, frame);
  for (const std::uint32_t keysym : EditingKeys()) {
    const Effects effects = interaction.OnKey(Key(keysym), frame);
    Expect(!effects.taken);
    Expect(effects.events.empty());
    Expect(!interaction.OnKey(Key(keysym, false), frame).taken);
  }
  const Effects typed = interaction.OnKey(Typed(keys::kLowerA, "a"), frame);
  Expect(!typed.taken);
  (void)interaction.OnKey(Key(keys::kSuperLeft), frame);
  const Effects undo = interaction.OnKey(Key(keys::kLowerZ), frame);
  Expect(!undo.taken);
  (void)interaction.OnKey(Key(keys::kSuperLeft, false), frame);
  (void)interaction.OnKey(Key(keys::kControlRight), frame);
  Expect(!interaction.OnKey(Key(keys::kLeft), frame).taken);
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
  Expect(on_button.text_pointers.empty());
  Expect(!interaction.OnKey(Typed(keys::kLowerA, "a"), frame).taken);
}

// The frame with the text of field 13 drawn from device x 5, as a field with
// text has it, so a pointer's place in the text is told from the window's.
ResolvedFrame WithFieldTextAt5(ResolvedFrame frame) {
  for (ResolvedNode &node : frame.nodes) {
    if (node.id == 13) {
      node.text_origin = {.x = 5, .y = 0};
    }
  }
  return frame;
}

// Covers: file-tracking R39, R44: a press on a plain field is a text pointer
// at its place in the field's text, with the keys held and the event's time in
// milliseconds, and no edit of the worker's.
void TestAPressOnAFieldIsATextPointerAtItsPointAndAShiftPressSaysSo() {
  Fixture fixture;
  const ResolvedFrame frame = WithFieldTextAt5(fixture.Frame());
  Interaction interaction(1);
  const Effects press = interaction.OnPointer(
      At(worker::PointerKind::kPress, 20, 80, worker::Button::kLeft, 7'000),
      frame);
  Expect(press.events.empty());
  Expect(press.text_pointers.size() == 1);
  const app::TextPointer &pointer = press.text_pointers.at(0);
  Expect(pointer.window == 1 && pointer.node == 13);
  Expect(pointer.kind == app::TextPointerKind::kPress);
  Expect(pointer.x == 15 && pointer.y == 0 && pointer.paragraph == 0);
  Expect(pointer.serial == 0 && pointer.count == 1);
  Expect(pointer.modifiers == 0 && pointer.time == 7);
  (void)interaction.OnPointer(At(worker::PointerKind::kRelease, 20, 80), frame);
  (void)interaction.OnKey(Key(keys::kShiftRight), frame);
  const Effects shifted =
      interaction.OnPointer(At(worker::PointerKind::kPress, 30, 80), frame);
  Expect(shifted.text_pointers.at(0).modifiers == 2);
}

void TestMotionWithAFieldPressedDragsEvenOutsideItAndStopsAtTheRelease() {
  Fixture fixture;
  const ResolvedFrame frame = WithFieldTextAt5(fixture.Frame());
  Interaction interaction(1);
  Expect(interaction.OnPointer(At(worker::PointerKind::kMotion, 30, 80), frame)
             .text_pointers.empty());
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 20, 80), frame);
  const Effects drag = interaction.OnPointer(
      At(worker::PointerKind::kMotion, 150, 5, worker::Button::kLeft, 9'000),
      frame);
  Expect(drag.text_pointers.size() == 1);
  const app::TextPointer &pointer = drag.text_pointers.at(0);
  Expect(pointer.node == 13 && pointer.kind == app::TextPointerKind::kDrag);
  Expect(pointer.x == 145 && pointer.time == 9);
  (void)interaction.OnPointer(At(worker::PointerKind::kRelease, 20, 80), frame);
  Expect(interaction.OnPointer(At(worker::PointerKind::kMotion, 40, 80), frame)
             .text_pointers.empty());
}

void TestAPressOnAButtonOrARegionMakesNoEdit() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(interaction.OnPointer(At(worker::PointerKind::kPress, 110, 70), frame)
             .text_pointers.empty());
  Expect(interaction.OnPointer(At(worker::PointerKind::kMotion, 20, 80), frame)
             .text_pointers.empty());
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
  ResolvedNode area =
      AreaNode(kArea, {.x = 100, .y = 80, .width = 80, .height = 20}, true);
  area.scroll_y.band = {.x = 175, .y = 80, .width = 5, .height = 20};
  area.scroll_y.thumb = {.x = 175, .y = 80, .width = 5, .height = 10};
  frame.nodes.push_back(area);
  frame.nodes.push_back(AreaNode(
      kDisabledArea, {.x = 180, .y = 0, .width = 20, .height = 10}, false));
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
  Expect(effects.events.empty());
  const AreaEdit edit = OnlyAreaEdit(effects);
  Expect(edit.kind == AreaEdit::Kind::kPress && edit.node == kArea);
  Expect(edit.x == 120 && edit.y == 90 && edit.time == 7000);
  Expect(edit.modifiers == 0);
}

void TestAPressWithShiftSaysSo() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  (void)interaction.OnKey(Key(keys::kShiftLeft), frame);
  const Effects effects =
      interaction.OnPointer(At(worker::PointerKind::kPress, 120, 90), frame);
  Expect(OnlyAreaEdit(effects).modifiers == 2);
}

// A left press on the area, held.
void PressTheArea(Interaction &interaction, const ResolvedFrame &frame) {
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, 120, 90), frame);
}

// `ended` released the area's drag, and motion drags it no more.
void ExpectTheDragOver(Interaction &interaction, const ResolvedFrame &frame,
                       const Effects &ended) {
  const AreaEdit release = OnlyAreaEdit(ended);
  Expect(release.kind == AreaEdit::Kind::kRelease && release.node == kArea);
  Expect(interaction.OnPointer(At(worker::PointerKind::kMotion, 60, 95), frame)
             .area_edits.empty());
}

void TestMotionWithTheAreaPressedDragsAndTheReleaseEndsIt() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  PressTheArea(interaction, frame);
  const AreaEdit drag = OnlyAreaEdit(
      interaction.OnPointer(At(worker::PointerKind::kMotion, 50, 95), frame));
  Expect(drag.kind == AreaEdit::Kind::kDrag && drag.node == kArea);
  Expect(drag.x == 50 && drag.y == 95);
  const Effects released =
      interaction.OnPointer(At(worker::PointerKind::kRelease, 50, 95), frame);
  ExpectTheDragOver(interaction, frame, released);
}

// Covers: canvas-slider R9: a core that restarts loses the release, so a text
// area's drag is released.
void TestForgottenPressesReleaseATextAreasDrag() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  PressTheArea(interaction, frame);

  const Effects forgotten = interaction.ForgetPresses(frame);

  ExpectTheDragOver(interaction, frame, forgotten);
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
  const ResolvedNode enabled =
      AreaNode(kArea, {.x = 0, .y = 0, .width = 10, .height = 10}, true);
  const ResolvedNode disabled =
      AreaNode(kArea, {.x = 0, .y = 0, .width = 10, .height = 10}, false);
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
  only.nodes.push_back(
      AreaNode(kArea, {.x = 0, .y = 0, .width = 100, .height = 100}, true));
  Interaction interaction(1);
  Gain(interaction, only);
  Expect(interaction.Focused() == kArea);
  ResolvedFrame disabled;
  disabled.scale = 1;
  disabled.nodes.push_back(
      AreaNode(kArea, {.x = 0, .y = 0, .width = 100, .height = 100}, false));
  Interaction other(1);
  Gain(other, disabled);
  Expect(!other.Focused().has_value());
}

// Covers: file-tracking R39: an area edits nothing in the worker: no key,
// typed text, Enter or Tab is taken or becomes an edit, so each goes to the
// app as a `key`; Tab leaves the focus where it is, and Enter submits
// nothing.
void TestAnAreaTakesNoKeyAndMakesNoEdit() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  FocusTheArea(interaction, frame);
  KeyTable table = EditingKeys();
  table.insert(table.end(),
               {keys::kUp, keys::kDown, keys::kPageUp, keys::kPageDown});
  for (const std::uint32_t keysym : table) {
    const Effects effects = interaction.OnKey(Key(keysym), frame);
    Expect(!effects.taken);
    Expect(effects.area_edits.empty());
    Expect(!interaction.OnKey(Key(keysym, false), frame).taken);
  }
  for (const std::uint32_t keysym :
       {keys::kReturn, keys::kKeypadEnter, keys::kTab}) {
    const Effects effects = interaction.OnKey(Key(keysym), frame);
    Expect(!effects.taken && effects.area_edits.empty());
    Expect(interaction.Focused() == kArea);
  }
  const Effects typed = interaction.OnKey(Typed(keys::kLowerA, "a"), frame);
  Expect(!typed.taken && typed.area_edits.empty());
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

// Covers: file-tracking R40: the focus an area takes or loses is the text
// input's alone: it is `area`, and no field's.
void TestTheFocusAnAreaTakesAndLosesIsMarkedAsAnAreas() {
  Fixture fixture;
  const ResolvedFrame frame = WithAreas(fixture.Frame());
  Interaction interaction(1);
  const Effects gained = interaction.OnPointer(
      At(worker::PointerKind::kPress, 120, 90, worker::Button::kLeft, 7000),
      frame);
  Expect(interaction.Focused() == kArea);
  Expect(!gained.field_focus.empty() && gained.field_focus.back().area &&
         gained.field_focus.back().focused);
  (void)interaction.OnPointer(At(worker::PointerKind::kRelease, 120, 90),
                              frame);
  interaction.Retain(Says(kArea, NodeState::kDisabled));
  Expect(!interaction.Focused().has_value());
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
    Expect(!effects.taken && effects.area_edits.empty());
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

// ----- Choices (toolkit-showcase R22, R23).

// A checkbox 30, and a radio group of 31 (on), 32 and 33, in a row at the
// bottom, 25 units each from x = 100.
constexpr std::uint32_t kCheckbox = 30;
constexpr std::uint32_t kFirstOption = 31;
constexpr std::uint32_t kSecondOption = 32;
constexpr std::uint32_t kThirdOption = 33;

ResolvedFrame WithChoices(Fixture &fixture) {
  fixture.SetChoice(kCheckbox, 0, app::ChoiceShape::kBox,
                    app::ChoiceState::kOff);
  fixture.SetChoice(kFirstOption, 100, app::ChoiceShape::kRadio,
                    app::ChoiceState::kOn);
  fixture.SetChoice(kSecondOption, 130, app::ChoiceShape::kRadio,
                    app::ChoiceState::kOff);
  fixture.SetChoice(kThirdOption, 160, app::ChoiceShape::kRadio,
                    app::ChoiceState::kOff);
  return fixture.Frame();
}

// The window's focus is the node, asked for by name.
void FocusTheChoice(Interaction &interaction, const ResolvedFrame &frame,
                    std::uint32_t node) {
  Gain(interaction, frame);
  (void)interaction.RequestFocus(node, frame);
  Expect(interaction.Focused() == node);
}

// Covers: toolkit-showcase R22: a left click on a choice flips it, as a
// switch's does, sending no region event.
void TestALeftClickOnAChoiceFlipsIt() {
  Fixture fixture;
  const ResolvedFrame frame = WithChoices(fixture);
  Interaction interaction(1);
  const Effects down =
      interaction.OnPointer(At(worker::PointerKind::kPress, 5, 90), frame);
  Expect(down.flips.empty() && down.events.empty());
  Expect(interaction.States(kCheckbox).pressed);
  const Effects up =
      interaction.OnPointer(At(worker::PointerKind::kRelease, 5, 90), frame);
  Expect(up.flips == Flips{kCheckbox});
  Expect(up.events.empty());
  Expect(!interaction.States(kCheckbox).pressed);
}

// Covers: toolkit-showcase R22: Space on a focused choice flips it at the
// release.
void TestSpaceOnAFocusedChoiceFlipsItAtTheRelease() {
  Fixture fixture;
  const ResolvedFrame frame = WithChoices(fixture);
  Interaction interaction(1);
  FocusTheChoice(interaction, frame, kCheckbox);
  const Effects down = interaction.OnKey(Key(keys::kSpace), frame);
  Expect(down.taken && down.flips.empty() && down.events.empty());
  const Effects up = interaction.OnKey(Key(keys::kSpace, false), frame);
  Expect(up.taken && up.flips == Flips{kCheckbox} && up.events.empty());
  const Effects enter = interaction.OnKey(Key(keys::kReturn), frame);
  Expect(!enter.taken);
}

// Covers: controls-state-in-app-part-1 R13: Space on a focused radio option is
// taken and shows the option pressed, and gives nothing at its release.
void TestSpaceOnARadioOptionShowsItPressedAndGivesNothing() {
  Fixture fixture;
  const ResolvedFrame frame = WithChoices(fixture);
  Interaction interaction(1);
  FocusTheChoice(interaction, frame, kSecondOption);
  const Effects down = interaction.OnKey(Key(keys::kSpace), frame);
  Expect(down.taken && interaction.States(kSecondOption).pressed);
  const Effects up = interaction.OnKey(Key(keys::kSpace, false), frame);
  Expect(up.taken && up.redraw && !interaction.States(kSecondOption).pressed);
  Expect(up.flips.empty() && up.events.empty());
}

// Covers: controls-state-in-app-part-1 R11: an arrow on a radio option is the
// app's key: it isn't taken, selects nothing and leaves the focus.
void TestAnArrowOnARadioOptionIsNotTaken() {
  Fixture fixture;
  const ResolvedFrame frame = WithChoices(fixture);
  Interaction interaction(1);
  FocusTheChoice(interaction, frame, kFirstOption);
  for (const std::uint32_t keysym :
       {keys::kRight, keys::kDown, keys::kLeft, keys::kUp}) {
    const Effects arrow = interaction.OnKey(Key(keysym), frame);
    Expect(!arrow.taken && arrow.flips.empty());
    Expect(interaction.Focused() == kFirstOption);
    Expect(!interaction.OnKey(Key(keysym, false), frame).taken);
  }
}

// Covers: controls-state-in-app-part-1 R11: an arrow on a checkbox is not
// taken.
void TestAnArrowOnACheckboxIsNotTaken() {
  Fixture fixture;
  const ResolvedFrame frame = WithChoices(fixture);
  Interaction interaction(1);
  FocusTheChoice(interaction, frame, kCheckbox);
  const Effects arrow = interaction.OnKey(Key(keys::kRight), frame);
  Expect(!arrow.taken && arrow.flips.empty());
}

// ---- A divider (controls-state-in-app-part-1 R14, R15) -------------------

constexpr std::uint32_t kDivider = 22;

// The place across of the first `box-pointer` the effects ask for, in units.
std::optional<int> AcrossOf(const Effects &effects) {
  if (effects.box_pointers.empty()) {
    return std::nullopt;
  }
  return effects.box_pointers.front().x / kPointsPerUnit;
}

// Covers: controls-state-in-app-part-1 R14, R15: a left press within 3 units
// of an enabled divider is a box press on it, with its drags and its release.
void TestAPressOnADividerIsReportedAsABoxsUntilItsRelease() {
  Fixture fixture(true);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  const Effects down = Press(interaction, frame, 52, 50);
  Expect(BoxesOf(down) == Sent{{kDivider, BoxKind::kPress}});
  Expect(AcrossOf(down) == 2 && down.redraw);
  const Effects away = Move(interaction, frame, 62, 50);
  Expect(BoxesOf(away) == Sent{{kDivider, BoxKind::kDrag}});
  Expect(AcrossOf(away) == 12);
  const Effects up = Release(interaction, frame, 90, 50);
  Expect(BoxesOf(up) == Sent{{kDivider, BoxKind::kRelease}});
  Expect(AcrossOf(up) == 40);
  Expect(Move(interaction, frame, 95, 50).box_pointers.empty());
}

// Covers: controls-state-in-app-part-1 R14: the zone is 3 units each side of
// the divider's 1-unit box: a press outside it reaches no divider.
void TestAPressOutsideThreeUnitsOfTheDividerIsNotItsOwn() {
  Fixture fixture(true);
  const ResolvedFrame frame = fixture.Frame();
  for (const int at : {46, 54}) {
    Interaction interaction(1);
    Expect(Press(interaction, frame, at, 50).box_pointers.empty());
  }
  for (const int at : {47, 53}) {
    Interaction interaction(1);
    Expect(BoxesOf(Press(interaction, frame, at, 50)) ==
           Sent{{kDivider, BoxKind::kPress}});
  }
}

// Covers: controls-state-in-app-part-1 R14: the places are from where the
// divider was at the press, so its moving under the app changes none.
void TestADragsPlacesDoNotMoveWithTheDivider() {
  Fixture fixture(true);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)Press(interaction, frame, 52, 50);
  fixture.SetDivider(true, 70);
  const ResolvedFrame moved = fixture.Frame();
  Expect(AcrossOf(Move(interaction, moved, 62, 50)) == 12);
  Expect(AcrossOf(Release(interaction, moved, 62, 50)) == 12);
}

// Covers: controls-state-in-app-part-1 R14: the drag goes on outside the
// window.
void TestADividersDragGoesOnOutsideTheWindow() {
  Fixture fixture(true);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)Press(interaction, frame, 52, 50);
  Expect(AcrossOf(Move(interaction, frame, -400, 50)) == -450);
  Expect(AcrossOf(Move(interaction, frame, 500, 50)) == 450);
}

// Covers: controls-state-in-app-part-1 R14: a disabled divider takes no
// press, nor does one pressed while another button is held.
void TestADisabledDividerOrASecondButtonStartsNoDrag() {
  Fixture fixture(true);
  const ResolvedFrame frame = fixture.Frame();
  Interaction held(1);
  (void)Press(held, frame, 150, 50, worker::Button::kRight);
  Expect(Press(held, frame, 52, 50).box_pointers.empty());
  Expect(Move(held, frame, 62, 50).box_pointers.empty());
  fixture.SetDivider(false);
  const ResolvedFrame off = fixture.Frame();
  Interaction other(1);
  Expect(Press(other, off, 52, 50).box_pointers.empty());
}

// Covers: controls-state-in-app-part-1 R14: a scroll bar's band takes a press
// before the divider beside it does.
void TestAPressInAScrollBarsBandOverADividerGoesToTheBar() {
  ResolvedFrame frame = BarFrame();
  frame.nodes.push_back(
      ShownNode(9, app::NodeKind::kDivider,
                {.x = 104, .y = 10, .width = 1, .height = 85}));
  frame.nodes.back().enabled = true;
  frame.nodes.back().pointer_buttons = 1;
  frame.nodes.back().grab = {.x = 101, .y = 10, .width = 7, .height = 85};
  frame.has_dividers = true;
  Interaction interaction(1);
  const Effects band = Press(interaction, frame, 104, 75);
  Expect(band.box_pointers.empty() && !band.bars.empty());
  (void)Release(interaction, frame, 104, 75);
  Expect(BoxesOf(Press(interaction, frame, 104, 92)) ==
         Sent{{9, BoxKind::kPress}});
}

// Covers: controls-state-in-app-part-1 R15: a core that restarts loses the
// release, so a held divider's press ends in `cancel`.
void TestForgottenPressesCancelADividersPress() {
  Fixture fixture(true);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)Press(interaction, frame, 52, 50);

  const Effects forgotten = interaction.ForgetPresses(frame);

  Expect(BoxesOf(forgotten) == Sent{{kDivider, BoxKind::kCancel}});
  Expect(Move(interaction, frame, 90, 50).box_pointers.empty());
}

// Covers: canvas-slider R9: a core that restarts loses the release, so a button
// held by Space is let go.
void TestForgottenPressesLetGoOfAButtonHeldBySpace() {
  Fixture fixture;
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnKey(Key(keys::kTab), frame);
  (void)interaction.OnKey(Key(keys::kSpace), frame);

  const Effects forgotten = interaction.ForgetPresses(frame);

  Expect(forgotten.redraw);
  Expect(!interaction.States(9).pressed);
  Expect(!interaction.OnKey(Key(keys::kSpace, false), frame).taken);
}

// Covers: toolkit-showcase R9: the pointer within 3 units of an enabled
// divider shows the left-right cursor, and a disabled one shows the arrow.
void TestTheCursorOverADividerIsAcross() {
  using Shape = solibre::display::protocol::worker::CursorShape;
  Fixture fixture(true);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kMotion, 53, 50), frame);
  Expect(interaction.Hovered() == kDivider);
  const auto node = std::ranges::find(frame.nodes, kDivider,
                                      &solibre::display::ResolvedNode::id);
  Expect(node != frame.nodes.end());
  Expect(solibre::display::CursorOver(&*node) == Shape::kAcross);
  fixture.SetDivider(false);
  const ResolvedFrame off = fixture.Frame();
  const auto disabled = std::ranges::find(off.nodes, kDivider,
                                          &solibre::display::ResolvedNode::id);
  Expect(solibre::display::CursorOver(&*disabled) == Shape::kArrow);
  Interaction other(1);
  (void)other.OnPointer(At(worker::PointerKind::kMotion, 53, 50), off);
  Expect(other.Hovered() == std::nullopt);
}

// ---- A grid (spreadsheet R20, R21, R34) ----------------------------------

using solibre::display::GridInput;
using solibre::display::GridKey;

ResolvedNode GridNode(std::uint32_t id,
                      solibre::display::protocol::app::NodeKind kind,
                      PixelRect box) {
  ResolvedNode node;
  node.id = id;
  node.kind = kind;
  node.device = box;
  node.visible = box;
  node.clip = box;
  node.enabled = true;
  return node;
}

// The window 0, a grid 2 at (10, 10) of 100 by 80, a linked field 3 at (10,
// 100), a cell editor 4 at (60, 100) that is hidden: no edit is open.
ResolvedFrame GridFrame() {
  ResolvedFrame frame;
  frame.content = {.x = 0, .y = 0, .width = 200, .height = 200};
  frame.scale = 1;
  frame.nodes.push_back(GridNode(
      0, app::NodeKind::kBox, {.x = 0, .y = 0, .width = 200, .height = 200}));
  frame.nodes.push_back(GridNode(
      2, app::NodeKind::kGrid, {.x = 10, .y = 10, .width = 100, .height = 80}));
  frame.nodes.push_back(
      GridNode(3, app::NodeKind::kField,
               {.x = 10, .y = 100, .width = 40, .height = 20}));
  frame.nodes.push_back(
      GridNode(4, app::NodeKind::kField,
               {.x = 60, .y = 100, .width = 40, .height = 20}));
  frame.nodes.at(2).grid_linked = true;
  frame.nodes.at(3).hidden = true;
  frame.nodes.at(3).visible = {};
  return frame;
}

Interaction FocusedGrid(const ResolvedFrame &frame) {
  Interaction interaction(1);
  (void)interaction.OnFocus(true, frame);
  Expect(interaction.Focused() == 2U);
  return interaction;
}

// Covers: spreadsheet R34: the first focus is the first grid.
void TestTheFirstFocusIsTheGrid() {
  const ResolvedFrame frame = GridFrame();
  Interaction interaction(1);
  const Effects effects = interaction.OnFocus(true, frame);
  Expect(interaction.Focused() == 2U);
  Expect(effects.reveal == 2U);
}

// Covers: spreadsheet R34: a grid's keys go to its editor in the app, as
// `key`s, and are never a traversal.
void TestAFocusedGridsKeysGoToItsEditorAndAreTaken() {
  const ResolvedFrame frame = GridFrame();
  struct Row {
    std::uint32_t keysym;
    GridKey key;
  };
  for (const Row &row :
       {Row{.keysym = keys::kLeft, .key = GridKey::kLeft},
        Row{.keysym = keys::kRight, .key = GridKey::kRight},
        Row{.keysym = keys::kUp, .key = GridKey::kUp},
        Row{.keysym = keys::kDown, .key = GridKey::kDown},
        Row{.keysym = keys::kTab, .key = GridKey::kTab},
        Row{.keysym = keys::kIsoLeftTab, .key = GridKey::kShiftTab},
        Row{.keysym = keys::kReturn, .key = GridKey::kEnter},
        Row{.keysym = keys::kKeypadEnter, .key = GridKey::kEnter},
        Row{.keysym = keys::kEscape, .key = GridKey::kEscape},
        Row{.keysym = keys::kBackSpace, .key = GridKey::kBackSpace},
        Row{.keysym = keys::kDelete, .key = GridKey::kDelete},
        Row{.keysym = keys::kF2, .key = GridKey::kF2}}) {
    Interaction interaction = FocusedGrid(frame);
    const Effects effects = interaction.OnKey(Key(row.keysym), frame);
    // The key goes to the app's grid editor, as a `key`: nothing here acts.
    Expect(!effects.taken);
    Expect(effects.grid_inputs.empty());
    Expect(interaction.Focused() == 2U);
    Expect(!interaction.OnKey(Key(row.keysym, false), frame).taken);
  }
}

// Covers: spreadsheet R16, R34: Shift with an arrow, and Control, Super or
// Alt with any key, give no grid input and go to the app; Shift+Tab and
// Shift+Enter are grid keys; typed text is a text.
void TestModifiedKeysAndTextOfAFocusedGrid() {
  const ResolvedFrame frame = GridFrame();
  Interaction interaction = FocusedGrid(frame);
  (void)interaction.OnKey(Key(keys::kShiftLeft), frame);
  for (const std::uint32_t arrow :
       {keys::kLeft, keys::kRight, keys::kUp, keys::kDown}) {
    const Effects effects = interaction.OnKey(Key(arrow), frame);
    Expect(effects.grid_inputs.empty());
    Expect(!effects.taken);
  }
  // Shift+Tab moves no focus: it is a grid key, which goes to the app.
  Expect(!interaction.OnKey(Key(keys::kTab), frame).taken);
  Expect(interaction.Focused() == 2U);
  Expect(!interaction.OnKey(Key(keys::kReturn), frame).taken);
  Expect(
      !interaction
           .OnKey(KeyInput{.keysym = 'A', .text = "A", .pressed = true}, frame)
           .taken);
  (void)interaction.OnKey(Key(keys::kShiftLeft, false), frame);
  Expect(
      !interaction
           .OnKey(KeyInput{.keysym = 'a', .text = "a", .pressed = true}, frame)
           .taken);
  (void)interaction.OnKey(Key(keys::kControlLeft), frame);
  const Effects control = interaction.OnKey(
      KeyInput{.keysym = 'c', .text = "c", .pressed = true}, frame);
  Expect(control.grid_inputs.empty() && !control.taken);
  Expect(interaction.OnKey(Key(keys::kLeft), frame).grid_inputs.empty());
}

// An open edit in the cell editor 4, which is now shown over its cell.
ResolvedFrame OpenEditFrame(bool in_linked_field) {
  ResolvedFrame frame = GridFrame();
  frame.nodes.at(3).hidden = false;
  frame.nodes.at(3).visible = frame.nodes.at(3).device;
  frame.nodes.at(in_linked_field ? 2 : 3).grid_edit = true;
  return frame;
}

// Covers: spreadsheet R20, R34, toolkit-demo R25: an open edit's fields take
// Enter, Tab, Escape, Up and Down for the editor, which hears them as `key`s,
// never a traversal; Left, Right and text edit the field.
void TestAnOpenEditsFieldsTakeTheEditKeysForTheEditor() {
  for (const bool in_linked_field : {false, true}) {
    const ResolvedFrame frame = OpenEditFrame(in_linked_field);
    const std::uint32_t field = in_linked_field ? 3 : 4;
    Interaction interaction(1);
    (void)interaction.OnFocus(true, frame);
    (void)interaction.FocusNode(field, frame);
    Expect(interaction.Focused() == field);
    struct Row {
      std::uint32_t keysym;
      GridKey key;
    };
    for (const Row &row :
         {Row{.keysym = keys::kReturn, .key = GridKey::kEnter},
          Row{.keysym = keys::kTab, .key = GridKey::kTab},
          Row{.keysym = keys::kIsoLeftTab, .key = GridKey::kShiftTab},
          Row{.keysym = keys::kEscape, .key = GridKey::kEscape},
          Row{.keysym = keys::kUp, .key = GridKey::kUp},
          Row{.keysym = keys::kDown, .key = GridKey::kDown}}) {
      const Effects effects = interaction.OnKey(Key(row.keysym), frame);
      // The key goes to the app's grid editor, as a `key`.
      Expect(!effects.taken);
      Expect(effects.grid_inputs.empty());
      Expect(interaction.Focused() == field);
    }
    // Left and text are the app's to edit the field with (file-tracking R39):
    // the worker takes neither, and edits nothing.
    const Effects left = interaction.OnKey(Key(keys::kLeft), frame);
    Expect(left.grid_inputs.empty() && !left.taken);
    const Effects typed = interaction.OnKey(
        KeyInput{.keysym = 'x', .text = "x", .pressed = true}, frame);
    Expect(typed.grid_inputs.empty() && !typed.taken);
  }
}

// Covers: spreadsheet R21, R34: a press on the grid goes to its editor with
// its place, each press the same, and moves no focus itself.
void TestAPressOnTheGridGoesToTheEditorAndMovesNoFocus() {
  const ResolvedFrame frame = GridFrame();
  Interaction interaction(1);
  (void)interaction.OnFocus(true, frame);
  (void)interaction.FocusNode(4, frame);
  const Effects first = interaction.OnPointer(
      At(worker::PointerKind::kPress, 30, 40, worker::Button::kLeft, 1000),
      frame);
  Expect(first.grid_inputs.size() == 1);
  Expect(first.grid_inputs.at(0).kind == GridInput::Kind::kPress);
  Expect(first.grid_inputs.at(0).node == 2U);
  Expect(first.grid_inputs.at(0).x == 30 && first.grid_inputs.at(0).y == 40);
  Expect(!first.reveal.has_value());
  Expect(interaction.Focused() == 4U);
  (void)interaction.OnPointer(At(worker::PointerKind::kRelease, 30, 40), frame);
  const Effects second = interaction.OnPointer(
      At(worker::PointerKind::kPress, 30, 40, worker::Button::kLeft, 2000),
      frame);
  (void)interaction.OnPointer(At(worker::PointerKind::kRelease, 30, 40), frame);
  Expect(second.grid_inputs.size() == 1);
  Expect(first.events.empty() && second.events.empty());
}

// Covers: spreadsheet R19, R34: a press on the linked field with no edit open
// is a `LinkedFieldPressed`, which moves no focus by itself; the hidden edit
// field takes no press.
void TestAPressOnTheLinkedFieldWithNoEditOpenReachesTheEditorAndTheHiddenFieldTakesNone() {
  ResolvedFrame frame = GridFrame();
  frame.nodes.at(2).hidden = false;
  frame.nodes.at(2).visible = frame.nodes.at(2).device;
  frame.nodes.at(2).grid_linked = true;
  frame.nodes.at(3).grid_linked = false;
  Interaction interaction(1);
  const Effects bar =
      interaction.OnPointer(At(worker::PointerKind::kPress, 20, 105), frame);
  Expect(bar.grid_inputs.size() == 1);
  Expect(bar.grid_inputs.at(0).kind == GridInput::Kind::kLinkedFieldPress);
  Expect(bar.grid_inputs.at(0).node == 3U);
  Expect(bar.text_pointers.empty() && !bar.reveal.has_value());
  Expect(!interaction.Focused().has_value());
  (void)interaction.OnPointer(At(worker::PointerKind::kRelease, 20, 105),
                              frame);
  const Effects hidden =
      interaction.OnPointer(At(worker::PointerKind::kPress, 70, 105), frame);
  Expect(hidden.grid_inputs.empty() && hidden.text_pointers.empty());
}

// Covers: spreadsheet R20, R34: a press on an open edit's field places its
// caret and tells the editor which field it is, which moves the focus.
void TestAPressOnAnOpenEditsFieldEditsAndTellsTheEditor() {
  for (const bool in_linked_field : {false, true}) {
    const ResolvedFrame frame = OpenEditFrame(in_linked_field);
    const std::uint32_t field = in_linked_field ? 3 : 4;
    Interaction interaction(1);
    const Effects effects = interaction.OnPointer(
        At(worker::PointerKind::kPress, in_linked_field ? 20 : 70, 105), frame);
    Expect(effects.grid_inputs.size() == 1);
    Expect(effects.grid_inputs.at(0).kind == GridInput::Kind::kFieldPress);
    Expect(effects.grid_inputs.at(0).node == field);
    // The caret is the app's to place: the press is sent as a text pointer.
    Expect(effects.text_pointers.size() == 1);
    Expect(effects.text_pointers.at(0).node == field);
    Expect(effects.text_pointers.at(0).kind ==
           solibre::display::protocol::app::TextPointerKind::kPress);
    Expect(!interaction.Focused().has_value());
  }
}

// Covers: spreadsheet R13, R21: a grid is a scroll target, and shows the
// arrow pointer.
void TestAGridIsAScrollTargetAndShowsTheArrow() {
  const ResolvedFrame frame = GridFrame();
  Interaction interaction(1);
  (void)interaction.OnPointer(At(worker::PointerKind::kMotion, 30, 40), frame);
  Expect(interaction.ScrollTargets(frame) == std::vector<NodeId>{2});
  Expect(solibre::display::CursorOver(&frame.nodes.at(1)) ==
         worker::CursorShape::kArrow);
}

// Covers: spreadsheet R13: the grid's horizontal bar is hit-tested apart from
// its vertical one, and a drag of its thumb is a horizontal call with the
// pointer's place across.
void TestAGridsHorizontalBarTakesAPressAndDragsHorizontally() {
  ResolvedFrame frame = GridFrame();
  ResolvedNode &grid = frame.nodes.at(1);
  grid.scroll_y.band = {.x = 98, .y = 34, .width = 12, .height = 40};
  grid.scroll_y.thumb = {.x = 100, .y = 40, .width = 8, .height = 10};
  grid.scroll_x.band = {.x = 58, .y = 78, .width = 40, .height = 12};
  grid.scroll_x.thumb = {.x = 60, .y = 80, .width = 10, .height = 8};
  Interaction interaction(1);
  const Effects pressed =
      interaction.OnPointer(At(worker::PointerKind::kPress, 65, 83), frame);
  Expect(pressed.bars.size() == 2);
  Expect(pressed.bars.back().kind ==
         solibre::display::BarCall::Kind::kDragBegin);
  Expect(pressed.bars.back().horizontal && pressed.bars.back().x == 65);
  const Effects dragged =
      interaction.OnPointer(At(worker::PointerKind::kMotion, 80, 20), frame);
  Expect(dragged.bars.size() == 1 && dragged.bars.at(0).horizontal &&
         dragged.bars.at(0).x == 80);
  const Effects vertical =
      interaction.OnPointer(At(worker::PointerKind::kRelease, 80, 20), frame);
  Expect(vertical.bars.at(0).kind == solibre::display::BarCall::Kind::kDragEnd);
  Expect(vertical.bars.at(0).horizontal);
  const Effects down =
      interaction.OnPointer(At(worker::PointerKind::kPress, 102, 45), frame);
  Expect(down.bars.back().kind == solibre::display::BarCall::Kind::kDragBegin &&
         !down.bars.back().horizontal);
}

// ----- Linked labels (toolkit-polish R17).

// The label 30 of the field 13, at (100, 0) of 40 by 8.
constexpr std::uint32_t kLabel = 30;
constexpr int kLabelX = 110;
constexpr int kLabelY = 4;

Effects Click(Interaction &interaction, const ResolvedFrame &frame, int x,
              int y) {
  (void)interaction.OnPointer(At(worker::PointerKind::kPress, x, y), frame);
  return interaction.OnPointer(At(worker::PointerKind::kRelease, x, y), frame);
}

// Covers: toolkit-polish R17: a click on a label linked to a control that
// takes focus focuses it, and sends the label no region event.
void TestAClickOnALabelFocusesItsField() {
  Fixture fixture;
  fixture.SetLabel(kLabel, 13);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  Expect(!interaction.Focused().has_value());
  const Effects up = Click(interaction, frame, kLabelX, kLabelY);
  Expect(interaction.Focused() == 13);
  Expect(up.flips.empty() && up.events.empty());
}

// Covers: canvas-slider R17: a click on a label linked to a focusable box
// focuses the box.
void TestAClickOnALabelFocusesItsFocusableBox() {
  Fixture fixture;
  fixture.SetFocusableBox(31, 100, 20, 40, 16);
  fixture.SetLabel(kLabel, 31);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  const Effects up = Click(interaction, frame, kLabelX, kLabelY);
  Expect(interaction.Focused() == 31);
  Expect(up.flips.empty() && up.events.empty());
}

// Covers: toolkit-polish R17: a click on a label linked to a switch focuses
// and flips it, as a click on the switch flips it.
void TestAClickOnALabelFlipsItsSwitch() {
  Fixture fixture;
  fixture.SetLabel(kLabel, kSwitch);
  const ResolvedFrame frame = WithSwitches(fixture);
  Interaction interaction(1);
  const Effects up = Click(interaction, frame, kLabelX, kLabelY);
  Expect(up.flips == Flips{kSwitch});
  Expect(up.events.empty());
}

// Covers: toolkit-polish R17: a click on a label linked to a checkbox focuses
// and flips it.
void TestAClickOnALabelFlipsItsCheckbox() {
  Fixture fixture;
  fixture.SetChoice(25, 100, app::ChoiceShape::kBox, app::ChoiceState::kOff);
  fixture.SetLabel(kLabel, 25);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  const Effects up = Click(interaction, frame, kLabelX, kLabelY);
  Expect(up.flips == Flips{25});
  Expect(interaction.Focused() == 25);
}

// Covers: toolkit-polish R17: a click on a label linked to a radio group
// focuses the group's Tab stop, and leaves its selection as it is.
void TestAClickOnALabelFocusesItsRadioGroupAndFlipsNothing() {
  Fixture fixture;
  fixture.SetRadioGroup();
  fixture.SetLabel(kLabel, 26);
  const ResolvedFrame frame = fixture.Frame();
  Interaction interaction(1);
  const Effects up = Click(interaction, frame, kLabelX, kLabelY);
  Expect(interaction.Focused() == 27);
  Expect(up.flips.empty());
}

// Covers: toolkit-polish R17: a click does nothing while the control is
// disabled (a switch or a radio group), or the label is. A control that takes
// no focus is not linked at all, so it is not a case here.
void TestAClickOnALabelDoesNothingWhileEitherEndIsDisabled() {
  Fixture fixture;
  fixture.SetLabel(kLabel, kDisabledSwitch);
  const ResolvedFrame control_off = WithSwitches(fixture);
  Interaction interaction(1);
  const Effects up = Click(interaction, control_off, kLabelX, kLabelY);
  Expect(up.flips.empty() && up.events.empty() && !interaction.Focused());

  Fixture label_off;
  label_off.SetLabel(kLabel, 13, false);
  const ResolvedFrame disabled = label_off.Frame();
  const Effects none = Click(interaction, disabled, kLabelX, kLabelY);
  Expect(none.flips.empty() && none.events.empty() && !interaction.Focused());

  Fixture group;
  group.SetRadioGroup(false);
  group.SetLabel(kLabel, 26);
  const ResolvedFrame group_off = group.Frame();
  (void)Click(interaction, group_off, kLabelX, kLabelY);
  Expect(!interaction.Focused());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAPressOnABoxIsReportedUntilItsReleaseAndMovesNoFocus();
  TestOnlyTheInnermostBoxUnderThePressHearsIt();
  TestAControlInABoxTakesItsOwnPressesOfAnyButton();
  TestWhileABoxIsPressedOtherButtonsGiveNothing();
  TestAPressOnASliderBoxMovesNoFocus();
  TestAPressOnABoxWhileAnotherButtonIsHeldGivesNothing();
  TestALinkedLabelInABoxTakesItsOwnPressesOfAnyButton();
  TestAPressInAScrollBarsBandIsNotABoxes();
  TestAPressThatLosesItsBoxIsCancelledOnce();
  TestOnlyAClickedEventCarriesACountAndAFirstClickIsOne();
  TestAClickWithinHalfASecondOfTheLastOnTheSameNodeCountsOneMore();
  TestTheHalfSecondIsFromPressToPressAndIncludesItsEnd();
  TestAClickOnAnotherNodeStartsAgainAtOne();
  TestPressesSeventeenMsApartCountTwo();
  TestTheCountStopsAt255();
  TestAPressTimedBeforeTheLastClickCountsOne();
  TestAKeyClickCountsOneAndStartsAgain();
  TestTheHeldModifiersAreFourBitsOfEitherKeyOfAPair();
  TestAClickCarriesTheModifiersHeldAtItsRelease();
  TestAClickWithNoModifierHeldCarriesNone();
  TestAKeyClickCarriesTheModifiersHeldAtTheKeysRelease();
  TestTheCursorIsThePointerOverAnEnabledLinkAndTheArrowOverOtherButtons();
  TestTheHeldModifiersAreFourBitsOfEitherKeyOfAPair();
  TestAClickCarriesTheModifiersHeldAtItsRelease();
  TestAClickWithNoModifierHeldCarriesNone();
  TestAKeyClickCarriesTheModifiersHeldAtTheKeysRelease();
  TestTheBandTakesTheHoverFromTheNodesUnderIt();
  TestCrossingFromOneBarToTheOtherLeavesOneAndEntersTheOther();
  TestTheThumbIsHoveredWhileThePointerIsOverItAndNoPressHolds();
  TestALeftPressOnTheThumbDragsItWhereverThePointerGoes();
  TestForgottenPressesEndAThumbsDrag();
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
  TestAPressInsideAnOverlayReachesNothingBeneathIt();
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
  TestTheFirstFocusPassesOverAFieldThatStaysOut();
  TestAFocusRequestTakesAFieldAtOnceWithKeyboardFocus();
  TestAFocusRequestTakesAnEnabledButtonToo();
  TestAFocusRequestForAnotherNodeTakesNone();
  TestAFocusRequestWaitsForKeyboardFocusInPlaceOfTheFirstField();
  TestAKeptFocusRequestForAFieldThatIsGoneTakesNoneAndNoFirstField();
  TestAClearLeavesNoFocusedControl();
  TestAClearOfAButtonsFocusTellsOfNoField();
  TestEachCauseOfAFieldsFocusChangeIsTold();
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
  TestEnterOnAFocusedFieldIsNotTakenAndSubmitsNothing();
  TestOtherKeysOnAFocusedFieldOrButtonGoToTheApp();
  TestAPlainFieldTakesNoKeyAndMakesNoEdit();
  TestKeysThatAreNeitherTextNorFieldKeysGoToTheApp();
  TestFieldKeysAndTextAreTheAppsWhenNoFieldIsFocused();
  TestAPressOnAFieldIsATextPointerAtItsPointAndAShiftPressSaysSo();
  TestMotionWithAFieldPressedDragsEvenOutsideItAndStopsAtTheRelease();
  TestAPressOnAButtonOrARegionMakesNoEdit();
  TestAPressOnAnEnabledTextAreaFocusesItAndGivesAPressEdit();
  TestAPressWithShiftSaysSo();
  TestMotionWithTheAreaPressedDragsAndTheReleaseEndsIt();
  TestForgottenPressesReleaseATextAreasDrag();
  TestADisabledTextAreaTakesNoPressAndNoFocus();
  TestAPressOnTheAreasScrollBarIsTheBarsAndNotTheAreas();
  TestTheAreaIsHoveredButNotOverItsScrollBar();
  TestTheCursorIsTheIBeamOverAFieldOrAnEnabledAreaAndTheArrowOtherwise();
  TestTextAreasAreScrollTargetsUnderThePointer();
  TestAWindowsFirstFocusGoesToItsFirstFieldOrTextArea();
  TestAnAreaTakesNoKeyAndMakesNoEdit();
  TestShiftTabInAnAreaMovesTheFocusBack();
  TestTheFocusAnAreaTakesAndLosesIsMarkedAsAnAreas();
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
  TestALeftClickOnAChoiceFlipsIt();
  TestSpaceOnAFocusedChoiceFlipsItAtTheRelease();
  TestSpaceOnARadioOptionShowsItPressedAndGivesNothing();
  TestAnArrowOnARadioOptionIsNotTaken();
  TestAnArrowOnACheckboxIsNotTaken();
  TestAPressOnADividerIsReportedAsABoxsUntilItsRelease();
  TestAPressOutsideThreeUnitsOfTheDividerIsNotItsOwn();
  TestADragsPlacesDoNotMoveWithTheDivider();
  TestADividersDragGoesOnOutsideTheWindow();
  TestADisabledDividerOrASecondButtonStartsNoDrag();
  TestAPressInAScrollBarsBandOverADividerGoesToTheBar();
  TestForgottenPressesCancelADividersPress();
  TestForgottenPressesLetGoOfAButtonHeldBySpace();
  TestTheCursorOverADividerIsAcross();
  TestTheFirstFocusIsTheGrid();
  TestAFocusedGridsKeysGoToItsEditorAndAreTaken();
  TestModifiedKeysAndTextOfAFocusedGrid();
  TestAnOpenEditsFieldsTakeTheEditKeysForTheEditor();
  TestAPressOnTheGridGoesToTheEditorAndMovesNoFocus();
  TestAPressOnTheLinkedFieldWithNoEditOpenReachesTheEditorAndTheHiddenFieldTakesNone();
  TestAPressOnAnOpenEditsFieldEditsAndTellsTheEditor();
  TestAGridIsAScrollTargetAndShowsTheArrow();
  TestAGridsHorizontalBarTakesAPressAndDragsHorizontally();
  TestAClickOnALabelFocusesItsField();
  TestAClickOnALabelFocusesItsFocusableBox();
  TestAClickOnALabelFlipsItsSwitch();
  TestAClickOnALabelFlipsItsCheckbox();
  TestAClickOnALabelFocusesItsRadioGroupAndFlipsNothing();
  TestAClickOnALabelDoesNothingWhileEitherEndIsDisabled();
  return check_status();
}
