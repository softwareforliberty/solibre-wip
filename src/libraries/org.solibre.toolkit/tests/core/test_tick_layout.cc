// Covers: slider-follow-ups R8, R9
//
// Which of a slider's tick marks show on a track of a length, which of those
// are the middle and the ends, and where they are across the slider.
#include "core/tick_layout.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/mark_values.h"

// The numbers are ranges, marks and lengths in units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::Across;
using solibre::toolkit::detail::MarkForm;
using solibre::toolkit::detail::MarkInterval;
using solibre::toolkit::detail::MarkList;
using solibre::toolkit::detail::MarkValues;
using solibre::toolkit::detail::ShownMark;
using solibre::toolkit::detail::ShownMarks;
using solibre::toolkit::detail::TickAcross;
using solibre::toolkit::detail::TickLook;

// The marks' values on 0 to `maximum`, as they show on a track of `length`.
std::vector<double> Shown(const MarkForm &form, double length,
                          double distance = 6, double maximum = 100) {
  std::vector<double> values;
  for (const ShownMark &mark :
       ShownMarks(MarkValues(form, 0, maximum), length, distance)) {
    values.push_back(mark.share * maximum);
  }
  return values;
}

// Whether `shown` are the marks every `step` from 0 to `maximum`.
bool Every(const std::vector<double> &shown, double step,
           double maximum = 100) {
  const auto count = static_cast<std::size_t>(std::lround(maximum / step)) + 1;
  if (shown.size() != count) {
    return false;
  }
  for (std::size_t i = 0; i < count; ++i) {
    const double off = shown.at(i) - (static_cast<double>(i) * step);
    if (off > 1e-9 || off < -1e-9) {
      return false;
    }
  }
  return true;
}

// Whether `shown` are `expected`.
bool Near(const std::vector<double> &shown,
          const std::vector<double> &expected) {
  return std::ranges::equal(shown, expected, [](double one, double other) {
    return one - other < 1e-9 && other - one < 1e-9;
  });
}

// A slider `length` long, as R8's cases give it, has a track 16 less.
constexpr double kTrackOf160 = 144;
constexpr double kTrackOf120 = 104;

// Covers: slider-follow-ups R8
void TestMarksThatFitAllShow() {
  Expect(Every(Shown(MarkInterval{5}, kTrackOf160), 5));
}

// Covers: slider-follow-ups R8
void TestMarksTooCloseAreLeftOutEvenlyAndTheMiddleStays() {
  Expect(Every(Shown(MarkInterval{2}, kTrackOf160), 10));
  Expect(Every(Shown(MarkInterval{2}, kTrackOf160, 0), 2));
  Expect(Every(Shown(MarkInterval{5}, kTrackOf120), 10));
  Expect(Every(Shown(MarkInterval{5}, kTrackOf120, 12), 25));
}

// Covers: slider-follow-ups R8
void TestAPrimeNumberOfIntervalsCanLeaveOnlyTheEnds() {
  Expect(Every(Shown(MarkInterval{1}, kTrackOf120, 6, 23), 23, 23));
  Expect(Every(Shown(MarkInterval{1}, kTrackOf160, 6, 26), 13, 26));
}

// Covers: slider-follow-ups R8
void TestADistanceMetExactlyKeepsEveryMark() {
  // Three intervals of 0.1 on a track of 18 are 6 apart, give or take
  // rounding.
  Expect(Shown(MarkInterval{0.1}, 18, 6, 0.3).size() == 4);
}

// Covers: slider-follow-ups R8
void TestNoMoreThanAHundredAndOneMarksShow() {
  Expect(Every(Shown(MarkInterval{0.5}, 1000, 0), 1));
  Expect(Every(Shown(MarkInterval{1e-7}, 1000, 0), 1));
  Expect(Every(Shown(MarkInterval{1e-320}, 1000, 0), 1));
}

// Covers: slider-follow-ups R8, R11
void TestEachMarkSaysWhetherItIsTheMiddleOrAnEnd() {
  const auto shown = ShownMarks(MarkValues(MarkInterval{25}, 0, 100), 144, 6);
  const std::vector<ShownMark> expected = {{.share = 0, .end = true},
                                           {.share = 0.25},
                                           {.share = 0.5, .middle = true},
                                           {.share = 0.75},
                                           {.share = 1, .end = true}};
  Expect(shown == expected);
  for (const ShownMark &mark :
       ShownMarks(MarkValues(MarkInterval{20}, 0, 100), 144, 6)) {
    Expect(!mark.middle);
  }
}

