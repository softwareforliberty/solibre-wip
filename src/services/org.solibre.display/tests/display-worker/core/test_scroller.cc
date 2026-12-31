// Covers: toolkit-demo R38, R39, R40, R41, R72, R74, R75
//
// The offset of a scroll or list node: the wheel's eased notches, the amounts
// of a finger and a continuous source at once, the glide after a finger lifts
// and the indicator's show and fade, over a fake clock. Also the Thumb that
// the indicator and the scroll bar share.
#include "core/scroller.h"

#include <cmath>
#include <cstdint>
#include <optional>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/motion.h"
#include "protocol/app.h"
#include "protocol/worker.h"

// The numbers are the cases' heights, offsets and times.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Ease;
using solibre::display::Scroller;
using solibre::display::ScrollTiming;
using solibre::display::Thumb;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
using Source = solibre::display::protocol::worker::ScrollSource;

// Microseconds in `ms` milliseconds.
constexpr std::int64_t Ms(std::int64_t ms) { return ms * 1000; }

bool Near(double a, double b, double tolerance = 0.01) {
  return std::abs(a - b) <= tolerance;
}

// A scroller over a node `node` units tall and `content` units of content.
Scroller Over(double node, double content) {
  Scroller scroller;
  scroller.SetExtent(node, content, 0);
  return scroller;
}

// A finger's movement of `units` units at `at` ms.
void Finger(Scroller &scroller, double units, std::int64_t at) {
  scroller.OnScroll(Source::kFinger, static_cast<std::int32_t>(units * 256),
                    false, Ms(at));
}

// The offset after a glide of `speed` units per second, by a sum over each
// millisecond of the speed, which falls to 0.998 of itself every one.
double GlideBySteps(double from, double speed, int ms, double max) {
  double offset = from;
  for (int i = 0; i < ms && offset < max; ++i) {
    offset += speed * std::pow(0.998, i) / 1000.0;
    if (speed * std::pow(0.998, i) < 20.0) {
      break;
    }
  }
  return offset;
}

// ----- Thumb.

// Covers: toolkit-demo Definitions (Thumb)
void TestTheThumbIsTheNodesShareOfTheContentAtTheOffset() {
  const auto top = Thumb(100, 400, 0);
  Expect(Near(top.length, 25) && Near(top.top, 0));
  const auto middle = Thumb(100, 400, 150);
  Expect(Near(middle.length, 25) && Near(middle.top, 37.5));
  const auto bottom = Thumb(100, 400, 300);
  Expect(Near(bottom.top, 75));
}

void TestTheThumbIsAtLeast24UnitsButNeverLongerThanTheNode() {
  const auto small = Thumb(100, 10000, 0);
  Expect(Near(small.length, 24));
  Expect(Near(Thumb(100, 10000, 9900).top, 76));
  const auto short_node = Thumb(20, 1000, 500);
  Expect(Near(short_node.length, 20));
  Expect(Near(short_node.top, 0));
  const auto none = Thumb(0, 1000, 0);
  Expect(Near(none.length, 0) && Near(none.top, 0));
}

void TestAContentNoTallerThanTheNodeHasAThumbAsLongAsTheNode() {
  const auto same = Thumb(100, 100, 0);
  Expect(Near(same.length, 100) && Near(same.top, 0));
  const auto less = Thumb(100, 40, 0);
  Expect(Near(less.length, 100) && Near(less.top, 0));
}

void TestTheThumbsOffsetIsHeldInTheRange() {
  Expect(Near(Thumb(100, 400, -50).top, 0));
  Expect(Near(Thumb(100, 400, 5000).top, 75));
}

// ----- The offset and the wheel.

void TestTheOffsetStartsAtZeroAndTheMaximumIsTheContentLessTheNode() {
  const Scroller scroller = Over(100, 400);
  Expect(scroller.MaxOffset() == 300);
  Expect(scroller.Offset(0) == 0);
  Expect(Over(100, 40).MaxOffset() == 0);
  Expect(Over(100, 100).MaxOffset() == 0);
}

// Covers: text-editor R45: a text area moves the offset with the text above
// the shown lines, so the shown text stays where it is.
void TestShiftMovesTheOffsetAtOnceAndNeverBelowZero() {
  Scroller scroller = Over(100, 1000);
  scroller.ScrollBy(300, Ms(10));
  Expect(Near(scroller.Offset(Ms(10)), 300));
  scroller.Shift(30, Ms(20));
  Expect(Near(scroller.Offset(Ms(20)), 330));
  scroller.Shift(-30, Ms(30));
  Expect(Near(scroller.Offset(Ms(30)), 300));
  scroller.Shift(-400, Ms(40));
  Expect(Near(scroller.Offset(Ms(40)), 0));
}

void TestShiftCarriesAnEaseToItsShiftedTarget() {
  Scroller scroller = Over(100, 1000);
  scroller.OnScroll(Source::kWheel, 120, false, Ms(1000));
  scroller.Shift(100, Ms(1080));
  Expect(Near(scroller.Offset(Ms(1160)), 148));
  Expect(Near(scroller.Offset(Ms(5000)), 148));
}

void TestShiftMovesWhereAnEaseStarts() {
  Scroller easing = Over(100, 1000);
  easing.OnScroll(Source::kWheel, 120, false, Ms(1000));
  easing.Shift(100, Ms(1000));
  // A quarter of the way from 100 to 148 by 1,040 ms: eased out.
  Expect(Near(easing.Offset(Ms(1040)),
              100 + 48 * Ease(app::Easing::kEaseOut, 0.25)));
}

void TestShiftShowsTheIndicatorOnlyWhenItMovesTheContent() {
  Scroller shifted = Over(100, 1000);
  shifted.Shift(30, Ms(10));
  Expect(shifted.NextDeadline(Ms(10)).has_value());
  Scroller unmoved = Over(100, 1000);
  unmoved.Shift(0, Ms(10));
  Expect(!unmoved.NextDeadline(Ms(10)).has_value());
}

void TestScrollByMovesTheContentAtOnceWithinTheRange() {
  Scroller scroller = Over(100, 400);
  scroller.ScrollBy(25, Ms(5));
  Expect(Near(scroller.Offset(Ms(5)), 25));
  scroller.ScrollBy(1000, Ms(6));
  Expect(Near(scroller.Offset(Ms(6)), 300));
  scroller.ScrollBy(-1000, Ms(7));
  Expect(Near(scroller.Offset(Ms(7)), 0));
}

