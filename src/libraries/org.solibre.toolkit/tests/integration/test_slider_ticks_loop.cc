// Covers: slider-follow-ups R7, R10, R17
//
// A slider's tick marks in a real worker's layout: each is where the knob is at
// its value, and a resize moves them with the track before the app hears of it.
// A window reports no size before its second commit, so each case commits a
// change once the window is open.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cmath>
#include <cstddef>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../loopback_platform.h"
#include "api/core_access.h"
#include "core/layout.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "protocol/worker.h"
#include "slider_rig.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/separator.h"
#include "solibre/toolkit/slider.h"
#include "solibre/toolkit/types.h"
// jscpd:ignore-end

// The numbers are sizes, in units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace worker_if = solibre::display::protocol::worker;
using solibre::display::ColourRole;
using solibre::display::RectF;
using solibre::display::SizeD;
using solibre::testing::Expect;
using solibre::toolkit::Align;
using solibre::toolkit::Length;
using solibre::toolkit::Orientation;
using solibre::toolkit::Slider;
using solibre::toolkit::TickMarkBar;
using solibre::toolkit::TickMarkThickness;
using solibre::toolkit::detail::CoreAccess;
using solibre::toolkit::testing::BoxesOf;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::ColorAt;
using solibre::toolkit::testing::kWindow;
using solibre::toolkit::testing::Rig;
using solibre::toolkit::testing::SliderIn;
using solibre::toolkit::testing::ThemeColor;

// A step of the test that has the app run `change` in a turn of its own, which
// commits it.
void InTheApp(Rig &rig, std::function<void()> change) {
  rig.Loop().Then([&rig, change = std::move(change)] {
    rig.joined.application.Post(change);
  });
}

// A box's edges along the slider, in device pixels, as the worker rounds them.
// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Pixels {
  double low;
  double high;

  [[nodiscard]] double Center() const { return (low + high) / 2; }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

Pixels PixelsOf(const RectF &box, double scale, bool vertical) {
  const double start = vertical ? box.y : box.x;
  const double size = vertical ? box.height : box.width;
  return {.low = std::floor((start * scale) + 0.5),
          .high = std::floor(((start + size) * scale) + 0.5)};
}

// The boxes of the marks of `slider` in a window of `size`, in the order of
// its line.
std::vector<RectF> MarkBoxes(
    Rig &rig, const Slider &slider,
    SizeD size = solibre::toolkit::testing::kWindowSize) {
  const auto layout = rig.Layout(size);
  std::vector<RectF> boxes;
  const auto &lines = CoreAccess::StateOf(slider).Children();
  if (lines.size() < 3) {
    return boxes;
  }
  for (const auto *cell : lines.at(2)->Children()) {
    for (const auto *mark : cell->Children()) {
      boxes.push_back(BoxOf(layout, mark->Id()));
    }
  }
  return boxes;
}

// Whether the knob, at the value `slider` has, is within a device pixel of the
// mark for that value, which is at least a pixel thick.
bool KnobIsOnItsMark(Rig &rig, const Slider &slider, std::size_t mark,
                     double scale, bool vertical) {
  const auto marks = MarkBoxes(rig, slider);
  if (mark >= marks.size()) {
    return false;
  }
  const Pixels drawn = PixelsOf(marks.at(mark), scale, vertical);
  const Pixels knob =
      PixelsOf(BoxesOf(rig, slider, vertical).knob, scale, vertical);
  return std::abs(drawn.Center() - knob.Center()) <= 1 &&
         drawn.high - drawn.low >= 1;
}

// Checks each mark of a slider of `length` at `scale`, turning the slider to
// its value a step at a time: every 10 percent, from the minimum, which is
// last along a vertical slider.
void CheckMarksMeetTheKnob(double scale, int length, Orientation orientation,
                           TickMarkThickness thickness) {
  const bool vertical = orientation == Orientation::kVertical;
  Rig rig(scale);
  Slider &slider = SliderIn(rig, 0, orientation);
  Expect((vertical ? slider.SetHeight(Length::Units(length))
                   : slider.SetWidth(Length::Units(length)))
             .has_value());
  Expect(slider.SetTickMarkThickness(thickness).has_value());
  Expect(slider.SetTickMarks().has_value());
  const auto turn_to = [&slider](int value) {
    Expect(slider.SetValue(value).has_value());
  };

  InTheApp(rig, [turn_to] { turn_to(1); });
  InTheApp(rig, [turn_to] { turn_to(0); });
  for (int mark = 0; mark <= 10; ++mark) {
    rig.Loop().Then([&, mark] {
      const auto at = static_cast<std::size_t>(vertical ? 10 - mark : mark);
      Expect(KnobIsOnItsMark(rig, slider, at, scale, vertical));
    });
    InTheApp(rig,
             [turn_to, mark] { turn_to(mark < 10 ? (mark + 1) * 10 : 0); });
  }

  rig.RunWithNothingRejected();
}