// Covers: slider-follow-ups R8
void TestAnUnevenIntervalKeepsTheEndsAndDropsAMarkTooCloseToTheMaximum() {
  Expect(Near(Shown(MarkInterval{30}, kTrackOf160), {0, 30, 60, 90, 100}));
  Expect(Near(Shown(MarkInterval{30}, kTrackOf160, 20), {0, 30, 60, 100}));
  Expect(Near(Shown(MarkInterval{60}, kTrackOf160, 70), {0, 100}));
  Expect(Near(Shown(MarkInterval{150}, kTrackOf160), {0, 100}));
  // Every second multiple of 3, less 96, which is 5.76 units from 100.
  const auto shown = Shown(MarkInterval{3}, kTrackOf160);
  Expect(shown.size() == 17 &&
         Near({shown.at(1), shown.at(15), shown.at(16)}, {6, 90, 100}));
}

// Covers: slider-follow-ups R8
void TestAnUnevenIntervalShowsNoMoreThanAHundredAndOneMarks() {
  // Every third multiple would be 113 marks.
  Expect(Shown(MarkInterval{0.3}, 1000, 0).size() == 85);
  // The mark at 100 is too close to 100.5, which leaves 101 marks of all, but
  // with no closest distance it stays, so only every second one shows.
  Expect(Shown(MarkInterval{1}, 1000, 6, 100.5).size() == 101);
  Expect(Shown(MarkInterval{1}, 1000, 0, 100.5).size() == 52);
  // On a track of 1000, the 100th of every 27th multiple is the rounding
  // slack, a millionth of a unit, short of the closest distance from the
  // maximum, so rounding settles whether it stays. Left out, 101 marks show.
  // Kept, it is one too many, and every 28th shows instead, 98 marks, though
  // the first k worked out for that may round down to 27 again.
  const auto edge = Shown(MarkInterval{0.036814814851851854}, 1000).size();
  Expect(edge == 98 || edge == 101);
  // So fine that its multiples are beyond counting one by one.
  const auto fine = Shown(MarkInterval{3e-14}, 1000, 0);
  Expect(fine.size() > 90 && fine.size() <= 101);
}

// The marks of an uneven `interval` on 0 to 100, found by trying every k from
// 1 up against R8's two limits.
std::vector<double> BySearch(double interval, double track, double distance) {
  const double multiples = std::floor(100 / interval);
  const auto far = [&](double apart) {
    return apart / 100 * track >= distance - 1e-6;
  };
  for (int k = 1;; ++k) {
    double count = std::floor(multiples / k);
    if (count > 0 && !far(100 - (count * k * interval))) {
      --count;
    }
    if (count > 99 || !far(k * interval)) {
      continue;
    }
    std::vector<double> marks = {0};
    for (int i = 1; i <= static_cast<int>(count); ++i) {
      marks.push_back(i * k * interval);
    }
    marks.push_back(100);
    return marks;
  }
}

// Covers: slider-follow-ups R8
void TestAnUnevenIntervalShowsTheSmallestKThatKeepsBothLimits() {
  // 0.4975 and 0.0049627 leave one multiple more than may show at the first k
  // tried, so a later one is needed.
  for (const double interval : {0.07, 0.3, 0.4975, 0.0049627, 0.55, 0.99, 1.7,
                                3.0, 7.0, 13.0, 30.0, 45.0, 70.0}) {
    for (const double track : {40.0, 104.0, 144.0, 500.0, 1000.0, 3000.0}) {
      for (const double distance : {0.0, 6.0, 8.0, 12.0}) {
        Expect(Near(Shown(MarkInterval{interval}, track, distance),
                    BySearch(interval, track, distance)),
               std::to_string(interval) + " " + std::to_string(track) + " " +
                   std::to_string(distance) + "\n");
      }
    }
  }
}