void TestANotchMovesTheContent48UnitsEasedOutOver160Milliseconds() {
  Scroller scroller = Over(100, 400);
  scroller.OnScroll(Source::kWheel, 120, false, Ms(1000));
  Expect(Near(scroller.Offset(Ms(1000)), 0));
  Expect(
      Near(scroller.Offset(Ms(1080)), 48 * Ease(app::Easing::kEaseOut, 0.5)));
  Expect(
      Near(scroller.Offset(Ms(1040)), 48 * Ease(app::Easing::kEaseOut, 0.25)));
  Expect(Near(scroller.Offset(Ms(1160)), 48));
  Expect(Near(scroller.Offset(Ms(5000)), 48));
  // It is eased out: more than half of the way at half of the time.
  Expect(scroller.Offset(Ms(1080)) > 24);
}

void TestAPartOfANotchMovesItsShare() {
  Scroller scroller = Over(100, 400);
  scroller.OnScroll(Source::kWheel, 60, false, 0);
  Expect(Near(scroller.Offset(Ms(200)), 24));
  scroller.OnScroll(Source::kWheel, -30, false, Ms(300));
  Expect(Near(scroller.Offset(Ms(600)), 12));
}

void TestAFurtherNotchAddsToTheTargetFromWhereTheContentIs() {
  Scroller scroller = Over(100, 400);
  scroller.OnScroll(Source::kWheel, 120, false, 0);
  const double at_80 = scroller.Offset(Ms(80));
  scroller.OnScroll(Source::kWheel, 120, false, Ms(80));
  Expect(Near(scroller.Offset(Ms(80)), at_80));
  Expect(Near(scroller.Offset(Ms(160)),
              at_80 + (96 - at_80) * Ease(app::Easing::kEaseOut, 0.5)));
  Expect(Near(scroller.Offset(Ms(240)), 96));
  Expect(Near(scroller.Offset(Ms(9000)), 96));
}

void TestTheTargetAndTheOffsetStayWithinTheContent() {
  Scroller scroller = Over(100, 200);
  for (int i = 0; i < 5; ++i) {
    scroller.OnScroll(Source::kWheel, 120, false, Ms(i));
  }
  Expect(Near(scroller.Offset(Ms(2000)), 100));
  for (int i = 0; i < 5; ++i) {
    scroller.OnScroll(Source::kWheel, -120, false, Ms(3000 + i));
  }
  Expect(Near(scroller.Offset(Ms(6000)), 0));
  scroller.OnScroll(Source::kWheel, -120, false, Ms(7000));
  Expect(Near(scroller.Offset(Ms(8000)), 0));
}

void TestAScrollThatCannotMoveTheContentMakesNoMotion() {
  Scroller scroller = Over(100, 400);
  scroller.OnScroll(Source::kWheel, -120, false, Ms(10));
  Expect(!scroller.Animating(Ms(10)));
  Expect(scroller.IndicatorOpacity(Ms(10)) == 0);
  Expect(!scroller.NextDeadline(Ms(10)).has_value());
  Scroller fits = Over(100, 100);
  fits.OnScroll(Source::kWheel, 120, false, Ms(10));
  fits.OnScroll(Source::kFinger, 2560, false, Ms(10));
  Expect(fits.Offset(Ms(500)) == 0);
  Expect(!fits.Animating(Ms(10)));
  scroller.OnScroll(Source::kWheel, 0, false, Ms(20));
  Expect(!scroller.Animating(Ms(20)));
}

void TestAWheelsStopFlagMeansNothing() {
  Scroller scroller = Over(100, 400);
  scroller.OnScroll(Source::kWheel, 120, true, 0);
  Expect(Near(scroller.Offset(Ms(200)), 48));
}

void TestAScrollCanMoveTheContentWhereItIsNotAtTheEndItGoesTo() {
  Scroller scroller = Over(100, 148);
  Expect(scroller.CanMove(1, 0));
  Expect(!scroller.CanMove(-1, 0));
  Expect(!scroller.CanMove(0, 0));
  scroller.OnScroll(Source::kWheel, 120, false, 0);
  // It is going to the end, so it cannot go further that way.
  Expect(!scroller.CanMove(1, Ms(50)));
  Expect(scroller.CanMove(-1, Ms(50)));
  Expect(!scroller.CanMove(1, Ms(500)));
  Expect(scroller.CanMove(-1, Ms(500)));
}

void TestTheContentLessThanTheNodeCannotMove() {
  const Scroller scroller = Over(100, 60);
  Expect(!scroller.CanMove(1, 0));
  Expect(!scroller.CanMove(-1, 0));
}

void TestTheEaseTakesTheThemesDuration() {
  Scroller scroller = Over(100, 400);
  scroller.SetTiming(ScrollTiming{.ease_ms = 320, .fade_ms = 200});
  scroller.OnScroll(Source::kWheel, 120, false, 0);
  Expect(Near(scroller.Offset(Ms(160)), 48 * Ease(app::Easing::kEaseOut, 0.5)));
  Expect(Near(scroller.Offset(Ms(320)), 48));
  Expect(scroller.Animating(Ms(300)));
  Expect(!scroller.Animating(Ms(330)));
}

void TestAnEaseOfNoDurationMovesAtOnce() {
  Scroller scroller = Over(100, 400);
  scroller.SetTiming(ScrollTiming{.ease_ms = 0, .fade_ms = 200});
  scroller.OnScroll(Source::kWheel, 120, false, Ms(5));
  Expect(Near(scroller.Offset(Ms(5)), 48));
}

// ----- A finger and a continuous source.

