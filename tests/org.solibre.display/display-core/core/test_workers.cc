// Covers: scene-workers R35, R37, R44, R45; seat-helper-split R20
//
// What the core keeps of a worker: every row of Limits and R24's rules for
// its messages, its buffers and the lease each holds, and its sync clock.
#include "core/workers.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "../pixel_leases.h"
#include "core/pixels.h"
#include "protocol/worker.h"

// The sizes, ids and times are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::PixelLease;
using solibre::display::SyncClock;
using solibre::display::WorkerState;
using solibre::display::WorkerTable;
using solibre::display::testing::CountedLease;
using solibre::testing::Expect;
namespace worker = solibre::display::protocol::worker;

worker::FromWorker Window(std::uint32_t id, int width = 100, int height = 80) {
  return worker::Window{id, "t", width, height};
}

worker::Buffer MakeBuffer(std::uint32_t window, std::uint32_t id,
                          std::uint32_t width = 100, std::uint32_t height = 80,
                          std::uint32_t stride = 400) {
  worker::Buffer buffer;
  buffer.window = window;
  buffer.buffer = id;
  buffer.width = width;
  buffer.height = height;
  buffer.stride = stride;
  return buffer;
}

worker::Frame MakeFrame(std::uint32_t window, std::uint32_t buffer) {
  return worker::Frame{window, buffer, {worker::Rect{0, 0, 10, 10}}};
}

// A worker at scale 1 with window 1 open.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain record of the test's own state.
struct Rig {
  WorkerState state{1, 1, 1.0};
  int alive = 0;

