// Covers: display-core R29, R30
//
// When the loop draws and writes: never into the buffer on screen, never
// while a flip is pending, in turn into the two buffers, and not at all while
// nothing changed.
#include "core/frame_pump.h"

#include <cstddef>
#include <optional>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../drawing/fixtures.h"
#include "core/frame_stats.h"
#include "core/input_events.h"
#include "core/scene.h"
#include "core/session.h"
#include "core/windows.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Frame;
using solibre::display::FramePump;
using solibre::display::FrameSource;
using solibre::display::FrameStats;
using solibre::display::PointerMotion;
using solibre::display::PumpStep;
using solibre::display::ScreenGeometry;
using solibre::display::Session;
using solibre::display::WindowStack;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::SampleTheme;

// What the pump pumps: a session with no windows, a time handler that notes
// the time it was given and may damage the screen, and a deadline to set.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
class SessionSource final : public FrameSource {
 public:
  explicit SessionSource(Session &session) : session_(&session) {}

  [[nodiscard]] bool WantsFrame() const override {
    return session_->WantsFrame();
  }
  Frame BuildFrame(std::size_t buffer) override {
    return session_->BuildFrame(buffer, stack_);
  }
  void FrameShown(std::size_t buffer) override { session_->FrameShown(buffer); }
  void OnTime(FrameStats::Millis now) override {
    times.push_back(now);
    if (move_on_time) {
      session_->MovePointer(PointerMotion{.dx = 5, .dy = 5});
    }
  }
  [[nodiscard]] std::optional<FrameStats::Millis> NextDeadline()
      const override {
    return deadline;
  }

  std::vector<FrameStats::Millis> times;
  bool move_on_time = false;
  std::optional<FrameStats::Millis> deadline;

 private:
  Session *session_;
  WindowStack stack_{1280, 800};
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// A session, its stats and the pump over them.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
class Fixture {
 public:
  Fixture()
      : session(ScreenGeometry{.width = 1280, .height = 800, .scale = 1},
                SampleTheme(), shaper) {}

  // Does what the loop does with a step that says to draw: builds the frame,
  // and tells the pump it was presented.
  PumpStep Present(const PumpStep &step, double milliseconds, bool full,
                   FrameStats::Millis now) {
    CHECK(step.draw.has_value());
    const std::size_t buffer = step.draw.value_or(0);
    const auto frame = source.BuildFrame(buffer);
    CHECK(!frame.list.empty());
    return pump.AfterPresent(buffer, full, milliseconds, now);
  }