// Covers: slider-follow-ups R7
void TestEachMarkIsWithinADevicePixelOfTheKnobAtItsValue() {
  for (const double scale : {1.0, 1.25, 1.5, 2.0}) {
    for (const int length : {120, 160, 333}) {
      for (const auto thickness :
           {TickMarkThickness::k1, TickMarkThickness::k2}) {
        CheckMarksMeetTheKnob(scale, length, Orientation::kHorizontal,
                              thickness);
        CheckMarksMeetTheKnob(scale, length, Orientation::kVertical, thickness);
      }
    }
  }
}

// Covers: slider-follow-ups R10
void TestAResizeMovesTheMarksWithTheTrackInOneFrame() {
  Rig rig;
  Slider &slider = SliderIn(rig, 0);
  Expect(rig.root->SetAlign(Align::kStretch).has_value());
  Expect(slider.SetTickMarks().has_value());
  constexpr SizeD kSmaller{.width = 300, .height = 400};

  InTheApp(rig, [&slider] { Expect(slider.SetValue(1).has_value()); });
  rig.Loop().Then([] {});
  rig.Loop().Then([] {});
  rig.Loop().Then([&] {
    Expect(!MarkBoxes(rig, slider).empty());
    Expect(rig.Worker()
               .Core()
               .OnCore(worker_if::Resize{
                   .window = kWindow, .width = 300, .height = 400})
               .has_value());
    while (rig.Worker().Settle()) {
    }
    // The middle mark, the sixth, is drawn half-way along the new width.
    const auto marks = MarkBoxes(rig, slider, kSmaller);
    const RectF box =
        BoxOf(rig.Layout(kSmaller), CoreAccess::StateOf(slider).Id());
    // The slider is as wide as the window it was resized to.
    Expect(box.width == 300 && marks.size() == 11);
    if (marks.size() != 11) {
      return;
    }
    const RectF &middle = marks.at(5);
    Expect(std::abs(middle.x + 0.5 - (box.x + (box.width / 2))) <= 1);
    const RectF pixel{.x = PixelsOf(middle, 1, false).low,
                      .y = middle.y + 2,
                      .width = 0,
                      .height = 0};
    Expect(ColorAt(rig, pixel) == ThemeColor(rig, ColourRole::kSliderTick));
  });

  rig.RunWithNothingRejected();
}

// The left button pressed and released at (x, y), in the window's units.
void PressAt(Rig &rig, double x, double y) {
  const RectF point{.x = x, .y = y, .width = 0, .height = 0};
  for (const auto kind :
       {worker_if::PointerKind::kPress, worker_if::PointerKind::kRelease}) {
    Expect(rig.Worker()
               .Core()
               .OnCore(solibre::toolkit::testing::At(kind, point, kWindow))
               .has_value());
  }
}

// Has the app commit twice more, as a window reports no size before, and
// leaves `slider` at 50.
void CommitAgain(Rig &rig, Slider &slider) {
  InTheApp(rig, [&slider] { Expect(slider.SetValue(51).has_value()); });
  InTheApp(rig, [&slider] { Expect(slider.SetValue(50).has_value()); });
  rig.Loop().Then([] {});
}

// Presses a slider of 160 units at 50, marked every 10 percent: near the top
// of its knob, on the mark for 90 and on the space beside the mark for 30, and
// checks the value after each. A disabled slider takes none of them.
void CheckPresses(TickMarkBar bar, bool enabled) {
  Rig rig;
  Slider &slider = SliderIn(rig, 50);
  Expect(slider.SetTickMarkBar(bar).has_value());
  Expect(slider.SetTickMarks().has_value());
  Expect(slider.SetEnabled(enabled).has_value());
  CommitAgain(rig, slider);

  const auto press = [&rig, &slider](
                         const std::function<std::pair<double, double>()> &at,
                         double expected) {
    rig.Loop().Then([&rig, at] {
      const auto [x, y] = at();
      PressAt(rig, x, y);
    });
    rig.Loop().Then([&slider, expected] {
      Expect(std::abs(slider.Value() - expected) < 1.5);
    });
    InTheApp(rig, [&slider] { Expect(slider.SetValue(50).has_value()); });
  };
  // 5 units along from the knob's center and 6 above it: on the round knob,
  // 7.8 units from its center.
  press(
      [&] {
        const RectF knob = BoxesOf(rig, slider).knob;
        return std::pair{knob.x + 13, knob.y + 2};
      },
      50);
  press(
      [&] {
        const RectF mark = MarkBoxes(rig, slider).at(9);
        return std::pair{mark.x + 0.5, mark.y + 3};
      },
      enabled ? 90 : 50);
  press(
      [&] {
        const RectF box = rig.BoxOfWidget(slider);
        return std::pair{box.x + 8 + (0.3 * 144), box.y + box.height - 1};
      },
      enabled ? 30 : 50);

  rig.RunWithNothingRejected();
}

// Covers: slider-follow-ups R17
void TestAPressOnTheKnobAMarkAndTheSpaceRoundIt() {
  for (const auto bar : {TickMarkBar::kCentered, TickMarkBar::kNotCentered}) {
    CheckPresses(bar, true);
    CheckPresses(bar, false);
  }
}