// Covers: slider-follow-ups R9
void TestATrackUnderTheClosestDistanceShowsNoMarks() {
  Expect(Shown(MarkInterval{50}, 5).empty());
  Expect(Shown(MarkInterval{30}, 5).empty());
  Expect(Near(Shown(MarkInterval{50}, 6), {0, 100}));
  // A slider no longer than its knob has no track.
  Expect(Shown(MarkInterval{50}, 0, 0).empty());
  Expect(Shown(MarkInterval{50}, -4, 0).empty());
}

// Covers: slider-follow-ups R8
void TestAListsMarksStayInTheOrderEndsMiddleAndFromTheLowestUp() {
  Expect(Near(Shown(MarkList{{0, 2, 50, 100}}, kTrackOf160), {0, 50, 100}));
  Expect(
      Near(Shown(MarkList{{0, 2, 50, 100}}, kTrackOf160, 0), {0, 2, 50, 100}));
  // 97 stays as the highest, and 50 as the middle, before 45 from below.
  Expect(Near(Shown(MarkList{{3, 45, 50, 53, 97}}, 100, 6), {3, 50, 97}));
  // Neighbors are taken from the lowest up.
  Expect(Near(Shown(MarkList{{10, 20, 24, 28, 90}}, 100, 6), {10, 20, 28, 90}));
  Expect(Shown(MarkList{}, kTrackOf160).empty());
}

// Covers: slider-follow-ups R8, R11
void TestAListsEndsAndMiddleAreItsValuesAtTheRangesEndsAndHalf() {
  // The middle is half a millionth of the range past the half.
  constexpr double kPast = 1.0 / 16384;
  const auto shown = ShownMarks(
      MarkValues(MarkList{{0, 32, 64 + kPast, 128}}, 0, 128), 144, 6);
  const std::vector<ShownMark> expected = {
      {.share = 0, .end = true},
      {.share = 0.25},
      {.share = 0.5 + (kPast / 128), .middle = true},
      {.share = 1, .end = true}};
  Expect(shown == expected);
  // No value within a millionth of the range of an end or of the half.
  for (const ShownMark &mark :
       ShownMarks(MarkValues(MarkList{{1, 49, 99}}, 0, 100), 144, 6)) {
    Expect(!mark.middle && !mark.end);
  }
}

// Covers: slider-follow-ups R8, R11
void TestAListsMiddleStaysTheMiddleWhenItIsItsLowestOrHighest() {
  for (const auto &list : std::vector<std::vector<double>>{
           {50}, {50, 80}, {20, 50}, {0, 50}, {50, 100}}) {
    int middles = 0;
    for (const ShownMark &mark :
         ShownMarks(MarkValues(MarkList{list}, 0, 100), kTrackOf160, 6)) {
      if (mark.middle) {
        Expect(mark.share == 0.5);
        ++middles;
      }
    }
    Expect(middles == 1);
  }
}

// The knob is 16 across.
constexpr double kKnob = 16;

// A size of R27, with its row of R12's table: where every mark starts, from
// the knob's center, how long a plain and a longer one are, and the
// thickness by whether any is longer and whether the bar is in the middle.
struct Size {
  double length;
  double gap;
  double start;
  double longer;
  double longer_thickness;
  double longer_off_center;
  double plain_thickness;
  double plain_off_center;
};

constexpr Size kRegular = {.length = 6,
                           .gap = 4,
                           .start = 12,
                           .longer = 10,
                           .longer_thickness = 44,
                           .longer_off_center = 34,
                           .plain_thickness = 36,
                           .plain_off_center = 30};
constexpr Size kCompact = {.length = 4,
                           .gap = 2,
                           .start = 10,
                           .longer = 8,
                           .longer_thickness = 36,
                           .longer_off_center = 30,
                           .plain_thickness = 28,
                           .plain_off_center = 26};
constexpr Size kAiry = {.length = 8,
                        .gap = 6,
                        .start = 14,
                        .longer = 12,
                        .longer_thickness = 52,
                        .longer_off_center = 38,
                        .plain_thickness = 44,
                        .plain_off_center = 34};

// The default look in `size`, with longer marks or none.
TickLook Look(const Size &size, bool longer = true) {
  TickLook look;
  look.length = size.length;
  look.gap = size.gap;
  look.longer_middle = longer;
  look.longer_ends = longer;
  look.centered = true;
  return look;
}