// Covers: toolkit-demo R38; spike-1 bug-reviewer 9: the amounts are points.
void TestAFingerAndAContinuousSourceMoveTheContentAtOnceByTheirPoints() {
  Scroller scroller = Over(100, 400);
  scroller.OnScroll(Source::kFinger, 2560, false, Ms(10));
  Expect(Near(scroller.Offset(Ms(10)), 10));
  scroller.OnScroll(Source::kContinuous, 128, false, Ms(20));
  Expect(Near(scroller.Offset(Ms(20)), 10.5));
  scroller.OnScroll(Source::kContinuous, -256, false, Ms(30));
  Expect(Near(scroller.Offset(Ms(30)), 9.5));
  scroller.OnScroll(Source::kFinger, 1, false, Ms(40));
  Expect(Near(scroller.Offset(Ms(40)), 9.5 + 1.0 / 256, 0.0001));
}

void TestAFingerStaysWithinTheContent() {
  Scroller scroller = Over(100, 400);
  scroller.OnScroll(Source::kFinger, 2147483647, false, Ms(1));
  Expect(Near(scroller.Offset(Ms(1)), 300));
  scroller.OnScroll(Source::kFinger, -2147483647, false, Ms(2));
  Expect(Near(scroller.Offset(Ms(2)), 0));
}

void TestAFingerEventEndsAnEaseWhereItIs() {
  Scroller scroller = Over(100, 400);
  scroller.OnScroll(Source::kWheel, 120, false, 0);
  const double at_80 = scroller.Offset(Ms(80));
  Finger(scroller, 5, 80);
  Expect(Near(scroller.Offset(Ms(80)), at_80 + 5));
  Expect(Near(scroller.Offset(Ms(500)), at_80 + 5));
  Expect(!scroller.Animating(Ms(500)));
}

// ----- The glide.

// A scroller over `content` units, which a finger moved 3 units at a time five
// times, 20 ms apart, and lifted at 100 ms: 15 units in its last 100 ms.
Scroller Flicked(double content) {
  Scroller scroller = Over(100, content);
  for (int i = 0; i < 5; ++i) {
    Finger(scroller, 3, 10 + 20 * i);
  }
  scroller.OnScroll(Source::kFinger, 0, true, Ms(100));
  return scroller;
}

// Covers: toolkit-demo R39
void TestAFingerLiftedAtOrAbove100UnitsPerSecondGlidesOn() {
  // 15 units over its last 100 ms is 150 units per second.
  const Scroller scroller = Flicked(4000);
  const double start = scroller.Offset(Ms(100));
  Expect(Near(start, 15));
  Expect(scroller.Animating(Ms(100)));
  Expect(
      Near(scroller.Offset(Ms(200)), GlideBySteps(15, 150, 100, 3900), 0.05));
  Expect(Near(scroller.Offset(Ms(600)), GlideBySteps(15, 150, 500, 3900), 0.1));
  Expect(scroller.Offset(Ms(200)) > start);
}

// Covers: text-editor R45
void TestShiftMovesWhereAGlideStarts() {
  const Scroller gliding = Flicked(4000);
  Scroller shifted = gliding;
  shifted.Shift(50, Ms(150));
  Expect(Near(shifted.Offset(Ms(150)), gliding.Offset(Ms(150)) + 50));
  Expect(Near(shifted.Offset(Ms(600)), gliding.Offset(Ms(600)) + 50));
}

void TestTheGlideEndsWhenItsSpeedFallsBelow20UnitsPerSecond() {
  const Scroller scroller = Flicked(4000);
  // From 150 units per second to 20 takes about 1,006 ms and 65 units.
  const double end = scroller.Offset(Ms(100 + 5000));
  Expect(Near(end, 15 + (150 - 20) / (1000 * -std::log(0.998)), 0.01));
  Expect(Near(scroller.Offset(Ms(100 + 1100)), end, 0.0001));
  Expect(scroller.Animating(Ms(100 + 1000)));
  Expect(!scroller.Animating(Ms(100 + 1100)));
  // The offset stays put once it ends.
  Expect(Near(scroller.Offset(Ms(100 + 60000)), end, 0.0001));
}

void TestTheGlideEndsAtAnEndOfTheContent() {
  const Scroller scroller = Flicked(140);
  Expect(scroller.Animating(Ms(120)));
  Expect(Near(scroller.Offset(Ms(5000)), 40, 0.0001));
  Expect(scroller.Offset(Ms(120)) <= 40);
  // Ended: only the indicator's hold and fade remain.
  Expect(Near(scroller.Offset(Ms(100000)), 40, 0.0001));
}

void TestAGlideBackwardsGoesTowardsTheStart() {
  Scroller scroller = Over(100, 4000);
  Finger(scroller, 500, 0);
  for (int i = 0; i < 5; ++i) {
    Finger(scroller, -3, 1010 + 20 * i);
  }
  scroller.OnScroll(Source::kFinger, 0, true, Ms(1100));
  const double lifted = scroller.Offset(Ms(1100));
  Expect(Near(lifted, 485));
  Expect(Near(scroller.Offset(Ms(1200)),
              lifted - GlideBySteps(0, 150, 100, 1e9), 0.05));
}

void TestAFingerLiftedBelow100UnitsPerSecondDoesNotGlide() {
  Scroller scroller = Over(100, 4000);
  for (int i = 0; i < 5; ++i) {
    Finger(scroller, 1, 10 + 20 * i);
  }
  scroller.OnScroll(Source::kFinger, 0, true, Ms(100));
  Expect(Near(scroller.Offset(Ms(100)), 5));
  Expect(Near(scroller.Offset(Ms(900)), 5));
  Expect(!scroller.Animating(Ms(120)));
}

void TestOnlyTheLast100MillisecondsOfAFingerSetTheGlidesSpeed() {
  Scroller scroller = Over(100, 4000);
  for (int i = 0; i < 5; ++i) {
    Finger(scroller, 30, 10 + 20 * i);
  }
  // It waited 300 ms before it lifted: no movement in the last 100 ms.
  scroller.OnScroll(Source::kFinger, 0, true, Ms(400));
  Expect(Near(scroller.Offset(Ms(400)), 150));
  Expect(Near(scroller.Offset(Ms(1500)), 150));
  // One that moved only in the last 100 ms is as fast as that.
  Scroller late = Over(100, 4000);
  Finger(late, 30, 10);
  Finger(late, 30, 320);
  Finger(late, 3, 350);
  late.OnScroll(Source::kFinger, 0, true, Ms(400));
  // 33 units in the last 100 ms is 330 units per second.
  Expect(Near(late.Offset(Ms(500)), 63 + GlideBySteps(0, 330, 100, 1e9), 0.1));
}

