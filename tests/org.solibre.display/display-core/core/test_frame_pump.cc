// Covers: display-core R29, R30
//
// When the loop draws and writes: never into the buffer on screen, never
// while a flip is pending, in turn into the two buffers, and not at all while
// nothing changed.
#include "core/frame_pump.h"

#include <cstddef>
#include <optional>

#include "../../../support/check.h"
#include "../../drawing/fixtures.h"
#include "core/frame_stats.h"
#include "core/input_events.h"
#include "core/scene.h"
#include "core/session.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::FramePump;
using solibre::display::FrameStats;
using solibre::display::KeyPress;
using solibre::display::PointerMotion;
using solibre::display::PumpStep;
using solibre::display::ScreenGeometry;
using solibre::display::Session;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::SampleTheme;

// A session, its stats and the pump over them.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
class Fixture {
 public:
  Fixture() : session(ScreenGeometry{1280, 800, 1}, SampleTheme(), shaper) {}

  // Does what the loop does with a step that says to draw: builds the frame,
  // and tells the pump it was presented.
  PumpStep Present(const PumpStep &step, double milliseconds, bool full,
                   FrameStats::Millis now) {
    CHECK(step.draw.has_value());
    const std::size_t buffer = step.draw.value_or(0);
    const auto frame = session.BuildFrame(buffer);
    CHECK(!frame.list.empty());
    return pump.AfterPresent(buffer, full, milliseconds, now);
  }

  FakeShaper shaper{1};
  Session session;
  FrameStats stats;
  FramePump pump{session, stats};
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestTheFirstFrameGoesToBufferOne() {
  const Fixture f;
  const PumpStep step = f.pump.AfterInput();
  CHECK(step.draw == 1);
  CHECK(!step.write_stats);
  CHECK(!step.timer);
}

void TestNothingIsDrawnWhileNothingChanged() {
  Fixture f;
  const PumpStep first = f.pump.AfterInput();
  f.Present(first, 2.0, true, 10);
  CHECK(!f.pump.AfterFlip(20).draw);
  CHECK(!f.pump.AfterInput().draw);
  CHECK(!f.pump.AfterTimer(30).draw);
}

void TestNothingIsDrawnWhileAFlipIsPending() {
  Fixture f;
  f.Present(f.pump.AfterInput(), 2.0, true, 10);
  f.session.Handle(PointerMotion{5, 5});
  CHECK(f.session.WantsFrame());
  CHECK(!f.pump.AfterInput().draw);
  CHECK(!f.pump.AfterTimer(500).draw);
}

void TestTheFlipEventReleasesTheWaitingFrameIntoTheOtherBuffer() {
  Fixture f;
  f.Present(f.pump.AfterInput(), 2.0, true, 10);
  f.session.Handle(PointerMotion{5, 5});
  f.session.Handle(PointerMotion{5, 5});
  CHECK(!f.pump.AfterInput().draw);
  const PumpStep step = f.pump.AfterFlip(20);
  CHECK(step.draw == 0);
}

void TestTheBuffersAlternate() {
  Fixture f;
  std::size_t expected = 1;
  for (int i = 0; i < 6; ++i) {
    f.session.Handle(PointerMotion{5, 5});
    const PumpStep step = i == 0 ? f.pump.AfterInput() : f.pump.AfterFlip(i);
    CHECK(step.draw == expected);
    if (!step.draw) {
      return;
    }
    f.Present(step, 1.0, false, i);
    expected = 1 - expected;
  }
}

void TestAFlipWithNothingWaitingDrawsNothing() {
  Fixture f;
  f.Present(f.pump.AfterInput(), 2.0, true, 10);
  const PumpStep step = f.pump.AfterFlip(20);
  CHECK(!step.draw);
  // The first write is due at the first present's time.
  CHECK(step.timer == 20);
}

void TestPresentingRecordsTheFrameAndArmsTheWrite() {
  Fixture f;
  const PumpStep presented = f.Present(f.pump.AfterInput(), 12.34, true, 100);
  CHECK(!presented.draw);
  CHECK(!presented.write_stats);
  CHECK(presented.timer == 100);
  CHECK(f.stats.Text() == "partial 0 0.0 0.0 0.0\nfull 1 12.3 12.3 12.3\n");
}

void TestTheTimerWritesWhenTheWriteIsDue() {
  Fixture f;
  f.Present(f.pump.AfterInput(), 2.0, false, 100);
  const PumpStep due = f.pump.AfterTimer(100);
  CHECK(due.write_stats);
  CHECK(!due.draw);
  f.stats.Attempted(100, true);
  CHECK(!f.pump.AfterTimer(1100).write_stats);
  CHECK(!f.pump.AfterTimer(1100).timer);
}

void TestATimerBeforeTheWriteIsDueArmsItAgain() {
  Fixture f;
  f.Present(f.pump.AfterInput(), 2.0, false, 100);
  f.stats.Attempted(100, true);
  f.session.Handle(PointerMotion{5, 5});
  CHECK(f.pump.AfterFlip(150).draw == 0);
  f.Present(f.pump.AfterInput(), 2.0, false, 150);
  const PumpStep early = f.pump.AfterTimer(500);
  CHECK(!early.write_stats);
  CHECK(early.timer == 1100);
  CHECK(f.pump.AfterTimer(1100).write_stats);
}

void TestAFailedWriteIsRetriedOneSecondLater() {
  Fixture f;
  f.Present(f.pump.AfterInput(), 2.0, false, 100);
  CHECK(f.pump.AfterTimer(100).write_stats);
  f.stats.Attempted(100, false);
  const PumpStep waiting = f.pump.AfterTimer(150);
  CHECK(!waiting.write_stats);
  CHECK(waiting.timer == 1100);
  CHECK(f.pump.AfterTimer(1100).write_stats);
  f.stats.Attempted(1100, true);
  CHECK(!f.pump.AfterTimer(2100).timer);
}

void TestAfterTheLastWriteTheLoopHasNothingToDo() {
  Fixture f;
  f.Present(f.pump.AfterInput(), 2.0, false, 100);
  f.stats.Attempted(100, true);
  const PumpStep flip = f.pump.AfterFlip(110);
  CHECK(!flip.draw);
  CHECK(!flip.write_stats);
  CHECK(!flip.timer);
  CHECK(!f.pump.AfterInput().draw);
  CHECK(!f.pump.AfterTimer(5000).write_stats);
  CHECK(!f.pump.AfterTimer(5000).timer);
}

void TestATypedKeyIsDrawnLikeAnyChange() {
  Fixture f;
  f.Present(f.pump.AfterInput(), 2.0, false, 100);
  CHECK(!f.pump.AfterFlip(110).draw);
  f.session.Handle(KeyPress{"a", false});
  CHECK(f.pump.AfterInput().draw == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheFirstFrameGoesToBufferOne();
  TestNothingIsDrawnWhileNothingChanged();
  TestNothingIsDrawnWhileAFlipIsPending();
  TestTheFlipEventReleasesTheWaitingFrameIntoTheOtherBuffer();
  TestTheBuffersAlternate();
  TestAFlipWithNothingWaitingDrawsNothing();
  TestPresentingRecordsTheFrameAndArmsTheWrite();
  TestTheTimerWritesWhenTheWriteIsDue();
  TestATimerBeforeTheWriteIsDueArmsItAgain();
  TestAFailedWriteIsRetriedOneSecondLater();
  TestAfterTheLastWriteTheLoopHasNothingToDo();
  TestATypedKeyIsDrawnLikeAnyChange();
  return check_status();
}
