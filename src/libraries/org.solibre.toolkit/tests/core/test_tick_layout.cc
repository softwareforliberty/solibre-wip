// Covers: slider-follow-ups R8, R9
//
// Which of a slider's tick marks show on a track of a length, and which of
// those are the middle and the ends.
#include "core/tick_layout.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/mark_values.h"

// The numbers are ranges, marks and lengths in units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::MarkForm;
using solibre::toolkit::detail::MarkInterval;
using solibre::toolkit::detail::MarkList;
using solibre::toolkit::detail::MarkValues;
using solibre::toolkit::detail::ShownMark;
using solibre::toolkit::detail::ShownMarks;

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
  // So fine that its multiples are beyond counting one by one.
  const auto fine = Shown(MarkInterval{3e-14}, 1000, 0);
  Expect(fine.size() > 90 && fine.size() <= 101);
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
  // 97 stays as the highest, and 48 as the middle, before 45 from below.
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
  TestATrackUnderTheClosestDistanceShowsNoMarks();
  TestAListsMarksStayInTheOrderEndsMiddleAndFromTheLowestUp();
  TestAListsEndsAndMiddleAreItsValuesAtTheRangesEndsAndHalf();
  return check_status();
}