void TestAContinuousSourceNeverGlidesAndItsStopMeansNothing() {
  Scroller scroller = Over(100, 4000);
  for (int i = 0; i < 5; ++i) {
    scroller.OnScroll(Source::kContinuous, 3 * 256, false, Ms(10 + 20 * i));
  }
  scroller.OnScroll(Source::kContinuous, 0, true, Ms(100));
  Expect(Near(scroller.Offset(Ms(100)), 15));
  Expect(Near(scroller.Offset(Ms(2000)), 15));
}

void TestAFingerLiftedAtAnEndOfTheContentDoesNotGlide() {
  Scroller scroller = Over(100, 130);
  for (int i = 0; i < 5; ++i) {
    Finger(scroller, 30, 10 + 20 * i);
  }
  scroller.OnScroll(Source::kFinger, 0, true, Ms(100));
  Expect(Near(scroller.Offset(Ms(100)), 30));
  Expect(!scroller.Animating(Ms(100)));
}

void TestAnyScrollEventStopsTheGlide() {
  Scroller scroller = Flicked(4000);
  const double at_200 = scroller.Offset(Ms(200));
  Finger(scroller, 2, 200);
  Expect(Near(scroller.Offset(Ms(200)), at_200 + 2));
  Expect(Near(scroller.Offset(Ms(900)), at_200 + 2));
  // A wheel notch eases on from where the glide had got to.
  Scroller wheel = Over(100, 4000);
  for (int i = 0; i < 5; ++i) {
    Finger(wheel, 3, 10 + 20 * i);
  }
  wheel.OnScroll(Source::kFinger, 0, true, Ms(100));
  wheel.OnScroll(Source::kWheel, 120, false, Ms(200));
  Expect(Near(wheel.Offset(Ms(200)), at_200));
  Expect(Near(wheel.Offset(Ms(360)), at_200 + 48));
}

void TestAPressStopsTheGlideWhereItIs() {
  Scroller scroller = Flicked(4000);
  const double at_300 = scroller.Offset(Ms(300));
  scroller.StopGlide(Ms(300));
  Expect(Near(scroller.Offset(Ms(300)), at_300, 0.0001));
  Expect(Near(scroller.Offset(Ms(3000)), at_300, 0.0001));
  // No glide: stopping again, or at rest, changes nothing.
  scroller.StopGlide(Ms(3100));
  Expect(Near(scroller.Offset(Ms(3200)), at_300, 0.0001));
  Scroller rest = Over(100, 400);
  rest.StopGlide(0);
  Expect(rest.Offset(Ms(10)) == 0);
}

// ----- The indicator.

// Covers: toolkit-demo R40
void TestTheIndicatorShowsWhileTheContentMovesAndFor800MillisecondsAfter() {
  Scroller scroller = Over(100, 400);
  Expect(scroller.IndicatorOpacity(0) == 0);
  scroller.OnScroll(Source::kWheel, 120, false, Ms(1000));
  Expect(scroller.IndicatorOpacity(Ms(1000)) == 1);
  Expect(scroller.IndicatorOpacity(Ms(1100)) == 1);
  Expect(scroller.IndicatorOpacity(Ms(1160)) == 1);
  Expect(scroller.IndicatorOpacity(Ms(1160 + 799)) == 1);
  Expect(scroller.IndicatorOpacity(Ms(1160 + 800)) == 1);
}

void TestTheIndicatorFadesOutOverTheFadeDuration() {
  Scroller scroller = Over(100, 400);
  scroller.OnScroll(Source::kWheel, 120, false, 0);
  Expect(Near(scroller.IndicatorOpacity(Ms(160 + 900)), 0.5, 0.001));
  Expect(Near(scroller.IndicatorOpacity(Ms(160 + 950)), 0.25, 0.001));
  Expect(scroller.IndicatorOpacity(Ms(160 + 1000)) == 0);
  Expect(scroller.IndicatorOpacity(Ms(160 + 5000)) == 0);
  Scroller quick = Over(100, 400);
  quick.SetTiming(ScrollTiming{.ease_ms = 160, .fade_ms = 0});
  quick.OnScroll(Source::kWheel, 120, false, 0);
  Expect(quick.IndicatorOpacity(Ms(160 + 800)) == 1);
  Expect(quick.IndicatorOpacity(Ms(160 + 801)) == 0);
}

void TestTheIndicatorHoldsFrom800MillisecondsAfterTheLastMove() {
  Scroller scroller = Over(100, 400);
  Finger(scroller, 5, 100);
  Expect(scroller.IndicatorOpacity(Ms(100 + 800)) == 1);
  Expect(scroller.IndicatorOpacity(Ms(100 + 900)) < 1);
  // A move while it fades shows it again from the move.
  Finger(scroller, 5, 1000);
  Expect(scroller.IndicatorOpacity(Ms(1000)) == 1);
  Expect(scroller.IndicatorOpacity(Ms(1000 + 800)) == 1);
}

void TestTheIndicatorStaysWhileAGlideMovesAndHoldsAfterItsEnd() {
  const Scroller scroller = Flicked(140);
  Expect(scroller.IndicatorOpacity(Ms(150)) == 1);
  // The glide reaches the end of the content after about 200 ms; the
  // indicator holds for 800 ms from there, then fades.
  Expect(scroller.IndicatorOpacity(Ms(1000)) == 1);
  Expect(scroller.IndicatorOpacity(Ms(1200)) < 1);
  Expect(scroller.IndicatorOpacity(Ms(1200)) > 0);
  Expect(scroller.IndicatorOpacity(Ms(100 + 4000)) == 0);
}

void TestTheIndicatorShowsWhileAGlideThatStopsAPressMoved() {
  Scroller scroller = Flicked(4000);
  scroller.StopGlide(Ms(300));
  Expect(scroller.IndicatorOpacity(Ms(300)) == 1);
  Expect(scroller.IndicatorOpacity(Ms(300 + 799)) == 1);
  Expect(scroller.IndicatorOpacity(Ms(300 + 1000)) == 0);
}

