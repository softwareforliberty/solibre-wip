// Covers: steadier-speed-checks R7, R8, R9, R10
//
// What the speed programs share: the failing limit, the figure's line, and
// the repeated timing that keeps the fastest of its runs after a warm-up.
#include "speed_support.h"

#include <array>
#include <cstddef>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The figures are the tests' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::testing::speed::FailingLimit;
using solibre::display::testing::speed::FigureLine;
using solibre::display::testing::speed::Repeat;
using solibre::display::testing::speed::RepeatedTiming;
using solibre::display::testing::speed::ReportFigure;
using solibre::display::testing::speed::RunsLine;
using solibre::testing::Expect;

void TestAFigureAtItsLimitPassesAndEndsOverTarget() {
  const double limit = FailingLimit(33.0);
  Expect(!ReportFigure("p", "w", limit, 33.0));
  Expect(FigureLine("p", "w", limit, 33.0) ==
         "p: w 36.30 ms (target 33.00 ms, limit 36.30 ms) over target");
}

void TestAFigureJustAboveItsLimitFailsAndEndsOver() {
  const double value = FailingLimit(33.0) + 0.01;
  Expect(ReportFigure("p", "w", value, 33.0));
  Expect(FigureLine("p", "w", value, 33.0) ==
         "p: w 36.31 ms (target 33.00 ms, limit 36.30 ms) OVER");
}

void TestAFigureBetweenItsTargetAndLimitPassesAndEndsOverTarget() {
  Expect(!ReportFigure("p", "w", 34.0, 33.0));
  Expect(FigureLine("p", "w", 34.0, 33.0) ==
         "p: w 34.00 ms (target 33.00 ms, limit 36.30 ms) over target");
}

void TestAFigureUnderItsTargetEndsWithNoSuffix() {
  Expect(!ReportFigure("p", "w", 5.0, 100.0));
  Expect(FigureLine("sheet-speed", "open 1,000 x 26 numbers", 5.0, 100.0) ==
         "sheet-speed: open 1,000 x 26 numbers 5.00 ms (target 100.00 ms, "
         "limit 110.00 ms)");
}

// A workload that is slow on its first call only, as a cold first run is.
void TestTheFigureIsTheFastestRunAfterTheWarmUp() {
  const std::array<double, 6> timings = {50, 10, 11, 12, 13, 14};
  std::size_t calls = 0;
  const RepeatedTiming timing = Repeat([&] { return timings.at(calls++); });
  Expect(calls == 6);
  Expect(timing.warm_up_ms == 50.0);
  Expect(timing.runs_ms == (std::array<double, 5>{10, 11, 12, 13, 14}));
  Expect(timing.Value() == 10.0);
}

void TestTheRunsLineGivesTheWarmUpAndEachRun() {
  const RepeatedTiming timing{.warm_up_ms = 50.0,
                              .runs_ms = {10.0, 11.5, 12.0, 13.0, 14.25}};
  Expect(RunsLine("text-area-speed", "prose first frame", timing) ==
         "text-area-speed: prose first frame warm-up 50.00 ms, runs 10.00, "
         "11.50, 12.00, 13.00, 14.25 ms");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAFigureAtItsLimitPassesAndEndsOverTarget();
  TestAFigureJustAboveItsLimitFailsAndEndsOver();
  TestAFigureBetweenItsTargetAndLimitPassesAndEndsOverTarget();
  TestAFigureUnderItsTargetEndsWithNoSuffix();
  TestTheFigureIsTheFastestRunAfterTheWarmUp();
  TestTheRunsLineGivesTheWarmUpAndEachRun();
  return check_status();
}