// Covers: slider-follow-ups R28
void TestAnAppThatSetsNoChoiceGetsEveryDefault() {
  const TickLook look;
  Expect(!look.both_sides && look.longer_middle && look.longer_ends);
  Expect(look.distance == 6 && look.centered);
  Expect(look.length == 6 && look.gap == 4 && look.thickness == 1);
  Expect(look.role == "slider.tick");
}

// Covers: slider-follow-ups R12
void TestTheThicknessFollowsR12sTable() {
  for (const Size &size : {kRegular, kCompact, kAiry}) {
    for (const bool longer : {true, false}) {
      const double thickness =
          longer ? size.longer_thickness : size.plain_thickness;
      TickLook look = Look(size, longer);
      Expect(Across(look, kKnob).thickness == thickness);
      look.both_sides = true;
      Expect(Across(look, kKnob).thickness == thickness);
      look.centered = false;
      Expect(Across(look, kKnob).thickness == thickness);
      look.both_sides = false;
      Expect(Across(look, kKnob).thickness ==
             (longer ? size.longer_off_center : size.plain_off_center));
    }
  }
}

// Covers: slider-follow-ups R12
void TestOnlyOneSideNotCenteredMovesTheKnobFromTheMiddle() {
  TickLook look = Look(kRegular);
  Expect(!Across(look, kKnob).knob_center);
  look.centered = false;
  Expect(Across(look, kKnob).knob_center == 12);
  look.both_sides = true;
  Expect(!Across(look, kKnob).knob_center);
}

// Covers: slider-follow-ups R11, R13, R15
void TestEveryMarkStartsItsSizesGapFromTheKnobsEdge() {
  for (const Size &size : {kRegular, kCompact, kAiry}) {
    Expect(Across(Look(size), kKnob).start == size.start);
  }
  // Clear of the focus ring, a band 2 wide round the knob.
  Expect(Across(Look(kRegular), kKnob).start - (kKnob / 2) - 2 == 2);
  Expect(Across(Look(kCompact), kKnob).start - (kKnob / 2) - 2 == 0);
  Expect(Across(Look(kAiry), kKnob).start - (kKnob / 2) - 2 == 4);
}

// Covers: slider-follow-ups R11, R27
void TestOnlyTheMarksChosenAreFourLonger() {
  for (const Size &size : {kRegular, kCompact, kAiry}) {
    const TickAcross both = Across(Look(size), kKnob);
    Expect(both.length == size.length);
    Expect(both.middle_length == size.longer);
    Expect(both.end_length == size.longer);
    TickLook look = Look(size);
    look.longer_ends = false;
    const TickAcross middle = Across(look, kKnob);
    Expect(middle.middle_length == size.longer);
    Expect(middle.end_length == size.length);
    Expect(middle.thickness == size.longer_thickness);
    const TickAcross none = Across(Look(size, false), kKnob);
    Expect(none.middle_length == size.length);
    Expect(none.end_length == size.length);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestMarksThatFitAllShow();
  TestMarksTooCloseAreLeftOutEvenlyAndTheMiddleStays();
  TestAPrimeNumberOfIntervalsCanLeaveOnlyTheEnds();
  TestADistanceMetExactlyKeepsEveryMark();
  TestNoMoreThanAHundredAndOneMarksShow();
  TestEachMarkSaysWhetherItIsTheMiddleOrAnEnd();
  TestAnUnevenIntervalKeepsTheEndsAndDropsAMarkTooCloseToTheMaximum();
  TestAnUnevenIntervalShowsNoMoreThanAHundredAndOneMarks();
  TestAnUnevenIntervalShowsTheSmallestKThatKeepsBothLimits();
  TestATrackUnderTheClosestDistanceShowsNoMarks();
  TestAListsMarksStayInTheOrderEndsMiddleAndFromTheLowestUp();
  TestAListsEndsAndMiddleAreItsValuesAtTheRangesEndsAndHalf();
  TestAListsMiddleStaysTheMiddleWhenItIsItsLowestOrHighest();
  TestAnAppThatSetsNoChoiceGetsEveryDefault();
  TestTheThicknessFollowsR12sTable();
  TestOnlyOneSideNotCenteredMovesTheKnobFromTheMiddle();
  TestEveryMarkStartsItsSizesGapFromTheKnobsEdge();
  TestOnlyTheMarksChosenAreFourLonger();
  return check_status();
}