void TestItAnimatesWhileItEasesGlidesOrFadesAndWaitsForTheFadeInTheHold() {
  Scroller scroller = Over(100, 400);
  Expect(!scroller.Animating(0));
  Expect(!scroller.NextDeadline(0).has_value());
  scroller.OnScroll(Source::kWheel, 120, false, 0);
  Expect(scroller.Animating(Ms(50)));
  Expect(scroller.Animating(Ms(159)));
  // Held: nothing moves, and the fade starts at a deadline.
  Expect(!scroller.Animating(Ms(160)));
  Expect(!scroller.Animating(Ms(900)));
  Expect(scroller.NextDeadline(Ms(900)) ==
         std::optional<std::int64_t>(Ms(960)));
  Expect(scroller.NextDeadline(Ms(0)) == std::optional<std::int64_t>(Ms(960)));
  Expect(scroller.Animating(Ms(960)));
  Expect(scroller.Animating(Ms(1100)));
  Expect(!scroller.NextDeadline(Ms(960)).has_value());
  Expect(!scroller.Animating(Ms(1160)));
  Expect(!scroller.NextDeadline(Ms(1160)).has_value());
}

// ----- Scrolling to show a rectangle.

// Covers: toolkit-demo R41
void TestRevealingARectangleThatShowsDoesNotMoveTheContent() {
  Scroller scroller = Over(100, 400);
  Finger(scroller, 100, 0);
  scroller.Reveal(120, 160, Ms(2000));
  Expect(Near(scroller.Offset(Ms(2000)), 100));
  // Nothing moved, so the indicator of the finger's move has faded.
  Expect(scroller.IndicatorOpacity(Ms(2000)) == 0);
  Scroller fresh = Over(100, 400);
  fresh.Reveal(10, 90, 0);
  Expect(fresh.Offset(0) == 0);
  Expect(fresh.IndicatorOpacity(Ms(1)) == 0);
}

void TestRevealingARectangleBelowOrAboveScrollsTheLeastItMust() {
  Scroller scroller = Over(100, 400);
  scroller.Reveal(150, 190, 0);
  Expect(Near(scroller.Offset(0), 90));
  scroller.Reveal(20, 40, Ms(10));
  Expect(Near(scroller.Offset(Ms(10)), 20));
  // Partly shown: only the hidden part is brought in.
  scroller.Reveal(100, 130, Ms(20));
  Expect(Near(scroller.Offset(Ms(20)), 30));
  scroller.Reveal(10, 50, Ms(30));
  Expect(Near(scroller.Offset(Ms(30)), 10));
}

void TestRevealingARectangleTallerThanTheNodeShowsItsTop() {
  Scroller scroller = Over(100, 400);
  scroller.Reveal(150, 290, 0);
  Expect(Near(scroller.Offset(0), 150));
}

void TestRevealingStaysWithinTheContentAndStopsWhatMoves() {
  Scroller scroller = Over(100, 400);
  scroller.Reveal(380, 480, 0);
  Expect(Near(scroller.Offset(0), 300));
  Scroller easing = Over(100, 400);
  easing.OnScroll(Source::kWheel, 120, false, 0);
  easing.Reveal(150, 190, Ms(40));
  Expect(Near(easing.Offset(Ms(40)), 90));
  Expect(Near(easing.Offset(Ms(900)), 90));
  Expect(!easing.Animating(Ms(100)));
  Expect(easing.IndicatorOpacity(Ms(40)) == 1);
}

// ----- The scroll bar (R72, R74, R75).

// Covers: toolkit-demo R74
void TestDraggingTheThumbKeepsThePressedPointUnderThePointer() {
  Scroller scroller = Over(100, 400);
  // The thumb is 25 long over a room of 75: 4 units of content for each of it.
  scroller.BeginDrag(10, Ms(10));
  Expect(scroller.Dragging());
  scroller.DragTo(47.5, Ms(20));
  Expect(Near(scroller.Offset(Ms(20)), 150));
  scroller.DragTo(20, Ms(30));
  Expect(Near(scroller.Offset(Ms(30)), 40));
  // Grabbed at 12.5 into the thumb of 25 at 150: not moved by the press.
  Scroller middle = Over(100, 400);
  Finger(middle, 150, 0);
  middle.BeginDrag(50, Ms(10));
  Expect(Near(middle.Offset(Ms(10)), 150));
  middle.DragTo(50, Ms(20));
  Expect(Near(middle.Offset(Ms(20)), 150));
  middle.DragTo(62.5, Ms(30));
  Expect(Near(middle.Offset(Ms(30)), 200));
}

void TestTheThumbGoesNoFurtherThanItsRoomAndComesBackWhereThePointerIs() {
  Scroller scroller = Over(100, 400);
  scroller.BeginDrag(10, 0);
  scroller.DragTo(1000, Ms(10));
  Expect(Near(scroller.Offset(Ms(10)), 300));
  scroller.DragTo(-500, Ms(20));
  Expect(Near(scroller.Offset(Ms(20)), 0));
  // The pointer went 1,000 past the end, but the thumb comes back as soon
  // as the pointer is where the pressed point is again.
  scroller.DragTo(1000, Ms(30));
  scroller.DragTo(10 + 37.5, Ms(40));
  Expect(Near(scroller.Offset(Ms(40)), 150));
}

// Covers: spike-1 bug-reviewer 8: a thumb with no room to move is held where
// it is, and the offset is never undefined.
void TestAThumbWithNoRoomLeavesTheOffsetAtZero() {
  Scroller scroller = Over(20, 1000);
  scroller.BeginDrag(5, 0);
  scroller.DragTo(15, Ms(10));
  Expect(scroller.Offset(Ms(10)) == 0);
  Scroller fits = Over(100, 100);
  fits.BeginDrag(5, 0);
  fits.DragTo(50, Ms(10));
  Expect(fits.Offset(Ms(10)) == 0);
}

