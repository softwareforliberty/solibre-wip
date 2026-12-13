// Covers: display-core R31, R29
//
// The frame-times text, with times rounded to tenths and percentiles by
// nearest rank, and when it is next written.
#include "core/frame_stats.h"

#include <optional>
#include <string>

#include "../../../../../../tests/support/check.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::FrameStats;

// Covers: toolkit-demo R8, Frame times: two more lines for the workers.
void TestAWorkersFramesAreCountedByTheirDrawTimeInMicroseconds() {
  FrameStats stats;
  stats.RecordWorker(false, 1500);
  stats.RecordWorker(false, 2500);
  stats.RecordWorker(true, 12349);
  CHECK(stats.Text() ==
        "partial 0 0.0 0.0 0.0\nfull 0 0.0 0.0 0.0\n"
        "worker-partial 2 1.5 2.5 2.5\nworker-full 1 12.3 12.3 12.3\n");
}

void TestADrawTimeIsRoundedToTenthsAndKeptInItsRange() {
  FrameStats stats;
  stats.RecordWorker(false, 49);
  stats.RecordWorker(false, 50);
  stats.RecordWorker(true, 10000000);
  stats.RecordWorker(true, 99999999);
  CHECK(
      stats.Text() ==
      "partial 0 0.0 0.0 0.0\nfull 0 0.0 0.0 0.0\n"
      "worker-partial 2 0.0 0.1 0.1\nworker-full 2 10000.0 10000.0 10000.0\n");
}

void TestAWorkersFrameWaitsToBeWritten() {
  FrameStats stats;
  CHECK(!stats.NextWrite(5).has_value());
  stats.RecordWorker(false, 10);
  CHECK(stats.NextWrite(5) == std::optional<FrameStats::Millis>(5));
}

void TestNoFramesPrintsZeros() {
  const FrameStats stats;
  CHECK(stats.Text() ==
        "partial 0 0.0 0.0 0.0\nfull 0 0.0 0.0 0.0\nworker-partial 0 0.0 0.0 "
        "0.0\nworker-full 0 0.0 0.0 0.0\n");
}

void TestOneFrameIsEveryPercentile() {
  FrameStats stats;
  stats.Record(false, 3.25);
  CHECK(stats.Text() ==
        "partial 1 3.3 3.3 3.3\nfull 0 0.0 0.0 0.0\nworker-partial 0 0.0 0.0 "
        "0.0\nworker-full 0 0.0 0.0 0.0\n");
}

void TestTimesAreRoundedToTenthsOfAMillisecond() {
  FrameStats stats;
  stats.Record(true, 0.04);
  stats.Record(true, 0.05);
  stats.Record(true, 12.349);
  stats.Record(true, -1);
  // 0.0, 0.1, 12.3, 0.0: sorted 0.0 0.0 0.1 12.3.
  CHECK(stats.Text() ==
        "partial 0 0.0 0.0 0.0\nfull 4 0.0 12.3 12.3\nworker-partial 0 0.0 0.0 "
        "0.0\nworker-full 0 0.0 0.0 0.0\n");
}

void TestPercentilesAreTheNearestRank() {
  FrameStats stats;
  for (int i = 1; i <= 20; ++i) {
    stats.Record(false, i);
  }
  // Of 20 frames of 1 to 20 ms: rank 10 is 10.0 ms, rank 19 is 19.0 ms.
  CHECK(stats.Text() ==
        "partial 20 10.0 19.0 20.0\nfull 0 0.0 0.0 0.0\nworker-partial 0 0.0 "
        "0.0 0.0\nworker-full 0 0.0 0.0 0.0\n");
}

void TestARankRoundsUp() {
  FrameStats stats;
  for (int i = 1; i <= 3; ++i) {
    stats.Record(false, i);
  }
  // Rank ceil(0.5 * 3) = 2, and ceil(0.95 * 3) = 3.
  CHECK(stats.Text() ==
        "partial 3 2.0 3.0 3.0\nfull 0 0.0 0.0 0.0\nworker-partial 0 0.0 0.0 "
        "0.0\nworker-full 0 0.0 0.0 0.0\n");
}

