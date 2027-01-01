// Covers: canvas-slider R1, R2, R3, R5, R11, R13, R15, R16, R18, R19
// Covers: slider-follow-ups R18, R34
//
// A pointer area and a slider over the loopback: the worker forwards what is
// done to them and draws only what the app sends. Only the innermost box under
// a press hears it, and a slider's parts show its value. A step of the test
// runs before the app hears anything, which is how the app's turn is held back.
#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../app_rig.h"
#include "../loopback_platform.h"
#include "api/core_access.h"
#include "core/node_state.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "protocol/worker.h"
#include "slider_rig.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/pointer_area.h"
#include "solibre/toolkit/separator.h"
#include "solibre/toolkit/slider.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/widget.h"

// The numbers are sizes, in units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
namespace {

// jscpd:ignore-start (each file names the symbols it uses)
namespace worker_if = solibre::display::protocol::worker;
using solibre::display::ColourRole;
using solibre::display::RectF;
using solibre::testing::Expect;
using solibre::toolkit::Box;
using solibre::toolkit::Button;
using solibre::toolkit::Column;
using solibre::toolkit::Length;
using solibre::toolkit::Orientation;
using solibre::toolkit::PointerArea;
using solibre::toolkit::PointerEvent;
using solibre::toolkit::PointerPhase;
using solibre::toolkit::Slider;
using solibre::toolkit::Widget;
using solibre::toolkit::detail::CoreAccess;
using solibre::toolkit::testing::At;
using solibre::toolkit::testing::BoxesOf;
using solibre::toolkit::testing::ColorAt;
using solibre::toolkit::testing::FocusWindow;
using solibre::toolkit::testing::kWindow;
using solibre::toolkit::testing::PressKey;
using solibre::toolkit::testing::Rig;
using solibre::toolkit::testing::SliderBoxes;
using solibre::toolkit::testing::SliderIn;
using solibre::toolkit::testing::ThemeColor;
// jscpd:ignore-end

using Phases = std::vector<PointerPhase>;

// An area in `parent` over `content`, whose events go to `heard`.
PointerArea &AreaOver(Column &parent, std::unique_ptr<Widget> content,
                      Phases &heard) {
  auto added = parent.Add(std::make_unique<PointerArea>());
  Expect(added.has_value());
  PointerArea &area = added->get();
  Expect(area.SetContent(std::move(content)).has_value());
  area.OnPointer(
      [&heard](const PointerEvent &event) { heard.push_back(event.phase); });
  return area;
}

// Covers: canvas-slider R1, R2
void TestAPressDragAndReleaseReachTheAppAndTheFrameWaitsForIt() {
  Rig rig;
  auto content = Rig::Block();
  Box &block = *content;
  Phases heard;
  PointerArea &area = AreaOver(*rig.root, std::move(content), heard);
  area.OnPointer([&heard, &block](const PointerEvent &event) {
    heard.push_back(event.phase);
    Expect(block.SetFill("accent").has_value());
  });
  std::vector<std::uint32_t> before;

  rig.Loop().Then([&] {
    before = rig.Worker().Frame(kWindow).pixels;
    rig.Send(worker_if::PointerKind::kPress, area);
    rig.Send(worker_if::PointerKind::kMotion, area);
    rig.Send(worker_if::PointerKind::kRelease, area);
    while (rig.Worker().Settle()) {
    }
    Expect(rig.Worker().Output().Count("app box-pointer ") == 3);
    Expect(rig.Worker().Frame(kWindow).pixels == before);
    Expect(heard.empty());
  });
  rig.Loop().Then([&] {
    Expect(heard == Phases{PointerPhase::kPress, PointerPhase::kDrag,
                           PointerPhase::kRelease});
    Expect(rig.Worker().Frame(kWindow).pixels != before);
  });

  rig.RunWithNothingRejected();
}

// Covers: canvas-slider R5, R11
void TestAControlInsideTakesItsOwnPressesAndTheInnermostAreaHears() {
  Rig rig;
  auto column = std::make_unique<Column>();
  Column &inside = *column;
  Phases outer;
  const PointerArea &outer_area = AreaOver(*rig.root, std::move(column), outer);
  Phases inner;
  const PointerArea &inner_area = AreaOver(inside, Rig::Block(), inner);
  auto added = inside.Add(std::make_unique<Button>("Control"));
  Expect(added.has_value());
  Button &button = added->get();
  int clicks = 0;
  button.OnClicked([&clicks] { ++clicks; });
  Expect(&outer_area != &inner_area);

  rig.Loop().Then([&] { rig.Press(button); });
  rig.Loop().Then([&] {
    Expect(clicks == 1);
    Expect(outer.empty() && inner.empty());
    rig.Press(inner_area);
  });
  rig.Loop().Then([&] {
    Expect(inner == Phases{PointerPhase::kPress, PointerPhase::kRelease});
    Expect(outer.empty());
  });

  rig.RunWithNothingRejected();
}

// Covers: canvas-slider R5, R11
void TestADisabledAreaHearsNothingAndNeitherDoesTheOneAroundIt() {
  Rig rig;
  auto column = std::make_unique<Column>();
  Column &inside = *column;
  Phases outer;
  [[maybe_unused]] const PointerArea &outer_area =
      AreaOver(*rig.root, std::move(column), outer);
  Phases inner;
  PointerArea &inner_area = AreaOver(inside, Rig::Block(), inner);
  Expect(inner_area.SetEnabled(false).has_value());

  rig.Loop().Then([&] { rig.Press(inner_area); });
  rig.Loop().Then([&] { Expect(outer.empty() && inner.empty()); });

  rig.RunWithNothingRejected();
}

// Whether two places are within a unit, which the shares round by.
bool Near(double one, double other) { return std::abs(one - other) <= 1; }

// Covers: canvas-slider R15, R19
void TestTheFillEndsAtTheKnobsCenter() {
  for (const double value : {0.0, 25.0, 50.0, 100.0}) {
    Rig rig;
    const Slider &slider = SliderIn(rig, value);

    rig.Loop().Then([&] {
      const SliderBoxes boxes = BoxesOf(rig, slider);
      // An `auto` size is 160 along and 24 across.
      Expect(boxes.slider.width == 160 && boxes.slider.height == 24);
      const double center = boxes.knob.x + (boxes.knob.width / 2);
      Expect(Near(center, boxes.slider.x + 8 + (value / 100 * 144)));
      Expect(Near(boxes.filled.x + boxes.filled.width, center));
    });

    rig.RunWithNothingRejected();
  }
}

// Covers: canvas-slider R15, R19
void TestAVerticalSlidersFillEndsAtTheKnobsCenter() {
  Rig rig;
  const Slider &slider = SliderIn(rig, 25, Orientation::kVertical);

  rig.Loop().Then([&] {
    const SliderBoxes boxes = BoxesOf(rig, slider, true);
    Expect(boxes.slider.width == 24 && boxes.slider.height == 160);
    const double center = boxes.knob.y + (boxes.knob.height / 2);
    Expect(Near(center, boxes.slider.y + 160 - 8 - (0.25 * 144)));
    Expect(Near(boxes.filled.y, center));
  });

  rig.RunWithNothingRejected();
}

// Covers: canvas-slider R15
void TestASliderShorterThanItsKnobCentersIt() {
  Rig rig;
  Slider &slider = SliderIn(rig, 100);
  Expect(slider.SetWidth(Length::Units(10)).has_value());

  rig.Loop().Then([&] {
    const SliderBoxes boxes = BoxesOf(rig, slider);
    Expect(boxes.slider.width == 10);
    Expect(Near(boxes.knob.x + (boxes.knob.width / 2),
                boxes.slider.x + (boxes.slider.width / 2)));
  });

  rig.RunWithNothingRejected();
}

// Covers: canvas-slider R19
void TestASliderDrawsItsColorsAndItsDisabledOnes() {
  for (const bool enabled : {true, false}) {
    Rig rig;
    Slider &slider = SliderIn(rig, 50);
    Expect(slider.SetEnabled(enabled).has_value());

    rig.Loop().Then([&] {
      while (rig.Worker().Settle()) {
      }
      const SliderBoxes boxes = BoxesOf(rig, slider);
      // Clear of the knob, on each side of it.
      RectF filled = boxes.filled;
      filled.width = 8;
      const RectF unfilled{.x = boxes.slider.x + boxes.slider.width - 16,
                           .y = boxes.filled.y,
                           .width = 8,
                           .height = boxes.filled.height};
      Expect(ColorAt(rig, filled) ==
             ThemeColor(rig, enabled ? ColourRole::kSliderFill
                                     : ColourRole::kSliderFillDisabled));
      Expect(ColorAt(rig, unfilled) ==
             ThemeColor(rig, enabled ? ColourRole::kSliderTrack
                                     : ColourRole::kSliderTrackDisabled));
      Expect(ColorAt(rig, boxes.knob) ==
             ThemeColor(rig, enabled ? ColourRole::kSliderKnob
                                     : ColourRole::kSliderKnobDisabled));
    });

    rig.RunWithNothingRejected();
  }
}

// A point `share` of the way along a horizontal slider's track, which starts
// and ends half a knob inside it.
RectF PlaceAt(Rig &rig, const Slider &slider, double share) {
  const RectF box = rig.BoxOfWidget(slider);
  return {.x = box.x + 8 + (share * (box.width - 16)) - 1,
          .y = box.y + (box.height / 2) - 1,
          .width = 2,
          .height = 2};
}

// The worker's `kind` of the left button, `share` of the way along `slider`.
void SendAlong(Rig &rig, worker_if::PointerKind kind, const Slider &slider,
               double share) {
  worker_if::Pointer pointer = At(kind, PlaceAt(rig, slider, share), kWindow);
  if (kind == worker_if::PointerKind::kMotion) {
    pointer.button = worker_if::Button::kNone;
  }
  Expect(rig.Worker().Core().OnCore(pointer).has_value());
}

// The frame's color `share` of the way along `slider`, once the worker has
// drawn all it has to.
std::uint32_t ColorAlong(Rig &rig, const Slider &slider, double share) {
  while (rig.Worker().Settle()) {
  }
  return ColorAt(rig, PlaceAt(rig, slider, share));
}

// Whether the track 0.63 of the way along `slider` is still unfilled.
bool UnfilledAhead(Rig &rig, const Slider &slider) {
  return ColorAlong(rig, slider, 0.63) ==
         ThemeColor(rig, ColourRole::kSliderTrack);
}

// Whether the knob is drawn at the value `old_value` and the track at
// `new_value`, both shares of the way along `slider`, as before the app
// answers.
bool KnobWaits(Rig &rig, const Slider &slider, double old_value,
               double new_value) {
  return ColorAlong(rig, slider, old_value) ==
             ThemeColor(rig, ColourRole::kSliderKnob) &&
         ColorAlong(rig, slider, new_value) ==
             ThemeColor(rig, ColourRole::kSliderTrack);
}

// Whether the knob has gone from `old_value` to `new_value`, leaving neither
// itself nor bare track at its old place. The fill there has the color of the
// slider's state, hovered or pressed.
bool KnobMoved(Rig &rig, const Slider &slider, double old_value,
               double new_value) {
  const std::uint32_t left = ColorAlong(rig, slider, old_value);
  return ColorAlong(rig, slider, new_value) ==
             ThemeColor(rig, ColourRole::kSliderKnob) &&
         left != ThemeColor(rig, ColourRole::kSliderKnob) &&
         left != ThemeColor(rig, ColourRole::kSliderTrack);
}

// The values a slider's handler hears.
using Values = std::vector<double>;

void HearValues(Slider &slider, Values &heard) {
  slider.OnChanged(
      [&heard](double value) { heard.push_back(std::round(value)); });
}

// Covers: canvas-slider R1, R2, R13, R14
void TestAPressAndDragOfASliderReachTheAppAndTheValueDrawnWaitsForIt() {
  Rig rig;
  Slider &slider = SliderIn(rig, 50);
  Values heard;
  HearValues(slider, heard);

  rig.Loop().Then([&] {
    SendAlong(rig, worker_if::PointerKind::kPress, slider, 0.7);
    SendAlong(rig, worker_if::PointerKind::kMotion, slider, 0.9);
    // Between the old value and the new ones, the track is still unfilled.
    Expect(UnfilledAhead(rig, slider) && heard.empty());
    Expect(KnobWaits(rig, slider, 0.5, 0.9));
  });
  rig.Loop().Then([&] {
    Expect(heard == Values{70, 90});
    Expect(!UnfilledAhead(rig, slider));
    Expect(KnobMoved(rig, slider, 0.5, 0.9));
    SendAlong(rig, worker_if::PointerKind::kRelease, slider, 0.3);
  });
  rig.Loop().Then([&] { Expect(heard == Values{70, 90, 30}); });

  rig.RunWithNothingRejected();
}

// Tabs to `slider`, at 50, and presses Right, which takes it to 75 once the
// app hears it.
void CheckRightWaitsForTheAppAndGivesSeventyFive(Rig &rig, Slider &slider) {
  constexpr std::uint32_t kTabKey = 0xff09;
  constexpr std::uint32_t kRightKey = 0xff53;
  Values heard;
  HearValues(slider, heard);

  rig.Loop().Then([&] {
    FocusWindow(rig, kWindow);
    PressKey(rig, kWindow, kTabKey);
  });
  rig.Loop().Then([&] {
    PressKey(rig, kWindow, kRightKey);
    Expect(UnfilledAhead(rig, slider) && heard.empty());
    Expect(KnobWaits(rig, slider, 0.5, 0.75));
  });
  rig.Loop().Then([&] {
    Expect(heard == Values{75});
    Expect(ColorAlong(rig, slider, 0.63) ==
           ThemeColor(rig, ColourRole::kSliderFill));
    Expect(KnobMoved(rig, slider, 0.5, 0.75));
  });

  rig.RunWithNothingRejected();
}

// Covers: canvas-slider R1, R2, R16
void TestAKeyReachesTheAppAndTheValueDrawnWaitsForIt() {
  Rig rig;
  Slider &slider = SliderIn(rig, 50);
  Expect(slider.SetStep(25).has_value());

  CheckRightWaitsForTheAppAndGivesSeventyFive(rig, slider);
}

// A slider at 50, locked to marks every 25, which show by the next step: a
// window reports no size before the app commits again.
Slider &LockedSliderIn(Rig &rig) {
  Slider &slider = SliderIn(rig, 50);
  Expect(slider.SetTickMarkInterval(25).has_value());
  Expect(slider.SetLocksToTickMarks(true).has_value());
  for (const double value : {75.0, 50.0}) {
    rig.Loop().Then([&rig, &slider, value] {
      rig.joined.application.Post(
          [&slider, value] { Expect(slider.SetValue(value).has_value()); });
    });
  }
  rig.Loop().Then([&slider] {
    // The marks' line holds a cell before its first mark and one for each.
    const auto &lines = CoreAccess::StateOf(slider).Children();
    Expect(lines.size() == 3 && lines.at(2)->Children().size() == 6);
  });
  return slider;
}

// Covers: slider-follow-ups R18, R34
void TestAPressOnALockedSliderWaitsForTheAppAndGoesToAMark() {
  Rig rig;
  Slider &slider = LockedSliderIn(rig);
  Values heard;
  HearValues(slider, heard);

  rig.Loop().Then([&] {
    SendAlong(rig, worker_if::PointerKind::kPress, slider, 0.7);
    Expect(heard.empty() && KnobWaits(rig, slider, 0.5, 0.75));
  });
  rig.Loop().Then([&] {
    Expect(heard == Values{75});
    Expect(KnobMoved(rig, slider, 0.5, 0.75));
    SendAlong(rig, worker_if::PointerKind::kRelease, slider, 0.7);
  });

  rig.RunWithNothingRejected();
}

// Covers: slider-follow-ups R18, R34
void TestAKeyOnALockedSliderWaitsForTheAppAndGoesToTheNextMark() {
  Rig rig;
  Slider &slider = LockedSliderIn(rig);

  CheckRightWaitsForTheAppAndGivesSeventyFive(rig, slider);
}

// Covers: canvas-slider R2, R3
void TestABusyAppHearsAPressTheNewestDragAndTheRelease() {
  Rig rig;
  Slider &slider = SliderIn(rig, 50);
  Values heard;
  HearValues(slider, heard);

  rig.Loop().Then([&] {
    rig.Worker().Output().SetAppRoom(0);
    SendAlong(rig, worker_if::PointerKind::kPress, slider, 0.2);
    SendAlong(rig, worker_if::PointerKind::kMotion, slider, 0.4);
    SendAlong(rig, worker_if::PointerKind::kMotion, slider, 0.6);
    SendAlong(rig, worker_if::PointerKind::kRelease, slider, 0.9);
    Expect(UnfilledAhead(rig, slider));
    Expect(KnobWaits(rig, slider, 0.5, 0.9));
  });
  rig.Loop().Then([&] {
    Expect(heard.empty());
    rig.Worker().Output().SetAppRoom(-1);
    rig.Worker().Core().OnAppWritable();
  });
  rig.Loop().Then([&] {
    Expect(heard == Values{20, 60, 90});
    Expect(slider.Value() > 89 && slider.Value() < 91);
    Expect(KnobMoved(rig, slider, 0.5, 0.9));
  });

  rig.RunWithNothingRejected();
}

// Covers: canvas-slider R18
void TestASliderDisabledMidDragKeepsItsValue() {
  Rig rig;
  Slider &slider = SliderIn(rig, 50);
  Values heard;
  slider.OnChanged([&heard, &slider](double value) {
    heard.push_back(std::round(value));
    Expect(slider.SetEnabled(false).has_value());
  });

  rig.Loop().Then(
      [&] { SendAlong(rig, worker_if::PointerKind::kPress, slider, 0.3); });
  rig.Loop().Then([&] {
    Expect(heard == Values{30});
    SendAlong(rig, worker_if::PointerKind::kMotion, slider, 0.8);
    SendAlong(rig, worker_if::PointerKind::kRelease, slider, 0.8);
  });
  rig.Loop().Then([&] {
    Expect(heard == Values{30});
    Expect(ColorAlong(rig, slider, 0.63) ==
           ThemeColor(rig, ColourRole::kSliderTrackDisabled));
  });

  rig.RunWithNothingRejected();
}

}  // namespace

int main() {
  TestAPressAndDragOfASliderReachTheAppAndTheValueDrawnWaitsForIt();
  TestAKeyReachesTheAppAndTheValueDrawnWaitsForIt();
  TestABusyAppHearsAPressTheNewestDragAndTheRelease();
  TestAPressOnALockedSliderWaitsForTheAppAndGoesToAMark();
  TestAKeyOnALockedSliderWaitsForTheAppAndGoesToTheNextMark();
  TestASliderDisabledMidDragKeepsItsValue();
  TestTheFillEndsAtTheKnobsCenter();
  TestAVerticalSlidersFillEndsAtTheKnobsCenter();
  TestASliderShorterThanItsKnobCentersIt();
  TestASliderDrawsItsColorsAndItsDisabledOnes();
  TestAPressDragAndReleaseReachTheAppAndTheFrameWaitsForIt();
  TestAControlInsideTakesItsOwnPressesAndTheInnermostAreaHears();
  TestADisabledAreaHearsNothingAndNeitherDoesTheOneAroundIt();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