void TestAPressOnTheThumbStopsAnEaseAndAGlideAndAMoveIsAtOnce() {
  Scroller easing = Over(100, 400);
  easing.OnScroll(Source::kWheel, 120, false, 0);
  const double at_80 = easing.Offset(Ms(80));
  easing.BeginDrag(10, Ms(80));
  Expect(Near(easing.Offset(Ms(80)), at_80));
  Expect(Near(easing.Offset(Ms(500)), at_80));
  Expect(!easing.Animating(Ms(100)));
  Scroller gliding = Over(100, 4000);
  for (int i = 0; i < 5; ++i) {
    Finger(gliding, 3, 10 + 20 * i);
  }
  gliding.OnScroll(Source::kFinger, 0, true, Ms(100));
  const double at_200 = gliding.Offset(Ms(200));
  gliding.BeginDrag(10, Ms(200));
  Expect(Near(gliding.Offset(Ms(900)), at_200, 0.0001));
}

void TestEndingTheDragEndsIt() {
  Scroller scroller = Over(100, 400);
  scroller.BeginDrag(10, 0);
  scroller.EndDrag(Ms(10));
  Expect(!scroller.Dragging());
  scroller.DragTo(40, Ms(20));
  Expect(scroller.Offset(Ms(20)) == 0);
  // A drag that was never begun moves nothing.
  Scroller never = Over(100, 400);
  never.DragTo(40, 0);
  Expect(never.Offset(0) == 0);
}

// Covers: toolkit-demo R72
void TestTheBarShowsWhileThePointerIsOverItOrAPressHoldsAndFor800MsAfter() {
  Scroller scroller = Over(100, 400);
  Expect(scroller.BarOpacity(0) == 0);
  scroller.SetBarOver(true, Ms(1000));
  Expect(scroller.BarOpacity(Ms(1000)) == 1);
  Expect(scroller.BarOpacity(Ms(900000)) == 1);
  scroller.SetBarOver(false, Ms(2000));
  Expect(scroller.BarOpacity(Ms(2000)) == 1);
  Expect(scroller.BarOpacity(Ms(2800)) == 1);
  Expect(Near(scroller.BarOpacity(Ms(2900)), 0.5, 0.001));
  Expect(scroller.BarOpacity(Ms(3000)) == 0);
  Expect(scroller.BarOpacity(Ms(9000)) == 0);
}

void TestAPressKeepsTheBarShownWhereverThePointerGoes() {
  Scroller scroller = Over(100, 400);
  scroller.SetBarOver(true, 0);
  scroller.BeginDrag(10, Ms(10));
  scroller.SetBarOver(false, Ms(20));
  Expect(scroller.BarOpacity(Ms(60000)) == 1);
  scroller.EndDrag(Ms(70000));
  Expect(scroller.BarOpacity(Ms(70000 + 800)) == 1);
  Expect(scroller.BarOpacity(Ms(70000 + 1000)) == 0);
  // The same for a press in the track.
  Scroller track = Over(100, 400);
  track.BeginPage(90, 0);
  Expect(track.BarOpacity(Ms(60000)) == 1);
  track.EndPage(Ms(60000));
  Expect(track.BarOpacity(Ms(60000 + 900)) < 1);
}

void TestTheBarFadesOverTheFadeDurationAndHasItsOwnDeadlineAndAnimation() {
  Scroller scroller = Over(100, 400);
  scroller.SetBarOver(true, 0);
  Expect(!scroller.Animating(Ms(5000)));
  scroller.SetBarOver(false, Ms(1000));
  Expect(scroller.NextDeadline(Ms(1000)) ==
         std::optional<std::int64_t>(Ms(1800)));
  Expect(!scroller.Animating(Ms(1799)));
  Expect(scroller.Animating(Ms(1800)));
  Expect(scroller.Animating(Ms(1999)));
  Expect(!scroller.Animating(Ms(2000)));
  Expect(!scroller.NextDeadline(Ms(1800)).has_value());
  scroller.SetTiming(ScrollTiming{.ease_ms = 160, .fade_ms = 0});
  scroller.SetBarOver(true, Ms(3000));
  scroller.SetBarOver(false, Ms(3001));
  Expect(scroller.BarOpacity(Ms(3001 + 801)) == 0);
}

// Covers: toolkit-demo R75
void TestAPressInTheTrackMovesOnePageEasedTowardsThePointer() {
  Scroller scroller = Over(100, 400);
  // The thumb is at the top, 25 long; the press is below it.
  scroller.BeginPage(90, Ms(1000));
  Expect(Near(scroller.Offset(Ms(1000)), 0));
  Expect(
      Near(scroller.Offset(Ms(1080)), 52 * Ease(app::Easing::kEaseOut, 0.5)));
  Expect(Near(scroller.Offset(Ms(1160)), 52));
  // The thumb at 300 is at the bottom: a press above it pages up.
  Scroller bottom = Over(100, 400);
  Finger(bottom, 300, 0);
  bottom.BeginPage(10, Ms(1000));
  Expect(Near(bottom.Offset(Ms(1200)), 248));
}

void TestHeldFor500MillisecondsAPressPagesAgainEvery100UntilTheThumbCoversIt() {
  Scroller scroller = Over(100, 400);
  scroller.BeginPage(90, 0);
  Expect(scroller.NextDeadline(Ms(0)) == std::optional<std::int64_t>(Ms(500)));
  scroller.OnTime(Ms(499));
  Expect(Near(scroller.Offset(Ms(900)), 52));
  scroller.OnTime(Ms(500));
  Expect(Near(scroller.Offset(Ms(700)), 104));
  scroller.OnTime(Ms(600));
  Expect(Near(scroller.Offset(Ms(800)), 156));
  scroller.OnTime(Ms(700));
  scroller.OnTime(Ms(800));
  // The thumb is at 260 of 300, top 65 to 90, which does not cover 90: one
  // page more, to the end, where it covers it.
  scroller.OnTime(Ms(900));
  Expect(Near(scroller.Offset(Ms(2000)), 300));
  // The thumb covers it now: no page is due, and only the indicator's hold
  // is left to wait for.
  Expect(scroller.NextDeadline(Ms(900)) ==
         std::optional<std::int64_t>(Ms(900 + 160 + 800)));
  scroller.OnTime(Ms(1000));
  Expect(Near(scroller.Offset(Ms(2000)), 300));
}

void TestAReleaseEndsThePaging() {
  Scroller scroller = Over(100, 400);
  scroller.BeginPage(90, 0);
  scroller.OnTime(Ms(500));
  scroller.EndPage(Ms(550));
  const double at = scroller.Offset(Ms(2000));
  scroller.OnTime(Ms(600));
  scroller.OnTime(Ms(3000));
  Expect(Near(scroller.Offset(Ms(5000)), at, 0.0001));
  Expect(!scroller.NextDeadline(Ms(3000)).has_value());
}