void TestTheKindsAreCountedApart() {
  FrameStats stats;
  stats.Record(false, 1);
  stats.Record(false, 2);
  stats.Record(true, 50);
  CHECK(stats.Text() ==
        "partial 2 1.0 2.0 2.0\nfull 1 50.0 50.0 50.0\nworker-partial 0 0.0 "
        "0.0 0.0\nworker-full 0 0.0 0.0 0.0\n");
}

void TestManyFramesOfOneTimeAreKeptAsOneCount() {
  FrameStats stats;
  for (int i = 0; i < 1000; ++i) {
    stats.Record(false, 2);
  }
  stats.Record(false, 9);
  CHECK(stats.Text() ==
        "partial 1001 2.0 2.0 9.0\nfull 0 0.0 0.0 0.0\nworker-partial 0 0.0 "
        "0.0 0.0\nworker-full 0 0.0 0.0 0.0\n");
}

void TestNothingIsWrittenBeforeAFrame() {
  const FrameStats stats;
  CHECK(!stats.NextWrite(100));
}

void TestTheFirstFrameIsWrittenAtOnce() {
  FrameStats stats;
  stats.Record(false, 1);
  CHECK(stats.NextWrite(100) == 100);
}

void TestAWriteIsNotRepeatedUntilAnotherFrame() {
  FrameStats stats;
  stats.Record(false, 1);
  stats.Attempted(100, true);
  CHECK(!stats.NextWrite(100));
  CHECK(!stats.NextWrite(5000));
}

void TestAFrameAfterAWriteWaitsOneSecondFromIt() {
  FrameStats stats;
  stats.Record(false, 1);
  stats.Attempted(100, true);
  stats.Record(false, 1);
  CHECK(stats.NextWrite(150) == 1100);
  CHECK(stats.NextWrite(1100) == 1100);
  CHECK(stats.NextWrite(2500) == 2500);
}

void TestAFailedWriteIsRetriedOneSecondLater() {
  FrameStats stats;
  stats.Record(false, 1);
  stats.Attempted(100, false);
  CHECK(stats.NextWrite(100) == 1100);
  CHECK(stats.NextWrite(600) == 1100);
  stats.Attempted(1100, false);
  CHECK(stats.NextWrite(1100) == 2100);
  stats.Attempted(2100, true);
  CHECK(!stats.NextWrite(2100));
}

void TestAFrameDuringAFailureIsWrittenWithTheRetry() {
  FrameStats stats;
  stats.Record(false, 1);
  stats.Attempted(100, false);
  stats.Record(true, 30);
  CHECK(stats.NextWrite(300) == 1100);
  stats.Attempted(1100, true);
  CHECK(!stats.NextWrite(1100));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAWorkersFramesAreCountedByTheirDrawTimeInMicroseconds();
  TestADrawTimeIsRoundedToTenthsAndKeptInItsRange();
  TestAWorkersFrameWaitsToBeWritten();
  TestNoFramesPrintsZeros();
  TestOneFrameIsEveryPercentile();
  TestTimesAreRoundedToTenthsOfAMillisecond();
  TestPercentilesAreTheNearestRank();
  TestARankRoundsUp();
  TestTheKindsAreCountedApart();
  TestManyFramesOfOneTimeAreKeptAsOneCount();
  TestNothingIsWrittenBeforeAFrame();
  TestTheFirstFrameIsWrittenAtOnce();
  TestAWriteIsNotRepeatedUntilAnotherFrame();
  TestAFrameAfterAWriteWaitsOneSecondFromIt();
  TestAFailedWriteIsRetriedOneSecondLater();
  TestAFrameDuringAFailureIsWrittenWithTheRetry();
  return check_status();
}