  Rig() { Open(1); }
  void Open(std::uint32_t id) {
    state.OnWindow(std::get<worker::Window>(Window(id)));
  }
  void Add(std::uint32_t window, std::uint32_t id) {
    state.OnBuffer(MakeBuffer(window, id),
                   std::make_unique<CountedLease>(&alive));
  }
  [[nodiscard]] bool Ok(const worker::FromWorker &message) const {
    return !state.Check(message).has_value();
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestAWindowOfAnIdInUseOrOverTheLimitsIsRefused() {
  const Rig rig;
  Expect(rig.Ok(Window(2)));
  Expect(!rig.Ok(Window(1)));
  Expect(rig.Ok(Window(2, 4096, 4096)));
  // The decoder keeps units to 4096, so the pixels limit is reached at scale 3.
  const WorkerState big(2, 1, 3.0);
  Expect(big.Check(Window(1, 2800, 100)).has_value());
  Expect(big.Check(Window(1, 100, 2800)).has_value());
  Expect(!big.Check(Window(1, 2730, 2730)).has_value());
}

void TestAWindowMayBeExactlyTheMostDevicePixelsAcross() {
  const WorkerState two(2, 1, 2.0);
  Expect(!two.Check(Window(1, 4096, 100)).has_value());
  Expect(!two.Check(Window(1, 100, 4096)).has_value());
  Expect(two.Check(Window(1, 4097, 100)).has_value());
  Expect(two.Check(Window(1, 100, 4097)).has_value());
  // 5461 * 1.5 = 8191.5 rounds up to 8192, and 5462 * 1.5 is 8193.
  const WorkerState half(3, 1, 1.5);
  Expect(!half.Check(Window(1, 5461, 100)).has_value());
  Expect(half.Check(Window(1, 5462, 100)).has_value());
}

void TestTheWindowsOfAWorkerMayHaveSixtyFourMiDevicePixelsInAll() {
  WorkerState state(1, 1, 1.0);
  for (std::uint32_t id = 1; id <= 4; ++id) {
    Expect(!state.Check(Window(id, 4096, 4096)).has_value());
    state.OnWindow(std::get<worker::Window>(Window(id, 4096, 4096)));
  }
  const auto over = state.Check(Window(5, 64, 64));
  Expect(over.has_value());
  Expect(over == "windows are more than 64 Mi device pixels in all");
  // A window the core removed has no buffers, so it counts no more.
  Expect(state.RemoveWindow(4).empty());
  Expect(!state.Check(Window(5, 4096, 4096)).has_value());
  // At scale 2 the same units are four times the pixels.
  WorkerState at_two(2, 1, 2.0);
  Expect(!at_two.Check(Window(1, 4096, 4096)).has_value());
  at_two.OnWindow(std::get<worker::Window>(Window(1, 4096, 4096)));
  Expect(at_two.Check(Window(2, 64, 64)).has_value());
}

void TestAWorkerMayHoldEightWindows() {
  Rig rig;
  for (std::uint32_t id = 2; id <= 8; ++id) {
    Expect(rig.Ok(Window(id)));
    rig.Open(id);
  }
  Expect(rig.state.WindowCount() == 8);
  Expect(!rig.Ok(Window(9)));
  // A gone window frees its place and id.
  rig.state.OnWindowGone(3);
  Expect(rig.Ok(Window(9)));
  Expect(rig.Ok(Window(3)));
}

void TestAWindowGoneIsForAWindowOpen() {
  Rig rig;
  Expect(rig.Ok(worker::WindowGone{1}));
  Expect(!rig.Ok(worker::WindowGone{2}));
  rig.state.OnWindowGone(1);
  Expect(!rig.Ok(worker::WindowGone{1}));
  Expect(!rig.state.HasWindow(1));
}

void TestABufferMustBeForAnOpenWindowAtItsSizeAndStride() {
  const Rig rig;
  Expect(rig.Ok(MakeBuffer(1, 1)));
  Expect(!rig.Ok(MakeBuffer(2, 1)));
  Expect(!rig.Ok(MakeBuffer(1, 1, 101)));
  Expect(!rig.Ok(MakeBuffer(1, 1, 100, 81)));
  Expect(!rig.Ok(MakeBuffer(1, 1, 100, 80, 396)));
  Expect(rig.Ok(MakeBuffer(1, 1, 100, 80, 656)));
  Expect(!rig.Ok(MakeBuffer(1, 1, 100, 80, 660)));
  Expect(!rig.Ok(MakeBuffer(1, 1, 100, 80, 402)));
  Expect(rig.Ok(MakeBuffer(1, 1, 100, 80, 404)));
}

void TestABufferIsInDevicePixelsAtTheScale() {
  WorkerState state(1, 1, 1.5);
  state.OnWindow(std::get<worker::Window>(Window(1, 101, 81)));
  // 101 * 1.5 = 151.5 rounds up to 152, and 81 * 1.5 = 121.5 to 122.
  Expect(!state.Check(MakeBuffer(1, 1, 152, 122, 608)).has_value());
  Expect(state.Check(MakeBuffer(1, 1, 151, 122, 604)).has_value());
}

void TestABufferIdInUseOrAThirdBufferIsRefused() {
  Rig rig;
  rig.Open(2);
  rig.Add(1, 1);
  Expect(!rig.Ok(MakeBuffer(2, 1)));
  rig.Add(1, 2);
  Expect(!rig.Ok(MakeBuffer(1, 3)));
  Expect(rig.Ok(MakeBuffer(2, 3)));
  Expect(rig.state.BufferCount() == 2);
}

void TestAFrameNamesAFreeBufferOfItsOwnWindow() {
  Rig rig;
  rig.Open(2);
  Expect(!rig.Ok(MakeFrame(3, 1)));
  Expect(!rig.Ok(MakeFrame(1, 1)));
  rig.Add(1, 1);
  rig.Add(2, 2);
  Expect(rig.Ok(MakeFrame(1, 1)));
  Expect(!rig.Ok(MakeFrame(1, 2)));
  Expect(rig.state.OnFrame(MakeFrame(1, 1)) == std::nullopt);
  // The core holds it until it is released.
  Expect(!rig.Ok(MakeFrame(1, 1)));
}

void TestAFrameForAWindowNotOpenSaysSo() {
  const Rig rig;
  const auto problem = rig.state.Check(MakeFrame(3, 1));
  Expect(problem.value_or("").find("window 3, which is not open") !=
         std::string::npos);
}

void TestALaterFrameReleasesAnEarlierOneNotYetShown() {
  Rig rig;
  rig.Add(1, 1);
  rig.Add(1, 2);
  Expect(rig.state.OnFrame(MakeFrame(1, 1)) == std::nullopt);
  Expect(rig.state.HasPending(1));
  const auto replaced = rig.state.OnFrame(MakeFrame(1, 2));
  Expect(replaced == 1);
  // The first is free again, and still has its lease.
  Expect(rig.Ok(MakeFrame(1, 1)));
  Expect(rig.alive == 2);
}

void TestAPendingLeaseMovesToTheWindowAndComesBackWhenReleased() {
  Rig rig;
  rig.Add(1, 1);
  Expect(!rig.state.TakePending(1).has_value());
  Expect(rig.state.OnFrame(MakeFrame(1, 1)) == std::nullopt);
  auto shown = rig.state.TakePending(1);
  Expect(shown.has_value());
  if (!shown) {
    return;
  }
  Expect(!rig.state.HasPending(1));
  Expect(shown->buffer == 1 && shown->lease != nullptr);
  // The window's lease is the only one now; the buffer is still held.
  Expect(!rig.Ok(MakeFrame(1, 1)));
  rig.state.Returned(1, std::move(shown->lease));
  Expect(rig.Ok(MakeFrame(1, 1)));
  Expect(rig.alive == 1);
  rig.state.Returned(77, nullptr);
}

void TestAGoneWindowClosesItsBuffersAndLeases() {
  Rig rig;
  rig.Add(1, 1);
  rig.Add(1, 2);
  Expect(rig.state.OnFrame(MakeFrame(1, 1)) == std::nullopt);
  rig.state.OnWindowGone(1);
  Expect(rig.alive == 0);
  Expect(rig.state.BufferCount() == 0);
  Expect(!rig.state.HasPending(1));
}

void TestAWindowTheCoreRemovedIgnoresItsBuffersAndFramesButNotItsGone() {
  Rig rig;
  rig.Add(1, 1);
  Expect(!rig.state.Ignores(MakeBuffer(1, 2)));
  Expect(rig.state.RemoveWindow(1).empty());
  Expect(rig.alive == 0);
  Expect(rig.state.Ignores(MakeBuffer(1, 2)));
  Expect(rig.state.Ignores(MakeFrame(1, 1)));
  Expect(!rig.state.Ignores(worker::WindowGone{1}));
  Expect(!rig.state.Ignores(MakeBuffer(2, 2)));
  Expect(!rig.state.HasWindow(1));
  Expect(rig.Ok(worker::WindowGone{1}));
  // Its id is kept until then, and counts as one of the eight.
  Expect(!rig.Ok(Window(1)));
  Expect(rig.state.WindowCount() == 1);
  rig.state.OnWindowGone(1);
  Expect(rig.Ok(Window(1)));
  Expect(rig.state.RemoveWindow(5).empty());
}

// Covers: toolkit-demo Limits, R50: a `cursor` names one of the worker's
// windows that has had `window` and is not gone, and one the core removed is
// ignored.
void TestACursorNamesAWindowThatIsOpen() {
  Rig rig;
  const worker::Cursor cursor{1, worker::CursorShape::kText};
  Expect(rig.Ok(cursor));
  Expect(!rig.Ok(worker::Cursor{2, worker::CursorShape::kText}));
  Expect(!rig.state.Ignores(cursor));
  Expect(rig.state.RemoveWindow(1).empty());
  Expect(rig.state.Ignores(cursor));
  Expect(rig.Ok(cursor));
  rig.state.OnWindowGone(1);
  Expect(!rig.Ok(cursor));
}

void TestRemovingAWindowGivesTheBuffersTheCoreHeld() {
  Rig rig;
  rig.Open(2);
  rig.Add(1, 1);
  rig.Add(1, 2);
  rig.Add(2, 3);
  rig.Add(2, 4);
  // 1 is pending and 3 shown; 2 and 4 are free.
  Expect(rig.state.OnFrame(MakeFrame(1, 1)) == std::nullopt);
  Expect(rig.state.OnFrame(MakeFrame(2, 3)) == std::nullopt);
  Expect(rig.state.TakePending(2).has_value());
  const std::vector<std::uint32_t> held = rig.state.RemoveWindow(1);
  Expect(held == std::vector<std::uint32_t>{1});
  Expect(rig.state.RemoveWindow(2) == std::vector<std::uint32_t>{3});
}

void TestAWorkersProcessFactsAreKept() {
  WorkerState state(1, 1, 1.0);
  Expect(state.Pid() == 0);
  Expect(!state.Agreed() && !state.AppGone() && !state.Unresponsive());
  Expect(state.Killing() == solibre::display::Kill::kNone);
  state.SetPid(42);
  state.MarkAgreed();
  state.MarkAppGone();
  state.SetUnresponsive(true);
  state.MarkKill(solibre::display::Kill::kCrash);
  Expect(state.Pid() == 42);
  Expect(state.Agreed() && state.AppGone() && state.Unresponsive());
  Expect(state.Killing() == solibre::display::Kill::kCrash);
  state.SetUnresponsive(false);
  Expect(!state.Unresponsive());
  // Covers: toolkit-demo R48: the app's not-responding flag is its own.
  Expect(!state.NotResponding());
  state.SetNotResponding(true);
  state.SetUnresponsive(true);
  state.SetUnresponsive(false);
  Expect(state.NotResponding());
  state.SetNotResponding(false);
  state.SetUnresponsive(true);
  Expect(!state.NotResponding());
  WorkerTable table;
  table.Add(1, 1.0).SetPid(7);
  table.Add(1, 1.0).SetPid(8);
  Expect(table.FindByPid(8) == table.Find(2));
  Expect(table.FindByPid(9) == nullptr);
  Expect(table.All().size() == 2);
}

void TestASyncedMustAnswerTheOutstandingSync() {
  Rig rig;
  Expect(!rig.Ok(worker::Synced{1}));
  Expect(rig.state.Clock().AfterSend(0) == 1);
  Expect(rig.Ok(worker::Synced{1}));
  Expect(!rig.Ok(worker::Synced{2}));
  Expect(rig.Ok(worker::Hello{2, 2}));
  Expect(rig.Ok(worker::AppGone{}));
}

void TestTheFirstMessageSendsASyncAndLaterOnesWaitForItsAnswer() {
  SyncClock clock;
  Expect(!clock.Deadline().has_value());
  Expect(clock.AfterSend(100) == 1);
  Expect(clock.Deadline() == 1100);
  Expect(clock.Outstanding() == 1);
  // Nothing more goes out while it is outstanding, and the deadline stays.
  Expect(!clock.AfterSend(500).has_value());
  Expect(!clock.AfterSend(600).has_value());
  Expect(clock.Deadline() == 1100);
  // The answer sends the next at once, as messages were sent since.
  Expect(clock.Synced(1, 700) == 2);
  Expect(clock.Deadline() == 1700);
}

void TestAnAnswerWithNothingSentSinceSendsNoSync() {
  SyncClock clock;
  Expect(clock.AfterSend(0) == 1);
  Expect(!clock.Synced(1, 50).has_value());
  Expect(!clock.Outstanding().has_value());
  Expect(!clock.Deadline().has_value());
  Expect(clock.AfterSend(60) == 2);
}

void TestAnAnswerSendsASyncOnlyForMessagesSentSinceTheLastOne() {
  SyncClock clock;
  Expect(clock.AfterSend(0) == 1);
  Expect(!clock.AfterSend(1).has_value());
  Expect(clock.Synced(1, 10) == 2);
  // Nothing was sent while the second was outstanding.
  Expect(!clock.Synced(2, 20).has_value());
  Expect(!clock.Outstanding().has_value());
}

void TestASyncedThatIsNotTheOutstandingOneChangesNothing() {
  SyncClock clock;
  Expect(!clock.Synced(1, 0).has_value());
  Expect(clock.AfterSend(0) == 1);
  Expect(!clock.AfterSend(1).has_value());
  Expect(!clock.Synced(7, 5).has_value());
  Expect(clock.Outstanding() == 1);
}

void TestTheTableGivesEachWorkerItsOwnId() {
  WorkerTable table;
  const WorkerState &first = table.Add(1, 1.0);
  WorkerState &second = table.Add(2, 2.0);
  Expect(first.Id() == 1 && second.Id() == 2);
  Expect(first.App() == 1 && second.App() == 2);
  Expect(table.Size() == 2);
  Expect(table.Find(2) == &second);
  table.Remove(1);
  Expect(table.Find(1) == nullptr);
  Expect(table.Size() == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

void TestAWorkerHasHeldAWindowOnceItOpenedOneAndStillAfterItIsGone() {
  WorkerState fresh(1, 1, 1.0);
  CHECK(!fresh.HeldWindow());
  fresh.OnWindow(std::get<worker::Window>(Window(1)));
  CHECK(fresh.HeldWindow());
  fresh.OnWindowGone(1);
  CHECK(fresh.WindowCount() == 0);
  CHECK(fresh.HeldWindow());
}

int main() {
  TestACursorNamesAWindowThatIsOpen();
  TestAWorkerHasHeldAWindowOnceItOpenedOneAndStillAfterItIsGone();
  TestRemovingAWindowGivesTheBuffersTheCoreHeld();
  TestAWorkersProcessFactsAreKept();
  TestAWindowOfAnIdInUseOrOverTheLimitsIsRefused();
  TestAWindowMayBeExactlyTheMostDevicePixelsAcross();
  TestTheWindowsOfAWorkerMayHaveSixtyFourMiDevicePixelsInAll();
  TestAWorkerMayHoldEightWindows();
  TestAWindowGoneIsForAWindowOpen();
  TestABufferMustBeForAnOpenWindowAtItsSizeAndStride();
  TestABufferIsInDevicePixelsAtTheScale();
  TestABufferIdInUseOrAThirdBufferIsRefused();
  TestAFrameNamesAFreeBufferOfItsOwnWindow();
  TestAFrameForAWindowNotOpenSaysSo();
  TestALaterFrameReleasesAnEarlierOneNotYetShown();
  TestAPendingLeaseMovesToTheWindowAndComesBackWhenReleased();
  TestAGoneWindowClosesItsBuffersAndLeases();
  TestAWindowTheCoreRemovedIgnoresItsBuffersAndFramesButNotItsGone();
  TestASyncedMustAnswerTheOutstandingSync();
  TestTheFirstMessageSendsASyncAndLaterOnesWaitForItsAnswer();
  TestAnAnswerWithNothingSentSinceSendsNoSync();
  TestAnAnswerSendsASyncOnlyForMessagesSentSinceTheLastOne();
  TestASyncedThatIsNotTheOutstandingOneChangesNothing();
  TestTheTableGivesEachWorkerItsOwnId();
  return check_status();
}