void TestThePointerMovingInTheTrackChangesWhichWayItPages() {
  Scroller scroller = Over(100, 400);
  Finger(scroller, 150, 0);
  scroller.BeginPage(95, Ms(10));
  scroller.PageTo(5);
  scroller.OnTime(Ms(510));
  // The first page went down and the second up from where it had got to.
  Expect(Near(scroller.Offset(Ms(2000)), 150 + 52 - 52));
}

void TestAPressWhereTheThumbIsDoesNotPageAndANodeTooShortToPageDoesNot() {
  Scroller scroller = Over(100, 400);
  scroller.BeginPage(10, 0);
  Expect(Near(scroller.Offset(Ms(500)), 0));
  Expect(!scroller.NextDeadline(Ms(0)).has_value());
  // A page of a node 48 units tall or less is none.
  Scroller short_node = Over(40, 400);
  short_node.BeginPage(35, 0);
  short_node.OnTime(Ms(500));
  Expect(Near(short_node.Offset(Ms(1000)), 0));
  Expect(!short_node.Animating(Ms(10)));
}

void TestPagingOnATimeWhenNothingPagesDoesNothing() {
  Scroller scroller = Over(100, 400);
  scroller.OnTime(Ms(500));
  Expect(scroller.Offset(Ms(600)) == 0);
}

// Covers: canvas-slider R21: with another bar in the corner the track is
// shorter than the node: a drag along it still reaches the content's end.
void TestAThumbDraggedToTheEndOfAShortTrackReachesTheContentsEnd() {
  Scroller scroller = Over(100, 400);
  scroller.SetCorner(10);
  // The thumb is at the top, 24 long, on a track of 90.
  scroller.BeginDrag(5, 0);
  scroller.DragTo(38, Ms(10));
  Expect(Near(scroller.Offset(Ms(10)), 150));
  scroller.DragTo(100, Ms(20));
  Expect(Near(scroller.Offset(Ms(20)), 300));
}

// Covers: canvas-slider R23: the point at the view's center stays at the same
// share of the content, there and back, and the view's new size counts.
void TestKeepingTheCenterHoldsItsShareOfTheContent() {
  Scroller scroller = Over(300, 600);
  Finger(scroller, 150, 10);
  scroller.KeepCenter(300, 1200, Ms(20));
  Expect(Near(scroller.Offset(Ms(20)), 450));
  scroller.KeepCenter(300, 600, Ms(30));
  Expect(Near(scroller.Offset(Ms(30)), 150));
  scroller.KeepCenter(100, 1200, Ms(40));
  Expect(Near(scroller.Offset(Ms(40)), 550));
}

// Covers: canvas-slider R23: the offset is held within the content, and a
// scroller that had no content yet stays at its start.
void TestKeepingTheCenterHoldsTheOffsetInTheContent() {
  Scroller scroller = Over(100, 400);
  Finger(scroller, 300, 10);
  scroller.KeepCenter(100, 100, Ms(20));
  Expect(Near(scroller.Offset(Ms(20)), 0));
  Scroller fresh;
  fresh.KeepCenter(100, 400, Ms(0));
  Expect(Near(fresh.Offset(Ms(0)), 0));
}

// Covers: canvas-slider R23: a glide and an eased scroll under way end where
// they are.
void TestKeepingTheCenterEndsAGlideAndAnEase() {
  Scroller gliding = Flicked(4000);
  gliding.KeepCenter(100, 8000, Ms(150));
  Expect(Near(gliding.Offset(Ms(600)), gliding.Offset(Ms(150))));
  Scroller easing = Over(100, 4000);
  easing.OnScroll(Source::kWheel, 1200, false, 0);
  easing.KeepCenter(100, 8000, Ms(40));
  Expect(Near(easing.Offset(Ms(600)), easing.Offset(Ms(40))));
}

// Covers: canvas-slider R23: a thumb drag under way ends, so the pointer's
// further moves leave the content, and the bar fades; a held page ends too.
void TestKeepingTheCenterEndsAThumbDragAndAHeldPage() {
  Scroller dragged = Over(100, 400);
  dragged.BeginDrag(5, 0);
  dragged.KeepCenter(100, 800, Ms(10));
  const double held = dragged.Offset(Ms(10));
  dragged.DragTo(60, Ms(20));
  Expect(!dragged.Dragging() && Near(dragged.Offset(Ms(20)), held));
  Expect(dragged.BarOpacity(Ms(5000)) == 0);
  Scroller paged = Over(100, 4000);
  paged.BeginPage(90, 0);
  paged.KeepCenter(100, 8000, Ms(400));
  const double at = paged.Offset(Ms(400));
  paged.OnTime(Ms(500));
  Expect(Near(paged.Offset(Ms(5000)), at));
  Expect(paged.BarOpacity(Ms(5000)) == 0);
}

// ----- The range changing.

void TestShrinkingTheContentHoldsTheOffsetInTheNewRange() {
  Scroller scroller = Over(100, 400);
  Finger(scroller, 250, 0);
  scroller.SetExtent(100, 200, Ms(10));
  Expect(Near(scroller.Offset(Ms(10)), 100));
  scroller.SetExtent(100, 50, Ms(20));
  Expect(Near(scroller.Offset(Ms(20)), 0));
  scroller.SetExtent(100, 500, Ms(30));
  Expect(Near(scroller.Offset(Ms(30)), 0));
}

void TestTheSameExtentAgainChangesNothing() {
  Scroller scroller = Over(100, 400);
  scroller.OnScroll(Source::kWheel, 120, false, 0);
  const double before = scroller.Offset(Ms(80));
  scroller.SetExtent(100, 400, Ms(80));
  Expect(Near(scroller.Offset(Ms(80)), before, 0.0001));
  Expect(Near(scroller.Offset(Ms(160)), 48, 0.0001));
}