  FakeShaper shaper{1};
  Session session;
  SessionSource source{session};
  FrameStats stats;
  FramePump pump{source, stats};
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestTheFirstFrameGoesToBufferOne() {
  const Fixture f;
  const PumpStep step = f.pump.AfterInput(0);
  CHECK(step.draw == 1);
  CHECK(!step.write_stats);
  CHECK(!step.timer);
}

void TestNothingIsDrawnWhileNothingChanged() {
  Fixture f;
  const PumpStep first = f.pump.AfterInput(0);
  f.Present(first, 2.0, true, 10);
  CHECK(!f.pump.AfterFlip(20).draw);
  CHECK(!f.pump.AfterInput(0).draw);
  CHECK(!f.pump.AfterTimer(30).draw);
}

void TestNothingIsDrawnWhileAFlipIsPending() {
  Fixture f;
  f.Present(f.pump.AfterInput(0), 2.0, true, 10);
  f.session.MovePointer(PointerMotion{.dx = 5, .dy = 5});
  CHECK(f.session.WantsFrame());
  CHECK(!f.pump.AfterInput(0).draw);
  CHECK(!f.pump.AfterTimer(500).draw);
}

void TestTheFlipEventReleasesTheWaitingFrameIntoTheOtherBuffer() {
  Fixture f;
  f.Present(f.pump.AfterInput(0), 2.0, true, 10);
  f.session.MovePointer(PointerMotion{.dx = 5, .dy = 5});
  f.session.MovePointer(PointerMotion{.dx = 5, .dy = 5});
  CHECK(!f.pump.AfterInput(0).draw);
  const PumpStep step = f.pump.AfterFlip(20);
  CHECK(step.draw == 0);
}

void TestTheBuffersAlternate() {
  Fixture f;
  std::size_t expected = 1;
  for (int i = 0; i < 6; ++i) {
    f.session.MovePointer(PointerMotion{.dx = 5, .dy = 5});
    const PumpStep step = i == 0 ? f.pump.AfterInput(0) : f.pump.AfterFlip(i);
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
  f.Present(f.pump.AfterInput(0), 2.0, true, 10);
  const PumpStep step = f.pump.AfterFlip(20);
  CHECK(!step.draw);
  // The first write is due at the first present's time.
  CHECK(step.timer == 20);
}

void TestPresentingRecordsTheFrameAndArmsTheWrite() {
  Fixture f;
  const PumpStep presented = f.Present(f.pump.AfterInput(0), 12.34, true, 100);
  CHECK(!presented.draw);
  CHECK(!presented.write_stats);
  CHECK(presented.timer == 100);
  CHECK(f.stats.Text() ==
        "partial 0 0.0 0.0 0.0\nfull 1 12.3 12.3 12.3\nworker-partial 0 0.0 "
        "0.0 0.0\nworker-full 0 0.0 0.0 0.0\n");
}

void TestTheTimerWritesWhenTheWriteIsDue() {
  Fixture f;
  f.Present(f.pump.AfterInput(0), 2.0, false, 100);
  const PumpStep due = f.pump.AfterTimer(100);
  CHECK(due.write_stats);
  CHECK(!due.draw);
  f.stats.Attempted(100, true);
  CHECK(!f.pump.AfterTimer(1100).write_stats);
  CHECK(!f.pump.AfterTimer(1100).timer);
}

void TestATimerBeforeTheWriteIsDueArmsItAgain() {
  Fixture f;
  f.Present(f.pump.AfterInput(0), 2.0, false, 100);
  f.stats.Attempted(100, true);
  f.session.MovePointer(PointerMotion{.dx = 5, .dy = 5});
  CHECK(f.pump.AfterFlip(150).draw == 0);
  f.Present(f.pump.AfterInput(0), 2.0, false, 150);
  const PumpStep early = f.pump.AfterTimer(500);
  CHECK(!early.write_stats);
  CHECK(early.timer == 1100);
  CHECK(f.pump.AfterTimer(1100).write_stats);
}

void TestAFailedWriteIsRetriedOneSecondLater() {
  Fixture f;
  f.Present(f.pump.AfterInput(0), 2.0, false, 100);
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
  f.Present(f.pump.AfterInput(0), 2.0, false, 100);
  f.stats.Attempted(100, true);
  const PumpStep flip = f.pump.AfterFlip(110);
  CHECK(!flip.draw);
  CHECK(!flip.write_stats);
  CHECK(!flip.timer);
  CHECK(!f.pump.AfterInput(0).draw);
  CHECK(!f.pump.AfterTimer(5000).write_stats);
  CHECK(!f.pump.AfterTimer(5000).timer);
}

void TestADamagedRectangleIsDrawnLikeAnyChange() {
  Fixture f;
  f.Present(f.pump.AfterInput(0), 2.0, false, 100);
  CHECK(!f.pump.AfterFlip(110).draw);
  f.session.Damage({.x = 10, .y = 10, .width = 20, .height = 20});
  CHECK(f.pump.AfterInput(0).draw == 0);
}

void TestTheTimerGivesTheTimeToTheSourceFirstAndDrawsWhatItDamaged() {
  Fixture f;
  f.Present(f.pump.AfterInput(0), 2.0, false, 100);
  f.stats.Attempted(100, true);
  CHECK(!f.pump.AfterFlip(110).draw);
  f.source.move_on_time = true;
  const PumpStep step = f.pump.AfterTimer(500);
  CHECK(f.source.times == std::vector<FrameStats::Millis>{500});
  CHECK(step.draw == 0);
}

void TestAWriteDueAndADrawWantedAreOneStep() {
  Fixture f;
  f.Present(f.pump.AfterInput(0), 2.0, false, 100);
  CHECK(!f.pump.AfterFlip(110).draw);
  f.source.move_on_time = true;
  const PumpStep step = f.pump.AfterTimer(200);
  CHECK(step.write_stats);
  CHECK(step.draw == 0);
}

void TestTheDrawIsHeldWhileAFlipIsPendingAfterTheTimer() {
  Fixture f;
  f.Present(f.pump.AfterInput(0), 2.0, false, 100);
  f.stats.Attempted(100, true);
  f.source.move_on_time = true;
  CHECK(!f.pump.AfterTimer(500).draw);
  CHECK(f.source.times.size() == 1);
  CHECK(f.pump.AfterFlip(510).draw == 0);
}

void TestTheOneTimerIsTheEarlierOfTheSourcesDeadlineAndTheWrite() {
  Fixture f;
  f.source.deadline = 700;
  const PumpStep presented = f.Present(f.pump.AfterInput(0), 2.0, false, 100);
  CHECK(presented.timer == 100);
  f.stats.Attempted(100, true);
  CHECK(f.pump.AfterFlip(110).timer == 700);
  f.source.deadline = 5000;
  CHECK(f.pump.AfterInput(120).timer == 5000);
  f.stats.Record(false, 1.0);
  CHECK(f.pump.AfterInput(130).timer == 1100);
  f.source.deadline = std::nullopt;
  CHECK(f.pump.AfterInput(130).timer == 1100);
}

void TestTheSourcesDeadlineArmsTheTimerAfterEveryStep() {
  Fixture f;
  f.source.deadline = 900;
  CHECK(f.pump.AfterInput(0).timer == 900);
  CHECK(f.pump.AfterTimer(10).timer == 900);
  f.Present(f.pump.AfterInput(0), 2.0, false, 100);
  f.stats.Attempted(100, true);
  CHECK(f.pump.AfterFlip(110).timer == 900);
}

void TestAfterAWriteTheTimerIsTheNextOne() {
  Fixture f;
  f.Present(f.pump.AfterInput(0), 2.0, false, 100);
  CHECK(f.pump.AfterTimer(100).write_stats);
  f.stats.Attempted(100, true);
  f.source.deadline = 450;
  const PumpStep after = f.pump.AfterWrite(100);
  CHECK(!after.draw);
  CHECK(!after.write_stats);
  CHECK(after.timer == 450);
  f.source.deadline = std::nullopt;
  CHECK(!f.pump.AfterWrite(100).timer);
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
  TestADamagedRectangleIsDrawnLikeAnyChange();
  TestTheTimerGivesTheTimeToTheSourceFirstAndDrawsWhatItDamaged();
  TestAWriteDueAndADrawWantedAreOneStep();
  TestTheDrawIsHeldWhileAFlipIsPendingAfterTheTimer();
  TestTheOneTimerIsTheEarlierOfTheSourcesDeadlineAndTheWrite();
  TestTheSourcesDeadlineArmsTheTimerAfterEveryStep();
  TestAfterAWriteTheTimerIsTheNextOne();
  return check_status();
}
