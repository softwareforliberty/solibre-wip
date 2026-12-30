// Covers: scene-workers R35, R37, R44, R45; seat-helper-split R20;
// toolkit-demo R47, Limits; desktop R22, R34, R35, R39; system-settings R7;
// steadier-speed-checks R19
//
// What the core keeps of a worker: every row of Limits and R24's rules for
// its messages, its buffers and the lease each holds, and its sync clock.
#include "core/workers.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../pixel_leases.h"
#include "core/pixels.h"
#include "protocol/worker.h"

// The sizes, ids and times are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::PixelLease;
using solibre::display::SyncClock;
using solibre::display::WindowSize;
using solibre::display::WorkerState;
using solibre::display::WorkerTable;
using solibre::display::testing::CountedLease;
using solibre::testing::Expect;
namespace worker = solibre::display::protocol::worker;

worker::FromWorker Window(std::uint32_t id, int width = 100, int height = 80) {
  return worker::Window{
      .window = id, .title = "t", .width = width, .height = height};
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
  return worker::Frame{
      .window = window,
      .buffer = buffer,
      .damage = {worker::Rect{.x = 0, .y = 0, .width = 10, .height = 10}}};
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

void TestAWorkerMayHold256Windows() {
  Rig rig;
  for (std::uint32_t id = 2; id <= 256; ++id) {
    Expect(rig.Ok(Window(id)));
    rig.Open(id);
  }
  Expect(rig.state.WindowCount() == 256);
  Expect(!rig.Ok(Window(257)));
  // A gone window frees its place and id.
  rig.state.OnWindowGone(3);
  Expect(rig.Ok(Window(257)));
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
  Expect(problem.value_or("").contains("window 3, which is not open"));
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
  const worker::Cursor cursor{.window = 1, .shape = worker::CursorShape::kText};
  Expect(rig.Ok(cursor));
  Expect(!rig.Ok(
      worker::Cursor{.window = 2, .shape = worker::CursorShape::kText}));
  Expect(!rig.state.Ignores(cursor));
  Expect(rig.state.RemoveWindow(1).empty());
  Expect(rig.state.Ignores(cursor));
  Expect(rig.Ok(cursor));
  rig.state.OnWindowGone(1);
  Expect(!rig.Ok(cursor));
}

// Covers: desktop R54: a `window-title` names one of the worker's windows that
// has had `window` and is not gone, and one the core removed is ignored.
void TestAWindowTitleNamesAWindowThatIsOpen() {
  Rig rig;
  const worker::WindowTitle titled{.window = 1, .title = "Documents"};
  Expect(rig.Ok(titled));
  Expect(!rig.Ok(worker::WindowTitle{.window = 2, .title = "Documents"}));
  Expect(!rig.state.Ignores(titled));
  Expect(rig.state.RemoveWindow(1).empty());
  Expect(rig.state.Ignores(titled));
  Expect(rig.Ok(titled));
  rig.state.OnWindowGone(1);
  Expect(!rig.Ok(titled));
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
  Expect(rig.Ok(worker::Hello{.min_version = 12, .max_version = 12}));
  Expect(rig.Ok(worker::AppGone{}));
}

// Covers: steadier-speed-checks R19
void TestASettledAnswersTheOldestSettleAndIsAProblemWithNoneOutstanding() {
  Rig rig;
  Expect(!rig.Ok(worker::Settled{}));
  rig.state.SettleSent();
  Expect(rig.Ok(worker::Settled{}));
  rig.state.SettleSent();
  Expect(!rig.state.OnSettled().empty());
  Expect(rig.Ok(worker::Settled{}));
  Expect(!rig.state.OnSettled().empty());
  Expect(!rig.Ok(worker::Settled{}));
}

// Covers: steadier-speed-checks R19
void TestASettledListsOnlyTheWindowsMadeBeforeTheSettleItAnswers() {
  Rig rig;
  rig.state.SettleSent();
  rig.Open(2);
  rig.state.SettleSent();
  Expect(rig.state.OnSettled() == std::vector<std::uint32_t>{1});
  Expect((rig.state.OnSettled() == std::vector<std::uint32_t>{1, 2}));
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

// Covers: toolkit-demo R47: one `resize` is outstanding to a window, and the
// size wanted is sent once the last is answered.
void TestOneResizeIsOutstandingAndTheNextWaitsForItsAnswer() {
  Rig rig;
  const WindowSize wanted{.width = 150, .height = 90};
  Expect(rig.state.NextResize(1, wanted, 0) == wanted);
  rig.state.ResizeSent(1, wanted, true, 0);
  Expect(!rig.state.NextResize(1, WindowSize{.width = 160, .height = 90}, 1)
              .has_value());
  Expect(rig.Ok(worker::Resized{.window = 1, .width = 150, .height = 90}));
  rig.state.OnResized(worker::Resized{.window = 1, .width = 150, .height = 90});
  Expect(rig.state.NextResize(1, WindowSize{.width = 160, .height = 90}, 2) ==
         WindowSize({.width = 160, .height = 90}));
  // The window's size is the one last sent: nothing to send at it.
  Expect(!rig.state.NextResize(1, WindowSize{.width = 150, .height = 90}, 2)
              .has_value());
}

// Covers: toolkit-demo R47: a `resize` the connection refused is not
// outstanding, and the newest size is due 16 ms after the refusal and not
// before.
void TestARefusedResizeIsDueSixteenMillisecondsAfterTheRefusal() {
  Rig rig;
  rig.state.ResizeSent(1, WindowSize{.width = 150, .height = 90}, false, 100);
  Expect(rig.state.ResizeDeadline() == 116);
  Expect(!rig.state.NextResize(1, WindowSize{.width = 160, .height = 90}, 101)
              .has_value());
  Expect(!rig.state.NextResize(1, WindowSize{.width = 160, .height = 90}, 115)
              .has_value());
  Expect(rig.state.ResizesDue(115).empty());
  Expect(rig.state.ResizesDue(116) == std::vector<std::uint32_t>{1});
  Expect(rig.state.NextResize(1, WindowSize{.width = 160, .height = 90}, 116) ==
         WindowSize({.width = 160, .height = 90}));
  // Refused again, it is due 16 ms after that.
  rig.state.ResizeSent(1, WindowSize{.width = 160, .height = 90}, false, 120);
  Expect(rig.state.ResizeDeadline() == 136);
  // Taken, nothing is due and the resize is outstanding.
  rig.state.ResizeSent(1, WindowSize{.width = 160, .height = 90}, true, 140);
  Expect(!rig.state.ResizeDeadline().has_value());
  Expect(rig.state.ResizesDue(1000).empty());
  Expect(!rig.state.NextResize(1, WindowSize{.width = 170, .height = 90}, 1000)
              .has_value());
}

// Covers: toolkit-demo R47: none is sent when back at the size last sent, and
// the due state clears.
void TestARetryAtTheSizeLastSentSendsNothingAndClearsTheDueState() {
  Rig rig;
  rig.state.ResizeSent(1, WindowSize{.width = 150, .height = 90}, false, 100);
  Expect(rig.state.ResizeDeadline() == 116);
  // The window is at 100 by 80, the size last sent: it was never changed.
  Expect(!rig.state.NextResize(1, WindowSize{.width = 100, .height = 80}, 116)
              .has_value());
  Expect(!rig.state.ResizeDeadline().has_value());
}

void TestNoResizeIsDueForAWindowTheCoreRemovedOrThatIsGone() {
  Rig rig;
  rig.Open(2);
  rig.state.ResizeSent(1, WindowSize{.width = 150, .height = 90}, false, 100);
  rig.state.ResizeSent(2, WindowSize{.width = 150, .height = 90}, false, 200);
  Expect(rig.state.ResizeDeadline() == 116);
  static_cast<void>(rig.state.RemoveWindow(1));
  Expect(rig.state.ResizeDeadline() == 216);
  rig.state.OnWindowGone(2);
  Expect(!rig.state.ResizeDeadline().has_value());
  Expect(!rig.state.NextResize(2, WindowSize{.width = 150, .height = 90}, 300)
              .has_value());
}

// Covers: toolkit-demo Limits: a `resized` only answers the outstanding
// `resize`, at its size.
void TestAResizedMustAnswerTheOutstandingResizeAtItsSize() {
  Rig rig;
  Expect(!rig.Ok(worker::Resized{.window = 1, .width = 150, .height = 90}));
  rig.state.ResizeSent(1, WindowSize{.width = 150, .height = 90}, false, 0);
  Expect(!rig.Ok(worker::Resized{.window = 1, .width = 150, .height = 90}));
  rig.state.ResizeSent(1, WindowSize{.width = 150, .height = 90}, true, 0);
  Expect(!rig.Ok(worker::Resized{.window = 1, .width = 151, .height = 90}));
  Expect(!rig.Ok(worker::Resized{.window = 1, .width = 150, .height = 91}));
  Expect(!rig.Ok(worker::Resized{.window = 2, .width = 150, .height = 90}));
  Expect(rig.Ok(worker::Resized{.window = 1, .width = 150, .height = 90}));
  rig.state.OnResized(worker::Resized{.window = 1, .width = 150, .height = 90});
  Expect(!rig.Ok(worker::Resized{.window = 1, .width = 150, .height = 90}));
}

void TestAResizedForAWindowTheCoreRemovedIsIgnored() {
  Rig rig;
  rig.state.ResizeSent(1, WindowSize{.width = 150, .height = 90}, true, 0);
  static_cast<void>(rig.state.RemoveWindow(1));
  Expect(rig.state.Ignores(
      worker::Resized{.window = 1, .width = 150, .height = 90}));
  Expect(!rig.state.Ignores(
      worker::Resized{.window = 2, .width = 150, .height = 90}));
}

// Covers: toolkit-demo Limits: after `resized` a window's buffers are of its
// new size.
void TestBuffersAfterAResizedAreOfTheNewSize() {
  Rig rig;
  rig.state.ResizeSent(1, WindowSize{.width = 150, .height = 90}, true, 0);
  Expect(rig.Ok(MakeBuffer(1, 3)));
  rig.state.OnResized(worker::Resized{.window = 1, .width = 150, .height = 90});
  Expect(!rig.Ok(MakeBuffer(1, 3)));
  Expect(rig.Ok(MakeBuffer(1, 3, 150, 90, 600)));
}

// Covers: toolkit-demo Limits: the old-size buffers the core still holds do
// not count towards the 2 of the new size.
void TestOldSizeBuffersHeldByTheCoreDoNotCountTowardsTheTwoOfTheNewSize() {
  Rig rig;
  rig.Add(1, 1);
  rig.Add(1, 2);
  // Buffer 1 is shown by the core; buffer 2 is free.
  static_cast<void>(rig.state.OnFrame(MakeFrame(1, 1)));
  const auto shown = rig.state.TakePending(1);
  Expect(shown.has_value());
  rig.state.ResizeSent(1, WindowSize{.width = 150, .height = 90}, true, 0);
  rig.state.OnResized(worker::Resized{.window = 1, .width = 150, .height = 90});
  // The free old-size buffer is gone; the shown one stays for the core.
  Expect(rig.state.BufferCount() == 1);
  Expect(rig.Ok(MakeBuffer(1, 3, 150, 90, 600)));
  rig.state.OnBuffer(MakeBuffer(1, 3, 150, 90, 600),
                     std::make_unique<CountedLease>(&rig.alive));
  Expect(rig.Ok(MakeBuffer(1, 4, 150, 90, 600)));
  rig.state.OnBuffer(MakeBuffer(1, 4, 150, 90, 600),
                     std::make_unique<CountedLease>(&rig.alive));
  Expect(!rig.Ok(MakeBuffer(1, 5, 150, 90, 600)));
  Expect(rig.state.BufferCount() == 3);
  // A frame names a buffer of the new size, not the old one the core holds.
  Expect(rig.Ok(MakeFrame(1, 3)));
  Expect(!rig.Ok(MakeFrame(1, 1)));
}

// Covers: toolkit-demo Limits: the old-size ones are released by the core once
// it shows a frame of the new size, and the core no longer keeps them.
void TestAnOldSizeBufferReturnedByTheCoreIsNoLongerKept() {
  Rig rig;
  rig.Add(1, 1);
  static_cast<void>(rig.state.OnFrame(MakeFrame(1, 1)));
  auto shown = rig.state.TakePending(1);
  Expect(shown.has_value());
  if (!shown) {
    return;
  }
  rig.state.ResizeSent(1, WindowSize{.width = 150, .height = 90}, true, 0);
  rig.state.OnResized(worker::Resized{.window = 1, .width = 150, .height = 90});
  rig.state.Returned(shown->buffer, std::move(shown->lease));
  Expect(rig.state.BufferCount() == 0);
  Expect(rig.alive == 0);
  // A frame of an old-size buffer is refused as no buffer of the window's.
  Expect(!rig.Ok(MakeFrame(1, 1)));
}

// An old-size frame not yet shown stays until another frame replaces it.
void TestAnOldSizeFrameNotYetShownIsDroppedWhenAnotherReplacesIt() {
  Rig rig;
  rig.Add(1, 1);
  static_cast<void>(rig.state.OnFrame(MakeFrame(1, 1)));
  rig.state.ResizeSent(1, WindowSize{.width = 150, .height = 90}, true, 0);
  rig.state.OnResized(worker::Resized{.window = 1, .width = 150, .height = 90});
  Expect(rig.state.HasPending(1));
  rig.state.OnBuffer(MakeBuffer(1, 2, 150, 90, 600),
                     std::make_unique<CountedLease>(&rig.alive));
  const auto replaced = rig.state.OnFrame(MakeFrame(1, 2));
  Expect(replaced == 1);
  Expect(rig.state.BufferCount() == 1);
}

// Covers: toolkit-demo Limits: all of a window's buffers are closed when the
// window goes.
void TestAWindowGoneClosesItsOldSizeAndNewSizeBuffers() {
  Rig rig;
  rig.Add(1, 1);
  static_cast<void>(rig.state.OnFrame(MakeFrame(1, 1)));
  static_cast<void>(rig.state.TakePending(1));
  rig.state.ResizeSent(1, WindowSize{.width = 150, .height = 90}, true, 0);
  rig.state.OnResized(worker::Resized{.window = 1, .width = 150, .height = 90});
  rig.state.OnBuffer(MakeBuffer(1, 2, 150, 90, 600),
                     std::make_unique<CountedLease>(&rig.alive));
  rig.state.OnWindowGone(1);
  Expect(rig.state.BufferCount() == 0);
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

// A window of the kind, at a place, as the desktop would make it.
worker::FromWorker DesktopWindow(std::uint32_t id, worker::WindowKind kind) {
  return worker::Window{.window = id,
                        .title = "d",
                        .width = 100,
                        .height = 20,
                        .min_width = 64,
                        .min_height = 64,
                        .resizable = false,
                        .kind = kind,
                        .x = 0,
                        .y = 0};
}

// Covers: desktop R34, R35
void TestADesktopWindowIsOnlyForTheDesktopsConnection() {
  const WorkerState app(1, 1, 1.0);
  Expect(app.Check(DesktopWindow(1, worker::WindowKind::kBar)).has_value());
  Expect(app.Check(DesktopWindow(1, worker::WindowKind::kDock)).has_value());
  Expect(app.Check(DesktopWindow(1, worker::WindowKind::kMenu)).has_value());
  Expect(!app.Check(DesktopWindow(1, worker::WindowKind::kNormal)).has_value());
  const WorkerState desktop(2, 2, 1.0, true);
  Expect(desktop.Desktop());
  Expect(!app.Desktop());
  Expect(
      !desktop.Check(DesktopWindow(1, worker::WindowKind::kBar)).has_value());
  Expect(
      !desktop.Check(DesktopWindow(1, worker::WindowKind::kDock)).has_value());
  Expect(
      !desktop.Check(DesktopWindow(1, worker::WindowKind::kMenu)).has_value());
}

// Covers: desktop R35, Limits: one `bar`, one `dock`, at most 2 `menu`
void TestTheDesktopMayHoldOneBarOneDockAndTwoMenus() {
  WorkerState desktop(1, 1, 1.0, true);
  desktop.OnWindow(
      std::get<worker::Window>(DesktopWindow(1, worker::WindowKind::kBar)));
  Expect(desktop.Check(DesktopWindow(2, worker::WindowKind::kBar)).has_value());
  Expect(
      !desktop.Check(DesktopWindow(2, worker::WindowKind::kDock)).has_value());
  desktop.OnWindow(
      std::get<worker::Window>(DesktopWindow(2, worker::WindowKind::kDock)));
  Expect(
      desktop.Check(DesktopWindow(3, worker::WindowKind::kDock)).has_value());
  desktop.OnWindow(
      std::get<worker::Window>(DesktopWindow(3, worker::WindowKind::kMenu)));
  Expect(
      !desktop.Check(DesktopWindow(4, worker::WindowKind::kMenu)).has_value());
  desktop.OnWindow(
      std::get<worker::Window>(DesktopWindow(4, worker::WindowKind::kMenu)));
  // A menu, its submenu and a menu of the dock's own (R36, ADR 0039).
  Expect(
      !desktop.Check(DesktopWindow(5, worker::WindowKind::kMenu)).has_value());
  desktop.OnWindow(
      std::get<worker::Window>(DesktopWindow(5, worker::WindowKind::kMenu)));
  Expect(
      desktop.Check(DesktopWindow(6, worker::WindowKind::kMenu)).has_value());
  // Normal windows are not counted with them.
  Expect(!desktop.Check(DesktopWindow(6, worker::WindowKind::kNormal))
              .has_value());
}

// Covers: desktop R35: a window gone, or removed by the core, frees its place
void TestAGoneOrRemovedDesktopWindowFreesItsPlaceForItsKind() {
  WorkerState desktop(1, 1, 1.0, true);
  desktop.OnWindow(
      std::get<worker::Window>(DesktopWindow(1, worker::WindowKind::kBar)));
  desktop.OnWindow(
      std::get<worker::Window>(DesktopWindow(2, worker::WindowKind::kMenu)));
  desktop.OnWindow(
      std::get<worker::Window>(DesktopWindow(3, worker::WindowKind::kMenu)));
  desktop.OnWindow(
      std::get<worker::Window>(DesktopWindow(5, worker::WindowKind::kMenu)));
  Expect(
      desktop.Check(DesktopWindow(4, worker::WindowKind::kMenu)).has_value());
  static_cast<void>(desktop.RemoveWindow(2));
  Expect(
      !desktop.Check(DesktopWindow(4, worker::WindowKind::kMenu)).has_value());
  desktop.OnWindowGone(1);
  Expect(
      !desktop.Check(DesktopWindow(4, worker::WindowKind::kBar)).has_value());
}

void TestTheTableMakesTheDesktopsWorkerADesktopOne() {
  WorkerTable table;
  Expect(!table.Add(1, 1.0).Desktop());
  Expect(table.Add(2, 1.0, true).Desktop());
}

// The head of menu `index`, whose own list holds `count` items.
worker::Menu HeadOf(std::uint32_t index, std::uint32_t count) {
  return worker::Menu{.menu = index, .title = "Menu", .count = count};
}

// A batch of `size` items numbered from `first`, of list `list` of menu
// `target`, whose list holds `count`.
worker::MenuItems BatchOf(std::uint32_t target, std::uint32_t list,
                          std::uint32_t count, std::uint32_t first,
                          std::uint32_t size) {
  worker::MenuItems batch{
      .target = target, .list = list, .count = count, .items = {}};
  for (std::uint32_t item = first; item < first + size; ++item) {
    batch.items.push_back(
        {.item = item, .title = "Item", .enabled = true, .shortcut = ""});
  }
  return batch;
}

// Counts one menu of `count` plain items in batches of 32, each checked first
// as the core does. Whether every message passed.
bool CountMenu(WorkerState &state, std::uint32_t index, std::uint32_t count) {
  const worker::Menu head = HeadOf(index, count);
  bool passed = !state.Check(head).has_value();
  state.OnMenu(head);
  for (std::uint32_t first = 1; first <= count; first += 32) {
    const std::uint32_t size = std::min(32U, count - first + 1);
    passed =
        !state.OnMenuItems(BatchOf(index, 0, count, first, size)).has_value() &&
        passed;
  }
  return !state.OnMenuItemsEnd({.target = index, .list = 0}).has_value() &&
         passed;
}

// Counts a whole set of `menus` menus of one item each, the way the core
// does: `menus-begin`, each menu and `menus-end`. Whether every message
// passed.
bool CountSet(WorkerState &state, std::uint32_t menus) {
  bool passed = !state.Check(worker::MenusBegin{}).has_value();
  state.OnMenusBegin();
  for (std::uint32_t index = 0; index < menus; ++index) {
    passed = CountMenu(state, index, 1) && passed;
  }
  const bool ended =
      !state.Check(worker::MenusEnd{.settings = false, .count = menus})
           .has_value();
  state.OnMenusEnd();
  return ended && passed;
}

// Covers: desktop R22, file-tracking R42: a set is counted menu by menu and
// ends with the count of its menus.
void TestAMenuSetIsCountedMenuByMenu() {
  WorkerState state(1, 1, 1.0);
  Expect(CountSet(state, 2));
  // An empty set is a set: the app has no further menus.
  Expect(CountSet(state, 0));
  Expect(CountSet(state, 8));
}

// Covers: file-tracking R42: a menu's batches are counted, never held, so a
// list of any count passes.
void TestABatchedMenuIsCountedNotHeld() {
  WorkerState state(1, 1, 1.0);
  state.OnMenusBegin();
  Expect(CountMenu(state, 0, 40));
  Expect(!state.Check(worker::MenusEnd{.settings = false, .count = 1})
              .has_value());
  Expect(CountMenu(state, 1, 10000));
  Expect(!state.Check(worker::MenusEnd{.settings = false, .count = 2})
              .has_value());
}

// Covers: desktop R49: at most 8 menus.
void TestAMenuPastTheEighthIsRefused() {
  WorkerState state(1, 1, 1.0);
  state.OnMenusBegin();
  for (std::uint32_t index = 0; index < 8; ++index) {
    Expect(CountMenu(state, index, 1));
  }
  Expect(state.Check(HeadOf(8, 1)).has_value());
}

// Covers: file-tracking R42: a batch is of the next list of its menu, adds up
// to its count, and keeps its own items within Limits.
void TestABatchMustBeTheNextAndAddUpAndKeepItsItemsWithinLimits() {
  WorkerState state(1, 1, 1.0);
  Expect(state.OnMenuItems(BatchOf(0, 0, 2, 1, 2)).has_value());
  state.OnMenusBegin();
  state.OnMenu(HeadOf(0, 2));
  // Another menu, another list, another count than the menu's.
  Expect(state.OnMenuItems(BatchOf(1, 0, 2, 1, 2)).has_value());
  Expect(state.OnMenuItems(BatchOf(0, 5, 2, 1, 2)).has_value());
  Expect(state.OnMenuItems(BatchOf(0, 0, 3, 1, 2)).has_value());
  // Past the count, and an item that breaks a rule.
  Expect(state.OnMenuItems(BatchOf(0, 0, 2, 1, 3)).has_value());
  worker::MenuItems bad = BatchOf(0, 0, 2, 1, 1);
  bad.items[0].shortcut = "Super+Q";
  Expect(state.OnMenuItems(bad).has_value());
  Expect(!state.OnMenuItems(BatchOf(0, 0, 2, 1, 1)).has_value());
  // The end short of the count.
  Expect(state.OnMenuItemsEnd({.target = 0, .list = 0}).has_value());
  Expect(!state.OnMenuItems(BatchOf(0, 0, 2, 2, 1)).has_value());
  Expect(!state.OnMenuItemsEnd({.target = 0, .list = 0}).has_value());
}

// Covers: file-tracking R42: a menu with a submenu item has that item's list
// after its own, and the menu is done after it.
void TestASubmenuItemsListFollowsTheMenusOwn() {
  WorkerState state(1, 1, 1.0);
  state.OnMenusBegin();
  state.OnMenu(HeadOf(0, 2));
  worker::MenuItems own = BatchOf(0, 0, 2, 1, 2);
  own.items[1].submenu = true;
  Expect(!state.OnMenuItems(own).has_value());
  Expect(!state.OnMenuItemsEnd({.target = 0, .list = 0}).has_value());
  // Still inside menu 0: the submenu's list is next, not menu 1.
  Expect(state.Check(HeadOf(1, 1)).has_value());
  Expect(state.OnMenuItems(BatchOf(0, 0, 1, 7, 1)).has_value());
  Expect(!state.OnMenuItems(BatchOf(0, 2, 1, 7, 1)).has_value());
  Expect(!state.OnMenuItemsEnd({.target = 0, .list = 2}).has_value());
  Expect(!state.Check(HeadOf(1, 1)).has_value());
}

// Covers: file-tracking R42, gui.md "Bounded core": the core counts the submenu
// lists a menu still owes and remembers none of their ids, so what it holds
// for a menu does not grow with its items; the lists' names are the app's
// worker's and the desktop's to check.
void TestTheCoreCountsTheSubmenuListsOwedAndHoldsNoIds() {
  WorkerState state(1, 1, 1.0);
  state.OnMenusBegin();
  state.OnMenu(HeadOf(0, 2));
  worker::MenuItems own = BatchOf(0, 0, 2, 1, 2);
  for (worker::MenuItem &item : own.items) {
    item.submenu = true;
  }
  Expect(!state.OnMenuItems(own).has_value());
  Expect(!state.OnMenuItemsEnd({.target = 0, .list = 0}).has_value());
  // Two lists are owed, whatever their names, never the own list's name.
  Expect(state.OnMenuItems(BatchOf(0, 0, 1, 7, 1)).has_value());
  Expect(!state.OnMenuItems(BatchOf(0, 9, 1, 7, 1)).has_value());
  Expect(!state.OnMenuItemsEnd({.target = 0, .list = 9}).has_value());
  Expect(state.Check(HeadOf(1, 1)).has_value());
  Expect(!state.OnMenuItems(BatchOf(0, 4, 1, 7, 1)).has_value());
  Expect(!state.OnMenuItemsEnd({.target = 0, .list = 4}).has_value());
  Expect(!state.Check(HeadOf(1, 1)).has_value());
}

// Covers: desktop R22, R34: a `menu` or a `menus-end` with no `menus-begin`
// before it, and one the set's own state doesn't allow, is a protocol error.
void TestAMenuOrAnEndOutsideASetIsRefused() {
  WorkerState state(1, 1, 1.0);
  Expect(state.Check(HeadOf(0, 1)).has_value());
  Expect(
      state.Check(worker::MenusEnd{.settings = false, .count = 0}).has_value());
  state.OnMenusBegin();
  Expect(!state.Check(HeadOf(0, 1)).has_value());
  // The count must be the menus since `menus-begin`.
  Expect(
      state.Check(worker::MenusEnd{.settings = false, .count = 1}).has_value());
  // A set that ended: nothing more belongs to it.
  state.OnMenusEnd();
  Expect(state.Check(HeadOf(0, 1)).has_value());
}

// Covers: desktop R22, R49: each menu is the next of its set, has a title, and
// comes after the lists of the one before it.
void TestAMenuMustBeTheNextWithATitle() {
  WorkerState state(1, 1, 1.0);
  state.OnMenusBegin();
  Expect(state.Check(HeadOf(1, 1)).has_value());
  Expect(state.Check(worker::Menu{.menu = 0, .title = "", .count = 1})
             .has_value());
  Expect(!state.Check(HeadOf(0, 1)).has_value());
  state.OnMenu(HeadOf(0, 1));
  Expect(state.Check(HeadOf(1, 1)).has_value());
  Expect(
      state.Check(worker::MenusEnd{.settings = false, .count = 0}).has_value());
}

// Covers: desktop R22: a set cut off partway is dropped at the next
// `menus-begin`, and the whole set sent again is counted with no error.
void TestASetCutOffPartwayThenSentWholeIsCountedWithNoError() {
  WorkerState state(1, 1, 1.0);
  state.OnMenusBegin();
  state.OnMenu(HeadOf(0, 1));
  Expect(CountSet(state, 3));
}

// Covers: desktop R34: the desktop's requests come from the desktop's worker
// alone.
void TestTheDesktopsRequestsAreOnlyForTheDesktopsConnection() {
  const WorkerState app(1, 1, 1.0);
  Expect(app.Check(worker::Activate{0}).has_value());
  Expect(app.Check(worker::QuitApp{0}).has_value());
  Expect(app.Check(worker::OpenSettings{0}).has_value());
  Expect(app.Check(worker::Pick{.app = 0, .item = 1}).has_value());
  const WorkerState desktop(2, 2, 1.0, true);
  Expect(!desktop.Check(worker::Activate{15}).has_value());
  Expect(!desktop.Check(worker::QuitApp{15}).has_value());
  Expect(!desktop.Check(worker::OpenSettings{15}).has_value());
  Expect(!desktop.Check(worker::Pick{.app = 15, .item = 1}).has_value());
}

// Covers: desktop R34, R39: `raise-window` names a normal window the desktop's
// own connection holds: not one it never opened, and not a `bar`, `dock` or
// `menu`.
void TestARaiseNamesANormalWindowOfTheDesktopsOwn() {
  WorkerState desktop(1, 1, 1.0, true);
  Expect(desktop.Check(worker::RaiseWindow{1}).has_value());
  desktop.OnWindow(std::get<worker::Window>(Window(1)));
  desktop.OnWindow(
      std::get<worker::Window>(DesktopWindow(2, worker::WindowKind::kBar)));
  Expect(!desktop.Check(worker::RaiseWindow{1}).has_value());
  Expect(desktop.Check(worker::RaiseWindow{2}).has_value());
  Expect(desktop.Check(worker::RaiseWindow{3}).has_value());
}

// Covers: text-editor R16: any worker may `raise-window`, for a normal window
// of its own connection.
void TestAnAppRaisesOnlyItsOwnNormalWindow() {
  WorkerState app(1, 1, 1.0);
  Expect(app.Check(worker::RaiseWindow{1}).has_value());
  app.OnWindow(std::get<worker::Window>(Window(1)));
  Expect(!app.Check(worker::RaiseWindow{1}).has_value());
  Expect(app.Check(worker::RaiseWindow{2}).has_value());
}

// Covers: text-editor R14: an `open-document` is not the desktop's, and its
// path is absolute and 1 to 4,095 bytes.
void TestAnOpenDocumentIsAnAbsolutePathOfAnApp() {
  const WorkerState app(1, 1, 1.0);
  Expect(!app.Check(worker::OpenDocument{"/"}).has_value());
  Expect(!app.Check(worker::OpenDocument{"/" + std::string(4094, 'a')})
              .has_value());
  Expect(app.Check(worker::OpenDocument{"/" + std::string(4095, 'a')})
             .has_value());
  Expect(app.Check(worker::OpenDocument{""}).has_value());
  Expect(app.Check(worker::OpenDocument{"a.txt"}).has_value());
  const WorkerState desktop(2, 2, 1.0, true);
  Expect(desktop.Check(worker::OpenDocument{"/a"}).has_value());
}

// Covers: system-settings R7: a `set-variant` is a protocol error from a
// worker whose connection holds no theme right, the desktop's among them.
void TestASetVariantNeedsTheThemeRight() {
  const WorkerState holder(1, 1, 1.0, false, true);
  Expect(holder.ThemeRight());
  Expect(!holder.Check(worker::SetVariant{}).has_value());
  const WorkerState plain(2, 2, 1.0);
  Expect(!plain.ThemeRight());
  Expect(plain.Check(worker::SetVariant{}).has_value());
  const WorkerState desktop(3, 3, 1.0, true);
  Expect(desktop.Check(worker::SetVariant{}).has_value());
}

void TestATableMakesAWorkerWithTheRightItIsGiven() {
  WorkerTable table;
  Expect(table.Add(1, 1.0, false, true).ThemeRight());
  Expect(!table.Add(2, 1.0).ThemeRight());
}

void TestAWorkerHasHeldAWindowOnceItOpenedOneAndStillAfterItIsGone() {
  WorkerState fresh(1, 1, 1.0);
  CHECK(!fresh.HeldWindow());
  fresh.OnWindow(std::get<worker::Window>(Window(1)));
  CHECK(fresh.HeldWindow());
  fresh.OnWindowGone(1);
  CHECK(fresh.WindowCount() == 0);
  CHECK(fresh.HeldWindow());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestASettledAnswersTheOldestSettleAndIsAProblemWithNoneOutstanding();
  TestASettledListsOnlyTheWindowsMadeBeforeTheSettleItAnswers();
  TestACursorNamesAWindowThatIsOpen();
  TestAWindowTitleNamesAWindowThatIsOpen();
  TestAWorkerHasHeldAWindowOnceItOpenedOneAndStillAfterItIsGone();
  TestRemovingAWindowGivesTheBuffersTheCoreHeld();
  TestAWorkersProcessFactsAreKept();
  TestAWindowOfAnIdInUseOrOverTheLimitsIsRefused();
  TestAWindowMayBeExactlyTheMostDevicePixelsAcross();
  TestTheWindowsOfAWorkerMayHaveSixtyFourMiDevicePixelsInAll();
  TestAWorkerMayHold256Windows();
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
  TestOneResizeIsOutstandingAndTheNextWaitsForItsAnswer();
  TestARefusedResizeIsDueSixteenMillisecondsAfterTheRefusal();
  TestARetryAtTheSizeLastSentSendsNothingAndClearsTheDueState();
  TestNoResizeIsDueForAWindowTheCoreRemovedOrThatIsGone();
  TestAResizedMustAnswerTheOutstandingResizeAtItsSize();
  TestAResizedForAWindowTheCoreRemovedIsIgnored();
  TestBuffersAfterAResizedAreOfTheNewSize();
  TestOldSizeBuffersHeldByTheCoreDoNotCountTowardsTheTwoOfTheNewSize();
  TestAnOldSizeBufferReturnedByTheCoreIsNoLongerKept();
  TestAnOldSizeFrameNotYetShownIsDroppedWhenAnotherReplacesIt();
  TestAWindowGoneClosesItsOldSizeAndNewSizeBuffers();
  TestTheTableGivesEachWorkerItsOwnId();
  TestADesktopWindowIsOnlyForTheDesktopsConnection();
  TestTheDesktopMayHoldOneBarOneDockAndTwoMenus();
  TestAGoneOrRemovedDesktopWindowFreesItsPlaceForItsKind();
  TestTheTableMakesTheDesktopsWorkerADesktopOne();
  TestAMenuSetIsCountedMenuByMenu();
  TestABatchedMenuIsCountedNotHeld();
  TestAMenuPastTheEighthIsRefused();
  TestABatchMustBeTheNextAndAddUpAndKeepItsItemsWithinLimits();
  TestASubmenuItemsListFollowsTheMenusOwn();
  TestTheCoreCountsTheSubmenuListsOwedAndHoldsNoIds();
  TestAMenuOrAnEndOutsideASetIsRefused();
  TestAMenuMustBeTheNextWithATitle();
  TestASetCutOffPartwayThenSentWholeIsCountedWithNoError();
  TestTheDesktopsRequestsAreOnlyForTheDesktopsConnection();
  TestARaiseNamesANormalWindowOfTheDesktopsOwn();
  TestAnAppRaisesOnlyItsOwnNormalWindow();
  TestAnOpenDocumentIsAnAbsolutePathOfAnApp();
  TestASetVariantNeedsTheThemeRight();
  TestATableMakesAWorkerWithTheRightItIsGiven();
  return check_status();
}