// A mark across its slider: where it starts from the knob's center, and how
// long it is.
using Reach = std::vector<std::pair<double, double>>;

Reach ReachOf(Rig &rig, const Slider &slider, bool vertical) {
  const RectF knob = BoxesOf(rig, slider, vertical).knob;
  const double center =
      vertical ? knob.x + (knob.width / 2) : knob.y + (knob.height / 2);
  Reach reach;
  for (const RectF &mark : MarkBoxes(rig, slider)) {
    reach.emplace_back((vertical ? mark.x : mark.y) - center,
                       vertical ? mark.width : mark.height);
  }
  return reach;
}

// Presses beside the mark for 90, `past` units beyond the far edge of the
// slider's box, and checks that the mark reaches that far.
void PressBesideNinety(Rig &rig, const Slider &slider, bool vertical,
                       double past) {
  // Second from the maximum, where a column starts.
  const std::size_t ninety = vertical ? 1 : 9;
  const auto marks = MarkBoxes(rig, slider);
  Expect(marks.size() == 11);
  if (marks.size() != 11) {
    return;
  }
  const RectF &mark = marks.at(ninety);
  const RectF box = rig.BoxOfWidget(slider);
  const double at = (vertical ? box.x + box.width : box.y + box.height) + past;
  Expect((vertical ? mark.x + mark.width : mark.y + mark.height) > at);
  PressAt(rig, vertical ? at : mark.x + 0.5, vertical ? mark.y + 0.5 : at);
}

// The steps that press the part of a mark outside a thin slider's box, which
// does nothing, and then beside it inside the box, which takes the value.
void CheckPressesPastTheBox(Rig &rig, Slider &slider, bool vertical) {
  rig.Loop().Then([&rig, &slider, vertical] {
    PressBesideNinety(rig, slider, vertical, 1);
  });
  rig.Loop().Then([&rig, &slider, vertical] {
    Expect(slider.Value() == 50);
    PressBesideNinety(rig, slider, vertical, -1);
  });
  rig.Loop().Then([&slider] { Expect(std::abs(slider.Value() - 90) < 1.5); });
}

// A slider at 50 in the rig, marked every 10 percent, at its own thickness or
// at `thickness`, which the next commit shows.
Slider &MarkedSliderIn(Rig &rig, Orientation orientation, TickMarkBar bar,
                       std::optional<int> thickness) {
  Slider &slider = SliderIn(rig, 50, orientation);
  if (thickness) {
    Expect((orientation == Orientation::kVertical
                ? slider.SetWidth(Length::Units(*thickness))
                : slider.SetHeight(Length::Units(*thickness)))
               .has_value());
  }
  Expect(slider.SetTickMarkBar(bar).has_value());
  Expect(slider.SetTickMarks().has_value());
  CommitAgain(rig, slider);
  return slider;
}

// The marks across such a slider.
Reach MarksAcross(Orientation orientation, TickMarkBar bar,
                  std::optional<int> thickness) {
  const bool vertical = orientation == Orientation::kVertical;
  Rig rig;
  const Slider &slider = MarkedSliderIn(rig, orientation, bar, thickness);

  Reach reach;
  rig.Loop().Then([&] {
    reach = ReachOf(rig, slider, vertical);
    const RectF box = rig.BoxOfWidget(slider);
    const double across = vertical ? box.width : box.height;
    Expect(!thickness || across == *thickness);
  });

  rig.RunWithNothingRejected();
  return reach;
}

// Covers: slider-follow-ups R13
void TestAnotherThicknessKeepsTheMarks() {
  for (const Orientation orientation :
       {Orientation::kHorizontal, Orientation::kVertical}) {
    for (const auto bar : {TickMarkBar::kCentered, TickMarkBar::kNotCentered}) {
      const Reach own = MarksAcross(orientation, bar, std::nullopt);
      Expect(own.size() == 11);
      Expect(MarksAcross(orientation, bar, 24) == own);
      Expect(MarksAcross(orientation, bar, 80) == own);
    }
  }
}

// Covers: slider-follow-ups R16
void TestAPressOnAMarkPastTheBoxDoesNothing() {
  // Thinner than the marks reach, whichever way the bar is.
  constexpr int kThin = 24;
  for (const Orientation orientation :
       {Orientation::kHorizontal, Orientation::kVertical}) {
    for (const auto bar : {TickMarkBar::kCentered, TickMarkBar::kNotCentered}) {
      Rig rig;
      Slider &slider = MarkedSliderIn(rig, orientation, bar, kThin);
      CheckPressesPastTheBox(rig, slider,
                             orientation == Orientation::kVertical);
      rig.RunWithNothingRejected();
    }
  }
}

}  // namespace

int main() {
  TestAnotherThicknessKeepsTheMarks();
  TestAPressOnAMarkPastTheBoxDoesNothing();
  TestAPressOnTheKnobAMarkAndTheSpaceRoundIt();
  TestEachMarkIsWithinADevicePixelOfTheKnobAtItsValue();
  TestAResizeMovesTheMarksWithTheTrackInOneFrame();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