void TestAnEaseCarriesOnWithinANewRange() {
  Scroller scroller = Over(100, 400);
  scroller.OnScroll(Source::kWheel, 120, false, 0);
  scroller.OnScroll(Source::kWheel, 120, false, 0);
  scroller.SetExtent(100, 120, Ms(40));
  Expect(Near(scroller.Offset(Ms(300)), 20));
  Expect(scroller.Offset(Ms(40)) <= 20);
}

void TestAGlideCarriesOnWithinANewRange() {
  Scroller scroller = Flicked(4000);
  scroller.SetExtent(100, 130, Ms(200));
  Expect(scroller.Offset(Ms(200)) <= 30);
  Expect(Near(scroller.Offset(Ms(5000)), 30, 0.0001));
  // A range that grows gives the glide room to go on.
  Scroller grown = Over(100, 130);
  for (int i = 0; i < 5; ++i) {
    Finger(grown, 3, 10 + 20 * i);
  }
  grown.OnScroll(Source::kFinger, 0, true, Ms(100));
  const double at_200 = grown.Offset(Ms(200));
  grown.SetExtent(100, 4000, Ms(200));
  Expect(Near(grown.Offset(Ms(200)), at_200, 0.0001));
  Expect(grown.Offset(Ms(900)) > at_200);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheThumbIsTheNodesShareOfTheContentAtTheOffset();
  TestTheThumbIsAtLeast24UnitsButNeverLongerThanTheNode();
  TestAContentNoTallerThanTheNodeHasAThumbAsLongAsTheNode();
  TestTheThumbsOffsetIsHeldInTheRange();
  TestTheOffsetStartsAtZeroAndTheMaximumIsTheContentLessTheNode();
  TestANotchMovesTheContent48UnitsEasedOutOver160Milliseconds();
  TestAPartOfANotchMovesItsShare();
  TestAFurtherNotchAddsToTheTargetFromWhereTheContentIs();
  TestTheTargetAndTheOffsetStayWithinTheContent();
  TestAScrollThatCannotMoveTheContentMakesNoMotion();
  TestAWheelsStopFlagMeansNothing();
  TestAScrollCanMoveTheContentWhereItIsNotAtTheEndItGoesTo();
  TestTheContentLessThanTheNodeCannotMove();
  TestTheEaseTakesTheThemesDuration();
  TestAnEaseOfNoDurationMovesAtOnce();
  TestAFingerAndAContinuousSourceMoveTheContentAtOnceByTheirPoints();
  TestAFingerStaysWithinTheContent();
  TestAFingerEventEndsAnEaseWhereItIs();
  TestAFingerLiftedAtOrAbove100UnitsPerSecondGlidesOn();
  TestTheGlideEndsWhenItsSpeedFallsBelow20UnitsPerSecond();
  TestTheGlideEndsAtAnEndOfTheContent();
  TestAGlideBackwardsGoesTowardsTheStart();
  TestAFingerLiftedBelow100UnitsPerSecondDoesNotGlide();
  TestOnlyTheLast100MillisecondsOfAFingerSetTheGlidesSpeed();
  TestAContinuousSourceNeverGlidesAndItsStopMeansNothing();
  TestAFingerLiftedAtAnEndOfTheContentDoesNotGlide();
  TestAnyScrollEventStopsTheGlide();
  TestAPressStopsTheGlideWhereItIs();
  TestTheIndicatorShowsWhileTheContentMovesAndFor800MillisecondsAfter();
  TestTheIndicatorFadesOutOverTheFadeDuration();
  TestTheIndicatorHoldsFrom800MillisecondsAfterTheLastMove();
  TestTheIndicatorStaysWhileAGlideMovesAndHoldsAfterItsEnd();
  TestTheIndicatorShowsWhileAGlideThatStopsAPressMoved();
  TestItAnimatesWhileItEasesGlidesOrFadesAndWaitsForTheFadeInTheHold();
  TestRevealingARectangleThatShowsDoesNotMoveTheContent();
  TestRevealingARectangleBelowOrAboveScrollsTheLeastItMust();
  TestRevealingARectangleTallerThanTheNodeShowsItsTop();
  TestRevealingStaysWithinTheContentAndStopsWhatMoves();
  TestDraggingTheThumbKeepsThePressedPointUnderThePointer();
  TestTheThumbGoesNoFurtherThanItsRoomAndComesBackWhereThePointerIs();
  TestAThumbWithNoRoomLeavesTheOffsetAtZero();
  TestAThumbDraggedToTheEndOfAShortTrackReachesTheContentsEnd();
  TestKeepingTheCenterHoldsItsShareOfTheContent();
  TestKeepingTheCenterHoldsTheOffsetInTheContent();
  TestKeepingTheCenterEndsAGlideAndAnEase();
  TestKeepingTheCenterEndsAThumbDragAndAHeldPage();
  TestAPressOnTheThumbStopsAnEaseAndAGlideAndAMoveIsAtOnce();
  TestEndingTheDragEndsIt();
  TestTheBarShowsWhileThePointerIsOverItOrAPressHoldsAndFor800MsAfter();
  TestAPressKeepsTheBarShownWhereverThePointerGoes();
  TestTheBarFadesOverTheFadeDurationAndHasItsOwnDeadlineAndAnimation();
  TestAPressInTheTrackMovesOnePageEasedTowardsThePointer();
  TestHeldFor500MillisecondsAPressPagesAgainEvery100UntilTheThumbCoversIt();
  TestAReleaseEndsThePaging();
  TestThePointerMovingInTheTrackChangesWhichWayItPages();
  TestAPressWhereTheThumbIsDoesNotPageAndANodeTooShortToPageDoesNot();
  TestPagingOnATimeWhenNothingPagesDoesNothing();
  TestShrinkingTheContentHoldsTheOffsetInTheNewRange();
  TestTheSameExtentAgainChangesNothing();
  TestAnEaseCarriesOnWithinANewRange();
  TestAGlideCarriesOnWithinANewRange();
  TestShiftMovesTheOffsetAtOnceAndNeverBelowZero();
  TestShiftCarriesAnEaseToItsShiftedTarget();
  TestShiftMovesWhereAnEaseStarts();
  TestShiftMovesWhereAGlideStarts();
  TestShiftShowsTheIndicatorOnlyWhenItMovesTheContent();
  TestScrollByMovesTheContentAtOnceWithinTheRange();
  return check_status();
}
