// Covers: scene-workers R21, R23, R26, R29, R30, R31, R33; toolkit-demo R34,
// R35, R37, R38, R40, R42, R47, R49, R73, R74, R75, Limits; desktop R22,
// R27, R28, R33, R34, R39, R49; system-settings R7, R8, R28; files-app R37,
// R38, R39, R43, R44; toolkit-parts R3, R4, R10, R11, R12, R14, R31, R32,
// R74; toolkit-parts R24, R25, R26, R27, R51, R52
//
// The worker against a fake port: the handshake, the order of `window`,
// `buffer` and `frame`, damage and the two buffers, syncs, region events,
// the app's end, and a new core channel.
#include "core/worker.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "fake_output.h"
#include "fake_unicode.h"
#include "menu_batches.h"
#include "placed.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "worker_rig.h"

// The numbers are the cases' ids, sizes and scales.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Worker;
using solibre::display::testing::AddBox;
using solibre::display::testing::Added;
using solibre::display::testing::AddText;
using solibre::display::testing::Apply;
using solibre::display::testing::CoreKey;
using solibre::display::testing::CorePointer;
using solibre::display::testing::CoreScroll;
using solibre::display::testing::FakeUnicode;
using solibre::display::testing::FakeWorkerOutput;
using solibre::display::testing::Handshake;
using solibre::display::testing::Join;
using solibre::display::testing::MakeWindow;
using solibre::display::testing::NormalWindow;
using solibre::display::testing::Placed;
using solibre::display::testing::Rig;
using solibre::display::testing::SetText;
using solibre::display::testing::TakesAll;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;

using Log = std::vector<std::string>;

void TestAWorkerStartsWithItsHelloToTheCore() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  const Worker worker(output, unicode);
  Expect(output.Log() == Log{"core hello"});
  Expect(!worker.Ready());
}

void TestTheFirstHandshakeUsesTheThemeAndGreetsTheAppWithItsSession() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker(output, unicode);
  Handshake(worker, true, 384, 5);
  Expect(worker.Ready());
  Expect(output.Scale() == 1.5);
  Expect(output.FontsGiven() == 3);
  Expect((Log(output.Log().end() - 2, output.Log().end()) ==
          Log{"app hello", "app session 5"}));
}

void TestATroubleWithTheThemeIsAProblemAndTheWorkerIsNotReady() {
  FakeWorkerOutput output;
  output.FailTheme("cannot load font x");
  FakeUnicode unicode;
  Worker worker(output, unicode);
  Handshake(worker, true, 256, 3, 2);
  const auto last = worker.OnCore(worker::Font{});
  Expect(!last.has_value());
  Expect(last.error() == "cannot load font x");
  Expect(!worker.Ready());
}

void TestAHandshakeProblemIsTheCoresProblem() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker(output, unicode);
  const auto problem = worker.OnCore(
      worker::Start{.session = 3, .desktop = false, .bundle = ""});
  Expect(!problem.has_value());
  Expect(problem.error() == "expected hello");
}

void TestOnlyTheOneJoinOpensTheAppsPacketsToDecoding() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker(output, unicode);
  Handshake(worker, true);
  Expect(!worker.Decodes(app::MessageId::kCreateWindow));
  Expect(worker.Decodes(app::MessageId::kHello));
  Join(worker);
  Expect(worker.Decodes(app::MessageId::kCreateWindow));
}

void TestAMessageOfTheCoresAfterTheHandshakeThatIsNotOneToActOnIsAProblem() {
  Rig rig;
  const auto problem =
      rig.worker.OnCore(worker::Hello{.min_version = 13, .max_version = 13});
  Expect(!problem.has_value());
  Expect(problem.error() == "unexpected message");
}

void TestANewWindowIsToldBeforeItsBuffersAndFramedAfterThem() {
  Rig rig;
  MakeWindow(rig.worker);
  const FakeWorkerOutput &out = rig.output;
  Expect(out.Index("core window 1 \"t\" 100x80") == 0);
  Expect(out.Index("buffer 1 for 1") < out.Index("buffer 2 for 1"));
  Expect(out.Index("core window") < out.Index("buffer 1 for 1"));
  Expect(out.Index("buffer 2 for 1") < out.Index("core frame"));
  Expect(out.Count("make 1 100x80") == 1);
  Expect(out.Count("make 2 100x80") == 1);
}

void TestTheFirstFrameIsWholeAndDrawnIntoTheFirstBuffer() {
  Rig rig;
  MakeWindow(rig.worker);
  Expect(rig.output.Count("draw 1 commands 1 area 8000") == 1);
  Expect(rig.output.Count("core frame 1 buffer 1 [0,0 100x80]") == 1);
}

void TestTheSecondFrameGoesIntoTheOtherBufferAndTheThirdWaitsForARelease() {
  Rig rig;
  MakeWindow(rig.worker);
  AddBox(rig.worker, 5);
  Expect(rig.output.Count("core frame 1 buffer 2") == 1);
  AddBox(rig.worker, 6);
  Expect(rig.output.Count("core frame") == 2);
  Expect(rig.worker.OnCore(worker::Release{1}).has_value());
  Expect(rig.output.Count("core frame 1 buffer 1") == 2);
}

void TestAFrameListsTheDamageOfTheBufferItDrewInto() {
  Rig rig;
  MakeWindow(rig.worker);
  AddBox(rig.worker, 5);
  AddBox(rig.worker, 6);
  Expect(rig.worker.OnCore(worker::Release{1}).has_value());
  // Buffer 1 has not shown the two boxes yet: they and their place are its
  // damage, which is the bounds of both boxes.
  Expect(rig.output.Count("core frame 1 buffer 1 [1,1 10x10]") == 1);
}

// Covers: toolkit-demo R8: a `frame` says the microseconds its work took,
// from the start of the frame to its send, and never over 10,000,000.
void TestAFramesDrawTimeIsTheTimeItsWorkTook() {
  Rig rig;
  rig.output.SetDrawCost(1500);
  MakeWindow(rig.worker);
  AddBox(rig.worker, 5);
  Expect(rig.output.Count("core frame") >= 1);
  Expect(rig.output.LastDrawTime() == 1500);
}

void TestADrawTimeIsKeptWithinItsRange() {
  Rig rig;
  rig.output.SetDrawCost(60000000);
  MakeWindow(rig.worker);
  AddBox(rig.worker, 5);
  Expect(rig.output.LastDrawTime() == 10000000);
}

// Covers: toolkit-demo R11: a window is laid out when its tree changed, and
// again at each theme, and a commit that changes nothing sends no frame.
void TestACommitThatChangesNothingSendsNoFrameAndLaysNothingOutAgain() {
  Rig rig;
  MakeWindow(rig.worker);
  AddText(rig.worker, 5, "abc");
  const std::size_t runs = rig.output.ShapeRuns();
  Expect(runs > 0);
  rig.output.ForgetLog();
  SetText(rig.worker, 5, "abc");
  Expect(rig.output.Count("core frame") == 0);
  Expect(rig.output.Count("draw") == 0);
  Expect(rig.output.ShapeRuns() == runs);
}

void TestANewThemeLaysEveryWindowOutAgain() {
  Rig rig;
  MakeWindow(rig.worker);
  AddText(rig.worker, 5, "abc");
  const std::size_t runs = rig.output.ShapeRuns();
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  Handshake(rig.worker, false);
  Expect(rig.output.ShapeRuns() > runs);
}

// The node's opacity in window 1 animating from 0 to 100 over a second, for
// ever.
app::Animate OpacityForEver(std::uint32_t node) {
  return {.window = 1,
          .node = node,
          .property = app::Property::kOpacity,
          .from = "0",
          .to = "100",
          .duration = "1000",
          .easing = app::Easing::kLinear,
          .repeat = 0,
          .alternate = false};
}

// A box of 10 by 10 whose opacity animates for ever.
void AnimateBox(Worker &worker, std::uint32_t node) {
  Apply(worker, Added(node, app::NodeKind::kBox));
  auto box = Placed<app::SetBox>(node, 0, 0, 10, 10);
  box.container.fill = "card.fill";
  Apply(worker, box);
  Apply(worker, OpacityForEver(node));
  Apply(worker, app::Commit{});
}

// Covers: toolkit-demo R46: a window that moves gets a frame at most every
// 16 ms, each into a buffer the core released, and with nothing moving the
// worker has no deadline.
void TestAWorkerWithNothingMovingHasNoDeadline() {
  Rig rig;
  Expect(!rig.worker.NextDeadline().has_value());
  MakeWindow(rig.worker);
  AddBox(rig.worker, 5);
  Expect(!rig.worker.NextDeadline().has_value());
}

void TestAMovingWindowsNextFrameIsDueSixteenMillisecondsAfterTheLast() {
  Rig rig;
  MakeWindow(rig.worker);
  AnimateBox(rig.worker, 5);
  // The core shows the first frame and releases its buffer.
  Expect(rig.worker.OnCore(worker::Release{1}).has_value());
  const std::size_t frames = rig.output.Count("core frame");
  const auto deadline = rig.worker.NextDeadline();
  Expect(deadline.has_value());
  // Before it, a time that is not due makes no frame.
  Expect(rig.FramesAfter(5000) == frames);
  Expect(rig.FramesAfter(deadline.value_or(0) - rig.output.Now() + 1) ==
         frames + 1);
}

// An animation added with its window, in the transaction that creates it,
// runs from that commit.
void TestAWindowCreatedWithAnAnimationRunsItFromItsFirstCommit() {
  Rig rig;
  Apply(rig.worker, NormalWindow());
  Apply(rig.worker, Added(5, app::NodeKind::kBox));
  Apply(rig.worker, OpacityForEver(5));
  Apply(rig.worker, app::Commit{});
  Expect(rig.worker.OnCore(worker::Release{1}).has_value());
  Expect(rig.worker.NextDeadline().has_value());
}

void TestAMovingWindowWithBothBuffersHeldWaitsForARelease() {
  Rig rig;
  MakeWindow(rig.worker);
  AnimateBox(rig.worker, 5);
  rig.output.Advance(20000);
  rig.worker.OnTime();
  // Both buffers are held: no deadline, no spinning.
  Expect(!rig.worker.NextDeadline().has_value());
  const std::size_t frames = rig.output.Count("core frame");
  Expect(rig.worker.OnCore(worker::Release{1}).has_value());
  Expect(rig.output.Count("core frame") == frames + 1);
}

void TestASyncIsAnsweredAtOnceWhenNothingWaits() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.output.ForgetLog();
  Expect(rig.worker.OnCore(worker::Sync{9}).has_value());
  Expect(rig.output.Log() == Log{"core synced 9"});
}

void TestASyncWaitsForTheFramesItsMessagesNeedAndAnswersAfterThem() {
  Rig rig;
  MakeWindow(rig.worker);
  AddBox(rig.worker, 5);
  // Both buffers are held now, and this change has no buffer to be drawn in.
  AddBox(rig.worker, 6);
  rig.output.ForgetLog();
  Expect(rig.worker.OnCore(worker::Sync{4}).has_value());
  Expect(rig.output.Count("core synced") == 0);
  Expect(rig.worker.OnCore(worker::Release{2}).has_value());
  Expect(rig.output.Index("core frame") < rig.output.Index("core synced 4"));
  Expect(rig.output.Count("core synced 4") == 1);
}

void TestAReleaseOfABufferItDoesNotHoldChangesNothing() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.output.ForgetLog();
  Expect(rig.worker.OnCore(worker::Release{77}).has_value());
  Expect(rig.output.Log().empty());
}

// The core turns the theme dark, with the log forgotten before.
void TurnDark(Rig &rig) {
  rig.output.ForgetLog();
  Expect(
      rig.worker.OnCore(worker::Variant{.variant = worker::ThemeVariant::kDark})
          .has_value());
}

// The core closes window 1, which the worker answers by ending, after the
// app has gone.
void CloseWindowOneAfterTheAppEnded(Rig &rig) {
  rig.output.ForgetLog();
  Expect(rig.worker.OnCore(worker::Close{1}).has_value());
  Expect((rig.output.Log() ==
          Log{"core window-gone 1", "drop 1", "drop 2", "exit 0"}));
}

// The channel is lost and made again, and the core's `hello` is the first
// message on the new one; its log is forgotten.
void ReconnectUntilTheHandshake(Rig &rig) {
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  Expect(rig.worker.OnCore(worker::Hello{.min_version = 13, .max_version = 13})
             .has_value());
  rig.output.ForgetLog();
}

void TestAVariantRedrawsEveryWindowInFull() {
  Rig rig;
  MakeWindow(rig.worker, 1);
  MakeWindow(rig.worker, 2, 64, 64);
  TurnDark(rig);
  Expect(rig.output.Count("core frame 1 buffer 2 [0,0 100x80]") == 1);
  Expect(rig.output.Count("core frame 2 buffer 4 [0,0 64x64]") == 1);
  Expect(rig.output.Count("draw 2 commands 1 area 8000") == 1);
  Expect(rig.output.Count("draw 4 commands 1 area 4096") == 1);
}

// The core has shown both frames and lets the buffers go; the log starts anew.
void LetTheBuffersGo(Rig &rig) {
  Expect(rig.worker.OnCore(worker::Release{1}).has_value());
  Expect(rig.worker.OnCore(worker::Release{2}).has_value());
  rig.output.ForgetLog();
}

// A window with a region, node 5, from (10, 10) of 20 by 20.
void AddRegion(Rig &rig) {
  MakeWindow(rig.worker);
  Apply(rig.worker, Added(5, app::NodeKind::kRegion));
  auto region = Placed<app::SetRegion>(5, 10, 10, 20, 20);
  Apply(rig.worker, region);
  Apply(rig.worker, app::Commit{});
  // The core shows both frames and lets the buffers go.
  LetTheBuffersGo(rig);
}

void PressRegion(Rig &rig) {
  CorePointer(rig.worker, 1, worker::PointerKind::kPress, worker::Button::kLeft,
              15, 15);
}

void ReleaseRegion(Rig &rig) {
  CorePointer(rig.worker, 1, worker::PointerKind::kRelease,
              worker::Button::kLeft, 15, 15);
}

void TestPointerEventsOfARegionBecomeRegionEventsForTheApp() {
  Rig rig;
  AddRegion(rig);
  PressRegion(rig);
  ReleaseRegion(rig);
  // The ping follows the first event's message, and the second event's wait
  // for its pong (R48).
  Expect((rig.output.Log() == Log{"app region 5 pressed", "app ping 0",
                                  "app region 5 released",
                                  "app region 5 clicked"}));
}

// Covers: toolkit-demo R48: a ping follows the last app message of each event,
// at once while none is outstanding, else when the outstanding one is answered.
void TestOnePingStandsForTheEventsWhileOneIsOutstanding() {
  Rig rig;
  AddRegion(rig);
  PressRegion(rig);
  ReleaseRegion(rig);
  Expect(rig.output.Count("app ping") == 1);

  Expect(rig.worker.OnApp(app::Pong{0}).has_value());
  Expect(rig.output.Count("app ping") == 2);
  Expect(rig.output.Index("app ping 1") == rig.output.Log().size() - 1);
  // The answer to that one, with nothing since, leaves none due.
  Expect(rig.worker.OnApp(app::Pong{1}).has_value());
  Expect(rig.output.Count("app ping") == 2);
}

void TestAnEventThatSendsTheAppNothingMakesNoPing() {
  Rig rig;
  AddRegion(rig);
  CorePointer(rig.worker, 1, worker::PointerKind::kMotion,
              worker::Button::kNone, 50, 50);
  TurnDark(rig);
  Expect(rig.output.Count("app ") == 0);
  Expect(!rig.worker.NextDeadline().has_value());
}

// Covers: toolkit-demo R46, R48: the 5 seconds are the only timer, and an idle
// app is never pinged.
void TestAnIdleAppIsNeverPingedAndHasNoTimer() {
  Rig rig;
  AddRegion(rig);
  rig.output.Advance(100000000);
  rig.worker.OnTime();
  Expect(!rig.worker.NextDeadline().has_value());
  Expect(rig.output.Log().empty());
}

// The freeze button: a press, then a release whose click the app never
// answers, as an app busy in its handler.
void TestAnAppThatDoesNotAnswerAPingIsMarkedAfterFiveSecondsAndAnswersEndsIt() {
  Rig rig;
  AddRegion(rig);
  PressRegion(rig);
  Expect(rig.worker.OnApp(app::Pong{0}).has_value());
  rig.output.ForgetLog();
  ReleaseRegion(rig);
  Expect((rig.output.Log() ==
          Log{"app region 5 released", "app region 5 clicked", "app ping 1"}));
  const std::int64_t sent = rig.output.Now();
  Expect(rig.worker.NextDeadline() ==
         std::optional<std::int64_t>(sent + 5000000));

  rig.output.Advance(4999999);
  rig.worker.OnTime();
  Expect(rig.output.Count("core not-responding") == 0);
  rig.output.Advance(1);
  rig.worker.OnTime();
  Expect(rig.output.Count("core not-responding") == 1);
  // Said once, and no timer after.
  Expect(!rig.worker.NextDeadline().has_value());
  rig.worker.OnTime();
  Expect(rig.output.Count("core not-responding") == 1);

  Expect(rig.worker.OnApp(app::Pong{1}).has_value());
  Expect(rig.output.Count("core responding") == 1);
}

void TestAPingTheAppConnectionCouldNotTakeIsKeptSentFirstAndTimedFromItsKeeping() {
  Rig rig;
  AddRegion(rig);
  rig.output.SetAppRoom(0);
  PressRegion(rig);
  Expect(rig.output.Count("app ") == 0);
  Expect(rig.worker.WantsAppWritable());
  // A pong of a ping that was never taken is the app's mistake.
  Expect(!rig.worker.OnApp(app::Pong{0}).has_value());

  const std::int64_t kept = rig.output.Now();
  Expect(rig.worker.NextDeadline() ==
         std::optional<std::int64_t>(kept + 5000000));
  rig.output.SetAppRoom(-1);
  rig.worker.OnAppWritable();
  Expect(rig.output.Count("app ping 0") == 1);
  Expect(!rig.worker.WantsAppWritable());
  Expect(rig.worker.OnApp(app::Pong{0}).has_value());
}

void TestAKeptPingMarksTheAppAfterFiveSecondsFromWhenItWasKept() {
  Rig rig;
  AddRegion(rig);
  rig.output.SetAppRoom(0);
  PressRegion(rig);
  rig.output.Advance(5000000);
  rig.worker.OnTime();
  Expect(rig.output.Count("core not-responding") == 1);
}

void TestAPongOfNoPingIsAProtocolErrorOfTheApp() {
  Rig rig;
  AddRegion(rig);
  const auto problem = rig.worker.OnApp(app::Pong{3});
  Expect(!problem.has_value());
}

void TestWhenTheAppEndsThereIsNoMoreMarkNoPingAndNoTimer() {
  Rig rig;
  AddRegion(rig);
  PressRegion(rig);
  rig.worker.OnAppGone();
  rig.output.Advance(100000000);
  rig.worker.OnTime();
  Expect(rig.output.Count("core not-responding") == 0);
  Expect(!rig.worker.NextDeadline().has_value());
  Expect(!rig.worker.WantsAppWritable());
  // Interaction goes on: a variant still redraws, and nothing goes to the app.
  rig.output.ForgetLog();
  PressRegion(rig);
  TurnDark(rig);
  Expect(rig.output.Count("app ") == 0);
  Expect(rig.output.Count("core frame") == 1);
}

void TestAMarkedAppStillDrawsItsWindowsAndAChannelThatIsNewIsToldAgain() {
  Rig rig;
  AddRegion(rig);
  PressRegion(rig);
  rig.output.Advance(5000000);
  rig.worker.OnTime();
  Expect(rig.output.Count("core not-responding") == 1);
  TurnDark(rig);
  Expect(rig.output.Count("core frame 1") == 1);

  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  rig.output.ForgetLog();
  Handshake(rig.worker, false);
  Expect(rig.output.Count("core not-responding") == 1);
}

void TestANotRespondingMarkDuringANewChannelsHandshakeIsToldAfterIt() {
  Rig rig;
  AddRegion(rig);
  PressRegion(rig);
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  rig.output.ForgetLog();
  rig.output.Advance(5000000);
  rig.worker.OnTime();
  Expect(rig.output.Count("core") == 0);
  Handshake(rig.worker, false);
  Expect(rig.output.Count("core not-responding") == 1);
}

// A window of 100 by 80 that the core may resize, at least 64 by 64.
void MakeResizableWindow(Worker &worker, std::uint32_t id = 1) {
  app::CreateWindow window = NormalWindow(id);
  window.resizable = true;
  Apply(worker, window);
  Apply(worker, app::Commit{});
}

// The core resizes `window` to 150 by 90, which the worker takes.
void ResizeTo150By90(Rig &rig, std::uint32_t window = 1) {
  Expect(
      rig.worker
          .OnCore(worker::Resize{.window = window, .width = 150, .height = 90})
          .has_value());
}

// Covers: toolkit-demo R47: `window` tells the core the minimum and whether
// the window may be resized.
void TestTheWindowMessageCarriesTheMinimumAndResizable() {
  Rig rig;
  MakeResizableWindow(rig.worker);
  Expect(rig.output.Index("core window 1 \"t\" 100x80 min 64x64 resizable") ==
         0);
}

// Covers: toolkit-demo R47: a `resize` is answered by `resized`, the buffers of
// the new size and a frame of one, in that order.
void TestAResizeIsAnsweredByResizedThenNewBuffersThenAFrame() {
  Rig rig;
  MakeResizableWindow(rig.worker);
  rig.output.ForgetLog();
  ResizeTo150By90(rig);
  const FakeWorkerOutput &out = rig.output;
  Expect(out.Index("core resized 1 150x90") < out.Index("make 3 150x90"));
  Expect(out.Index("buffer 3 for 1") < out.Index("buffer 4 for 1"));
  Expect(out.Index("buffer 4 for 1") < out.Index("core frame"));
  Expect(out.Count("core frame 1 buffer 3 [0,0 150x90]") == 1);
  Expect(out.Count("app resized 1 150x90") == 1);
}

// Covers: toolkit-demo Limits: an old buffer the core released is closed at
// once, one it holds when it releases it.
void TestOldBuffersAreClosedWhenReleasedAndHeldOnesWhenTheCoreReleasesThem() {
  Rig rig;
  MakeResizableWindow(rig.worker);
  rig.output.ForgetLog();
  ResizeTo150By90(rig);
  // Buffer 2 was the core's to hold never; buffer 1 holds the first frame.
  Expect(rig.output.Count("drop 2") == 1);
  Expect(rig.output.Count("drop 1") == 0);
  Expect(rig.worker.OnCore(worker::Release{1}).has_value());
  Expect(rig.output.Count("drop 1") == 1);
  // The new-size buffer the core releases is kept for the next frame.
  Expect(rig.worker.OnCore(worker::Release{3}).has_value());
  Expect(rig.output.Count("drop 3") == 0);
}

// Covers: toolkit-demo Limits: all of a window's buffers are closed when it
// goes, those of the old size the core still holds among them.
void TestAWindowGoneWhileItsOldBufferIsHeldClosesEveryBuffer() {
  Rig rig;
  MakeResizableWindow(rig.worker);
  ResizeTo150By90(rig);
  rig.output.ForgetLog();
  Expect(rig.worker.OnCore(worker::Close{1}).has_value());
  Apply(rig.worker, app::DestroyWindow{1});
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("drop 1") == 1);
  Expect(rig.output.Count("drop 3") == 1);
  Expect(rig.output.Count("drop 4") == 1);
}

// Covers: toolkit-demo R49: an app that takes no message still has its window
// resized and laid out again, and its `resized` is kept for it.
void TestASilentAppsWindowStillResizesAndItsResizedIsKept() {
  Rig rig;
  MakeResizableWindow(rig.worker);
  rig.output.ForgetLog();
  rig.output.SetAppRoom(0);
  ResizeTo150By90(rig);
  Expect(rig.output.Count("core resized 1 150x90") == 1);
  Expect(rig.output.Count("core frame 1 buffer 3 [0,0 150x90]") == 1);
  Expect(rig.output.Count("app resized") == 0);
  rig.output.SetAppRoom(-1);
  rig.worker.OnAppWritable();
  Expect(rig.output.Count("app resized 1 150x90") == 1);
}

// Covers: toolkit-demo R47: the worker lays out and draws at the new size.
void TestAResizeLaysTheTreeOutAtTheNewSize() {
  Rig rig;
  MakeResizableWindow(rig.worker);
  AddBox(rig.worker, 5);
  rig.output.ForgetLog();
  ResizeTo150By90(rig);
  Expect(rig.output.Count("draw 3 commands") == 1);
  Expect(rig.output.Count("draw 3 commands 2 area 13500") == 1);
}

// A resize of a window the worker does not have is ignored.
void TestAResizeOfAWindowItDoesNotHaveIsIgnored() {
  Rig rig;
  MakeResizableWindow(rig.worker);
  rig.output.ForgetLog();
  ResizeTo150By90(rig, 2);
  Expect(rig.output.Log().empty());
}

// Covers: toolkit-demo R47: a new core channel is told the window at the size
// it has been resized to, with its buffers at that size.
void TestANewCoreChannelIsToldTheResizedWindowAtItsSize() {
  Rig rig;
  MakeResizableWindow(rig.worker);
  ResizeTo150By90(rig);
  Expect(rig.worker.OnCore(worker::Release{1}).has_value());
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  rig.output.ForgetLog();
  Handshake(rig.worker, false);
  Expect(rig.output.Count("core window 1 \"t\" 150x90 min 64x64 resizable") ==
         1);
  Expect(rig.output.Count("core frame 1 buffer 3 [0,0 150x90]") +
             rig.output.Count("core frame 1 buffer 4 [0,0 150x90]") ==
         1);
}

void TestANewCoreChannelDropsTheOldBuffersTheOldChannelHeld() {
  Rig rig;
  MakeResizableWindow(rig.worker);
  ResizeTo150By90(rig);
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  rig.output.ForgetLog();
  Handshake(rig.worker, false);
  Expect(rig.output.Count("drop 1") == 1);
}

void TestAPointerEventForAWindowItDoesNotHaveIsIgnored() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.output.ForgetLog();
  CorePointer(rig.worker, 2, worker::PointerKind::kPress, worker::Button::kLeft,
              15, 15);
  Expect(rig.output.Log().empty());
}

void TestKeyFocusAndCloseGoToTheAppUnchanged() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.output.ForgetLog();
  CoreKey(rig.worker, 1, 0x61, "a", true);
  Expect(rig.worker.OnCore(worker::Focus{.window = 1, .focused = true})
             .has_value());
  Expect(rig.worker.OnCore(worker::Close{1}).has_value());
  Expect((rig.output.Log() == Log{"app key 1 a down", "app ping 0",
                                  "app focus in", "app close 1"}));
}

// A window with an enabled button, node 6, from (40, 10) of 30 by 20, and an
// enabled field, node 7, from (40, 40) of 30 by 20.
void AddButtonAndField(Rig &rig) {
  MakeWindow(rig.worker);
  Apply(rig.worker, Added(6, app::NodeKind::kButton));
  auto button = Placed<app::SetButton>(6, 40, 10, 30, 20);
  button.item.enabled = true;
  Apply(rig.worker, button);
  Apply(rig.worker, Added(7, app::NodeKind::kField));
  auto field = Placed<app::SetField>(7, 40, 40, 30, 20);
  field.max_length = 10;
  field.item.enabled = true;
  Apply(rig.worker, field);
  Apply(rig.worker, app::Commit{});
  LetTheBuffersGo(rig);
}

// The window takes the keyboard focus and the app answers the worker's ping.
void FocusTheWindow(Rig &rig) {
  Expect(rig.worker.OnCore(worker::Focus{.window = 1, .focused = true})
             .has_value());
  Expect(rig.worker.OnApp(app::Pong{0}).has_value());
}

// As FocusTheWindow, and the log starts anew.
void FocusAndForget(Rig &rig) {
  FocusTheWindow(rig);
  rig.output.ForgetLog();
}

// What the app was sent, of everything logged.
Log AppLog(const Rig &rig) {
  Log sent;
  for (const std::string &line : rig.output.Log()) {
    if (line.starts_with("app ")) {
      sent.push_back(line);
    }
  }
  return sent;
}

constexpr std::uint32_t kTab = 0xff09;
constexpr std::uint32_t kSpace = 0x20;
constexpr std::uint32_t kReturn = 0xff0d;

void SendKey(Rig &rig, std::uint32_t keysym, bool pressed) {
  CoreKey(rig.worker, 1, keysym, "", pressed);
}

// Covers: toolkit-demo R23, R25, R26: a taken key, and its release, never
// reach the app; its effects do.
void TestTakenKeysDoNotReachTheAppButTheirRegionEventsDo() {
  Rig rig;
  AddButtonAndField(rig);
  FocusAndForget(rig);
  // The window's first field took the focus; Tab wraps to the button.
  SendKey(rig, kTab, true);
  SendKey(rig, kTab, false);
  Expect(rig.output.Count("app key") == 0);
  SendKey(rig, kSpace, true);
  // The Tab that left the field told the app, and the ping followed it.
  Expect(
      (AppLog(rig) == Log{"app field-focus 1 7 off", "app text-focus 1 7 off",
                          "app ping 1", "app region 6 pressed"}));
  SendKey(rig, kSpace, false);
  Expect(rig.output.Count("app region 6 released") == 1);
  Expect(rig.output.Count("app region 6 clicked") == 1);
  Expect(rig.output.Count("app key") == 0);
  // A key that no control takes goes to the app.
  SendKey(rig, 0xffbe, true);
  Expect(rig.output.Count("app key") == 1);
}

// Covers: toolkit-showcase R4: a key no control takes goes to the app with
// the control that had the focus, and with none when nothing had.
void TestAKeyNotTakenCarriesTheFocusedControlToTheApp() {
  Rig rig;
  AddButtonAndField(rig);
  FocusAndForget(rig);
  SendKey(rig, kTab, true);
  SendKey(rig, kTab, false);
  rig.output.ForgetLog();
  SendKey(rig, 0xffbe, true);
  Expect(rig.output.Count("app key 1  down focus 6") == 1);
}

// Covers: toolkit-showcase R21: a box set `report-size` tells the app its
// size in units when it is first laid out.
void TestABoxThatReportsItsSizeTellsTheAppOnItsFirstFrame() {
  Rig rig;
  MakeWindow(rig.worker);
  Apply(rig.worker, Added(5, app::NodeKind::kBox));
  auto box = Placed<app::SetBox>(5, 1, 1, 40, 30);
  box.report_size = true;
  Apply(rig.worker, box);
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("app box-sized 1 5 40x30") == 1);
}

// Covers: file-tracking R39: Enter on a focused plain field is the app's key,
// with the field focused; the toolkit's text input submits it.
void TestEnterOnTheFirstFieldGoesToTheAppAsAKeyAndSubmitsNothing() {
  Rig rig;
  AddButtonAndField(rig);
  FocusAndForget(rig);
  SendKey(rig, kReturn, true);
  Expect(rig.output.Count("app key 1  down focus 7") == 1);
  SendKey(rig, kReturn, false);
  Expect(rig.output.Count("app key") == 2);
}

// Covers: file-tracking R39: typed text and the Field keys, and their
// releases, reach the app as keys: the toolkit's text input edits the field,
// and the worker makes no edit.
void TestTypedTextAndFieldKeysOnAFocusedFieldReachTheAppAsKeys() {
  Rig rig;
  AddButtonAndField(rig);
  FocusAndForget(rig);
  CoreKey(rig.worker, 1, 0x61, "a", true);
  CoreKey(rig.worker, 1, 0x61, "a", false);
  CoreKey(rig.worker, 1, 0xff51, "", true);
  CoreKey(rig.worker, 1, 0xff51, "", false);
  Expect(rig.output.Count("app key") == 4);
}

// Covers: file-tracking R39, R40: a press on a plain field gives the app the
// focus change, a `text-focus` and a `text-pointer`, in that order.
void TestAPressOnAFieldSendsTheFocusAndTheTextPointer() {
  Rig rig;
  AddButtonAndField(rig);
  FocusAndForget(rig);
  SendKey(rig, kTab, true);
  SendKey(rig, kTab, false);
  rig.output.ForgetLog();
  CorePointer(rig.worker, 1, worker::PointerKind::kPress, worker::Button::kLeft,
              45, 50);
  Expect(rig.output.Count("app field-focus 1 7 on") == 1);
  Expect(rig.output.Count("app text-focus 1 7 on") == 1);
  Expect(rig.output.Count("app text-pointer 1 7 press") == 1);
}

// A window with box 6 from (40, 10) of 30 by 20, which takes the left button,
// with the left button pressed on it at (45, 12), when the app's connection
// takes `app_room` more messages, or any number for -1.
void PressABox(Rig &rig, int app_room = -1,
               app::KeepDrags keep_drags = app::KeepDrags::kNewest) {
  MakeWindow(rig.worker);
  Apply(rig.worker, Added(6, app::NodeKind::kBox));
  auto box = Placed<app::SetBox>(6, 40, 10, 30, 20);
  box.pointer_buttons = 1;
  box.keep_drags = keep_drags;
  Apply(rig.worker, box);
  Apply(rig.worker, app::Commit{});
  LetTheBuffersGo(rig);
  FocusAndForget(rig);
  rig.output.SetAppRoom(app_room);
  CorePointer(rig.worker, 1, worker::PointerKind::kPress, worker::Button::kLeft,
              45, 12, 4000);
}

// The app's connection takes everything again, and the worker writes to it.
void DrainTheApp(Rig &rig) {
  rig.output.SetAppRoom(-1);
  rig.worker.OnAppWritable();
}

// Covers: canvas-slider R10: each drag of a box that keeps `every` drag
// reaches a busy app, and of one that keeps the `newest`, the last alone.
void TestABoxsKeepDragsSaysWhichDragsABusyAppGets() {
  for (const auto &[keep_drags, drags] :
       {std::pair{app::KeepDrags::kNewest, std::size_t{1}},
        std::pair{app::KeepDrags::kEvery, std::size_t{2}}}) {
    Rig rig;
    PressABox(rig, 0, keep_drags);
    CorePointer(rig.worker, 1, worker::PointerKind::kMotion,
                worker::Button::kNone, 46, 12, 5000);
    CorePointer(rig.worker, 1, worker::PointerKind::kMotion,
                worker::Button::kNone, 47, 12, 6000);
    DrainTheApp(rig);
    Expect(rig.output.Count("app box-pointer 1 6 drag") == drags);
  }
}

// Covers: canvas-slider R10: what is kept for a window that has closed is
// dropped.
void TestAClosedWindowsKeptBoxEventsAreDropped() {
  Rig rig;
  PressABox(rig, 0);
  Apply(rig.worker, app::DestroyWindow{1});
  Apply(rig.worker, app::Commit{});
  DrainTheApp(rig);
  Expect(rig.output.Count("app box-pointer") == 0);
}

// Covers: canvas-slider R2, R5, R6, R7: a press, a drag and a release on a
// box that takes the button reach the app.
void TestAPressOnABoxAndItsDragAndReleaseReachTheApp() {
  Rig rig;
  PressABox(rig);
  CorePointer(rig.worker, 1, worker::PointerKind::kMotion,
              worker::Button::kNone, 100, 12, 5000);
  CorePointer(rig.worker, 1, worker::PointerKind::kRelease,
              worker::Button::kLeft, 30, 5, 6000);
  const std::string size = " of 7680x5120 at ";
  Expect(rig.output.Count("app box-pointer 1 6 press left 1280,512" + size +
                          "4") == 1);
  Expect(rig.output.Count("app box-pointer 1 6 drag left 15360,512" + size +
                          "5") == 1);
  Expect(rig.output.Count("app box-pointer 1 6 release left -2560,-1280" +
                          size + "6") == 1);
}

// Covers: canvas-slider R9: the commit that removes a pressed box sends its
// `cancel` itself, with no further input.
void TestACommitThatRemovesAPressedBoxSendsItsCancelAtOnce() {
  Rig rig;
  PressABox(rig);
  Apply(rig.worker, app::NodeRemove{.window = 1, .node = 6});
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("app box-pointer 1 6 cancel left 1280,512 of "
                          "7680x5120 at 4") == 1);
}

// Covers: canvas-slider R9, R5: a core that restarts mid-press never sends the
// release, so the press ends with a `cancel` and the next one is heard.
void TestARestartedCoreEndsThePressAndTheNextPressIsHeard() {
  Rig rig;
  PressABox(rig);
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  Handshake(rig.worker, false);
  Expect(rig.output.Count("app box-pointer 1 6 cancel left 1280,512 of "
                          "7680x5120 at 4") == 1);
  CorePointer(rig.worker, 1, worker::PointerKind::kPress, worker::Button::kLeft,
              45, 12, 7000);
  Expect(rig.output.Count("app box-pointer 1 6 press") == 2);
}

// Covers: toolkit-demo R37: the worker takes a `scroll` of a window it shows
// and of one it does not, and sends the app nothing for it.
void TestAScrollIsAcceptedAndIsNotAnAppMessage() {
  Rig rig;
  AddButtonAndField(rig);
  rig.output.ForgetLog();
  const worker::Scroll scroll{.window = 1,
                              .source = worker::ScrollSource::kWheel,
                              .dx = 0,
                              .dy = -120,
                              .stop = false};
  Expect(rig.worker.OnCore(scroll).has_value());
  worker::Scroll elsewhere = scroll;
  elsewhere.window = 9;
  Expect(rig.worker.OnCore(elsewhere).has_value());
  Expect(rig.output.Count("app ") == 0);
}

// A list, node 7, of `rows` rows of 20 units in a box of 100 by 60.
void AddList(Worker &worker, std::uint32_t rows) {
  Apply(worker, Added(7, app::NodeKind::kList));
  auto list = Placed<app::SetList>(7, 0, 0, 100, 60);
  list.rows = rows;
  list.row_height = 20;
  Apply(worker, list);
  Apply(worker, app::Commit{});
}

// Answers the ping that the worker sent last, when it has sent one since the
// `answered` pings that were. The pings are the only deadline that is left
// once nothing moves.
void AnswerPing(Rig &rig, std::size_t &answered) {
  std::size_t count = 0;
  std::uint32_t last = 0;
  for (const std::string &line : rig.output.Log()) {
    if (line.starts_with("app ping ")) {
      ++count;
      last = static_cast<std::uint32_t>(std::stoul(line.substr(9)));
    }
  }
  if (count > answered) {
    Expect(rig.worker.OnApp(app::Pong{last}).has_value());
    answered = count;
  }
}

// The pointer moves to (50, 30) of window 1.
void PointerAtFiftyThirty(Rig &rig) {
  CorePointer(rig.worker, 1, worker::PointerKind::kMotion,
              worker::Button::kNone, 50, 30);
}

// A window with a list of a thousand rows, the pointer over it, and the core
// holding neither buffer.
void ScrollRig(Rig &rig) {
  MakeWindow(rig.worker);
  AddList(rig.worker, 1000);
  PointerAtFiftyThirty(rig);
  Expect(rig.worker.OnCore(worker::Release{1}).has_value());
  Expect(rig.worker.OnCore(worker::Release{2}).has_value());
}

// Covers: toolkit-demo R37, R38, R42: a `scroll` over a list moves it in the
// next frame, and the rows it then wants are asked of the app.
void TestAScrollOverAListIsShownInTheNextFrameAndAsksForTheRowsItWants() {
  Rig rig;
  ScrollRig(rig);
  rig.output.ForgetLog();
  const worker::Scroll finger{.window = 1,
                              .source = worker::ScrollSource::kFinger,
                              .dx = 0,
                              .dy = 200 * 256,
                              .stop = false};
  Expect(rig.worker.OnCore(finger).has_value());
  Expect(rig.output.Count("core frame") == 1);
  // 200 units down shows the rows 10 to 12: wanted from 7 to 15.
  Expect(rig.output.Count("app rows-wanted 1 7 7-15") == 1);
  // A scroll of a window the worker does not show is ignored.
  worker::Scroll elsewhere = finger;
  elsewhere.window = 9;
  Expect(rig.worker.OnCore(elsewhere).has_value());
  Expect(rig.output.Count("core frame") == 1);
}

// The core shows what it was sent and releases both buffers.
void ReleaseBoth(Rig &rig) {
  Expect(rig.worker.OnCore(worker::Release{1}).has_value());
  Expect(rig.worker.OnCore(worker::Release{2}).has_value());
}

// Moves the clock on by `microseconds`, releases the buffers and lets the
// worker do what is due.
void Tick(Rig &rig, std::int64_t microseconds) {
  rig.output.Advance(microseconds);
  ReleaseBoth(rig);
  rig.worker.OnTime();
}

// Covers: toolkit-demo R40, R46: the worker wakes for each frame of a scroll's
// ease, at the pace, and for the fade at the end of the hold, and then has no
// deadline.
void TestAWheelNotchGivesTheWorkerDeadlinesThroughTheEaseTheHoldAndTheFade() {
  Rig rig;
  ScrollRig(rig);
  std::size_t answered = 0;
  AnswerPing(rig, answered);
  Expect(!rig.worker.NextDeadline().has_value());
  const std::int64_t start = rig.output.Now();
  CoreScroll(rig.worker, 1, worker::ScrollSource::kWheel, 120);
  AnswerPing(rig, answered);
  // It eases: the next frame is due 16 ms after the one just made.
  const auto easing = rig.worker.NextDeadline();
  Expect(easing.has_value());
  Expect(easing.value_or(0) <= start + 16000);
  // Once it has ended and its last frame is shown, the hold: the next
  // deadline is where the fade starts.
  Tick(rig, 200000);
  Tick(rig, 20000);
  AnswerPing(rig, answered);
  Expect(rig.worker.NextDeadline() ==
         std::optional<std::int64_t>(start + 160000 + 800000));
  // At it the fade begins, frame by frame, until nothing is left.
  Tick(rig, start + 960000 - rig.output.Now());
  Expect(rig.worker.NextDeadline().has_value());
  Tick(rig, 300000);
  Tick(rig, 20000);
  AnswerPing(rig, answered);
  Expect(!rig.worker.NextDeadline().has_value());
}

// Covers: toolkit-demo R38: a list that goes takes its scroll's deadlines
// with it.
void TestARemovedListEndsItsScrollsDeadlines() {
  Rig rig;
  ScrollRig(rig);
  std::size_t answered = 0;
  AnswerPing(rig, answered);
  CoreScroll(rig.worker, 1, worker::ScrollSource::kWheel, 120);
  AnswerPing(rig, answered);
  Expect(rig.worker.NextDeadline().has_value());
  Apply(rig.worker, app::NodeRemove{.window = 1, .node = 7});
  Apply(rig.worker, app::Commit{});
  Tick(rig, 20000);
  Tick(rig, 20000);
  AnswerPing(rig, answered);
  Expect(!rig.worker.NextDeadline().has_value());
}

// Covers: toolkit-demo R75: a press held in the track pages again at the
// repeat times, which the worker wakes for.
void TestAPressHeldInTheTrackPagesAgainWhenTheWorkerWakesForIt() {
  Rig rig;
  ScrollRig(rig);
  std::size_t answered = 0;
  AnswerPing(rig, answered);
  const std::int64_t start = rig.output.Now();
  CorePointer(rig.worker, 1, worker::PointerKind::kMotion,
              worker::Button::kNone, 94, 50);
  CorePointer(rig.worker, 1, worker::PointerKind::kPress, worker::Button::kLeft,
              94, 50);
  AnswerPing(rig, answered);
  Tick(rig, 400000);
  const std::size_t paged = rig.output.Count("core frame");
  Expect(rig.worker.NextDeadline() ==
         std::optional<std::int64_t>(start + 500000));
  Tick(rig, 100000);
  Expect(rig.output.Count("core frame") > paged);
  AnswerPing(rig, answered);
  Expect(rig.worker.NextDeadline().has_value());
  // The release ends the repeat.
  CorePointer(rig.worker, 1, worker::PointerKind::kRelease,
              worker::Button::kLeft, 94, 50);
  Tick(rig, 50000);
  Tick(rig, 2000000);
  AnswerPing(rig, answered);
  Expect(!rig.worker.NextDeadline().has_value());
}

// Covers: toolkit-demo R73, R74: a list that goes while its thumb is dragged
// ends the drag and its deadlines.
void TestARemovedListEndsItsDragAndItsDeadlines() {
  Rig rig;
  ScrollRig(rig);
  std::size_t answered = 0;
  AnswerPing(rig, answered);
  CorePointer(rig.worker, 1, worker::PointerKind::kMotion,
              worker::Button::kNone, 94, 10);
  CorePointer(rig.worker, 1, worker::PointerKind::kPress, worker::Button::kLeft,
              94, 10);
  Apply(rig.worker, app::NodeRemove{.window = 1, .node = 7});
  Apply(rig.worker, app::Commit{});
  CorePointer(rig.worker, 1, worker::PointerKind::kMotion,
              worker::Button::kNone, 94, 40);
  Tick(rig, 20000);
  Tick(rig, 20000);
  AnswerPing(rig, answered);
  Tick(rig, 3000000);
  AnswerPing(rig, answered);
  Expect(!rig.worker.NextDeadline().has_value());
}

// Covers: files-app R39, R43, R44: a commit's `clear-focus` and `focus-field`
// move the focus and the worker tells the app of the field in each change,
// with the first focus told too.
void TestACommitsFocusMessagesMoveTheFocusAndTheAppIsTold() {
  Rig rig;
  AddButtonAndField(rig);
  FocusTheWindow(rig);
  Expect(rig.output.Count("app field-focus 1 7 on") == 1);
  rig.output.ForgetLog();
  Apply(rig.worker, app::ClearFocus{1});
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("app field-focus 1 7 off") == 1);
  Expect(rig.output.Count("app field-focus") == 1);
  LetTheBuffersGo(rig);
  Apply(rig.worker, app::FocusField{.window = 1, .node = 7});
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("app field-focus 1 7 on") == 1);
}

// Covers: files-app R39; toolkit-showcase R4: a `focus-field` for a node that
// is no control, and a `clear-focus` for a window that isn't the app's, are
// the app's protocol errors.
void TestAFocusMessageThatBreaksR39IsAProblemOfTheApp() {
  Rig rig;
  AddButtonAndField(rig);
  Apply(rig.worker, Added(8, app::NodeKind::kBox));
  const auto button = rig.worker.OnApp(app::FocusField{.window = 1, .node = 8});
  Expect(!button.has_value());
  Expect(button.error() == "node 8 is of another kind");
  const auto window = rig.worker.OnApp(app::ClearFocus{2});
  Expect(!window.has_value());
  Expect(window.error() == "window 2 is not in use");
  const auto scroll =
      rig.worker.OnApp(app::ScrollToRow{.window = 1, .node = 7, .row = 0});
  Expect(!scroll.has_value());
  Expect(scroll.error() == "node 7 is of another kind");
}

// Covers: files-app R38, R39: a commit's `scroll-to-row` of a list is taken
// and shown in a frame of its own.
void TestACommitsScrollToRowIsShownInAFrame() {
  Rig rig;
  MakeWindow(rig.worker);
  Apply(rig.worker, Added(5, app::NodeKind::kList));
  auto list = Placed<app::SetList>(5, 0, 0, 100, 60);
  list.rows = 100;
  list.row_height = 20;
  Apply(rig.worker, list);
  Apply(rig.worker, app::Commit{});
  LetTheBuffersGo(rig);
  Apply(rig.worker, app::ScrollToRow{.window = 1, .node = 5, .row = 50});
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("core frame") == 1);
}

// A window with an enabled switch, node 5, at (10, 10) of 40 by 24.
void AddSwitch(Rig &rig) {
  MakeWindow(rig.worker);
  Apply(rig.worker, Added(5, app::NodeKind::kSwitch));
  auto set = Placed<app::SetSwitch>(5, 10, 10, 40, 24);
  set.item.enabled = true;
  Apply(rig.worker, set);
  Apply(rig.worker, app::Commit{});
  LetTheBuffersGo(rig);
}

// A left click on the switch, and the core letting its two frames go.
void ClickTheSwitch(Rig &rig) {
  for (const auto kind :
       {worker::PointerKind::kPress, worker::PointerKind::kRelease}) {
    CorePointer(rig.worker, 1, kind, worker::Button::kLeft, 20, 20);
  }
}

void LetTheFramesGo(Rig &rig) {
  Expect(rig.worker.OnCore(worker::Release{1}).has_value());
  Expect(rig.worker.OnCore(worker::Release{2}).has_value());
}

// The counts and held modifiers of the `clicked`s the app was sent for `node`
// since the last call.
std::vector<std::pair<int, int>> TakeClicks(Rig &rig, std::uint32_t node) {
  std::vector<std::pair<int, int>> clicks;
  for (const app::FromWorker &message : rig.output.TakeToApp()) {
    const auto *region = std::get_if<app::Region>(&message);
    if (region != nullptr && region->region == node &&
        region->kind == app::RegionKind::kClicked) {
      clicks.emplace_back(region->count, region->modifiers);
    }
  }
  return clicks;
}

using Clicks = std::vector<std::pair<int, int>>;

// What the app was sent of clicks on controls, by any message, in order.
Log ClickLog(const Rig &rig) {
  Log sent;
  for (const std::string &line : AppLog(rig)) {
    if (line.starts_with("app region") || line.starts_with("app flipped") ||
        line.starts_with("app chosen")) {
      sent.push_back(line);
    }
  }
  return sent;
}

// Covers: controls-state-in-app-part-1 R6: each click on a switch sends the
// app one `clicked` of count 1, however fast, and no `pressed` or `released`.
void TestAClickOnASwitchSendsItsClicked() {
  Rig rig;
  AddSwitch(rig);
  ClickTheSwitch(rig);
  Expect(ClickLog(rig) == Log{"app region 5 clicked"});
  LetTheFramesGo(rig);
  ClickTheSwitch(rig);
  Expect(TakeClicks(rig, 5) == Clicks{{1, 0}, {1, 0}});
}

// Covers: controls-state-in-app-part-1 R6: a switch's `clicked` carries the
// modifier keys held.
void TestAFlipsClickedCarriesTheModifiersHeld() {
  Rig rig;
  AddSwitch(rig);
  constexpr std::uint32_t kShift = 0xffe1;
  SendKey(rig, kShift, true);
  ClickTheSwitch(rig);
  // 2 is Shift (app.kdl).
  Expect(TakeClicks(rig, 5) == Clicks{{1, 2}});
}

// Runs the worker's frames until every look has settled, and forgets the log.
void LetTheLooksSettle(Rig &rig) {
  constexpr int kFrames = 20;
  for (int frame = 0; frame < kFrames; ++frame) {
    rig.FramesAfter(20000);
    LetTheFramesGo(rig);
  }
  rig.output.ForgetLog();
}

// Whether the app's `set` changes what is shown.
template <typename Set>
bool Redraws(Rig &rig, const Set &set) {
  Apply(rig.worker, set);
  Apply(rig.worker, app::Commit{});
  rig.FramesAfter(20000);
  return rig.output.Count("core frame") > 0;
}

// Covers: controls-state-in-app-part-1 R1: a click leaves the switch as the
// app set it, so the app's set of it on is what changes what is shown.
void TestAClickLeavesASwitchsStateToTheApp() {
  Rig rig;
  AddSwitch(rig);
  ClickTheSwitch(rig);
  LetTheLooksSettle(rig);
  auto set = Placed<app::SetSwitch>(5, 10, 10, 40, 24);
  set.item.enabled = true;
  set.on = true;
  Expect(Redraws(rig, set));
}

// A window with an enabled checkbox 5 at (10, 10) of 40 by 24 and radio
// options 6 (on) and 7 at (10, 40) and (60, 40) of 40 by 24.
void AddChoices(Rig &rig) {
  MakeWindow(rig.worker);
  const std::array<std::pair<std::uint32_t, int>, 3> places{
      {{5, 10}, {6, 10}, {7, 60}}};
  for (const auto &[node, x] : places) {
    Apply(rig.worker, Added(node, app::NodeKind::kChoice));
    auto set = Placed<app::SetChoice>(node, x, node == 5 ? 10 : 40, 40, 24);
    set.item.enabled = true;
    set.shape = node == 5 ? app::ChoiceShape::kBox : app::ChoiceShape::kRadio;
    set.state = node == 6 ? app::ChoiceState::kOn : app::ChoiceState::kOff;
    Apply(rig.worker, set);
  }
  Apply(rig.worker, app::Commit{});
  LetTheBuffersGo(rig);
}

// A left click on (x, y), and nothing more.
void ClickAt(Rig &rig, int x, int y) {
  for (const auto kind :
       {worker::PointerKind::kPress, worker::PointerKind::kRelease}) {
    CorePointer(rig.worker, 1, kind, worker::Button::kLeft, x, y);
  }
}

// Covers: controls-state-in-app-part-1 R6: a click on a checkbox or on a radio
// option, one that is on included, sends the app one `clicked` and no
// `pressed` or `released`.
void TestAClickOnAChoiceSendsItsClicked() {
  Rig rig;
  AddChoices(rig);
  rig.output.ForgetLog();
  // The checkbox, then the option that is off, then the one that is on.
  ClickAt(rig, 20, 20);
  ClickAt(rig, 70, 50);
  ClickAt(rig, 20, 50);
  Expect(ClickLog(rig) == Log{"app region 5 clicked", "app region 7 clicked",
                              "app region 6 clicked"});
}

// Covers: controls-state-in-app-part-1 R1: a click leaves a checkbox as the
// app set it, so the app's set of it on is what changes what is shown.
void TestAClickLeavesACheckboxsStateToTheApp() {
  Rig rig;
  AddChoices(rig);
  ClickAt(rig, 20, 20);
  LetTheLooksSettle(rig);
  auto set = Placed<app::SetChoice>(5, 10, 10, 40, 24);
  set.item.enabled = true;
  set.state = app::ChoiceState::kOn;
  Expect(Redraws(rig, set));
}

// Covers: controls-state-in-app-part-1 R2, R11: an arrow on a focused radio
// option goes to the app as a `key` that names the option.
void TestAnArrowOnARadioOptionGoesToTheAppAsAKey() {
  Rig rig;
  AddChoices(rig);
  FocusAndForget(rig);
  // Tab to the checkbox, then to the option that is on.
  for (int tabs = 0; tabs < 2; ++tabs) {
    SendKey(rig, kTab, true);
    SendKey(rig, kTab, false);
  }
  rig.output.ForgetLog();
  constexpr std::uint32_t kDown = 0xff54;
  SendKey(rig, kDown, true);
  Expect(rig.output.Count("app key 1  down focus 6") == 1);
  Expect(ClickLog(rig).empty());
}

// Covers: controls-state-in-app-part-1 R13: Space on a focused radio option
// sends the app nothing, neither a click nor the key.
void TestSpaceOnARadioOptionSendsNothing() {
  Rig rig;
  AddChoices(rig);
  FocusAndForget(rig);
  for (int tabs = 0; tabs < 2; ++tabs) {
    SendKey(rig, kTab, true);
    SendKey(rig, kTab, false);
  }
  rig.output.ForgetLog();
  SendKey(rig, kSpace, true);
  SendKey(rig, kSpace, false);
  Expect(AppLog(rig).empty());
}

// The window's first control takes the focus by Tab, and Space clicks it.
void SpaceTheFirstControl(Rig &rig) {
  FocusAndForget(rig);
  for (const std::uint32_t keysym : {kTab, kSpace}) {
    SendKey(rig, keysym, true);
    SendKey(rig, keysym, false);
  }
}

// Covers: controls-state-in-app-part-1 R6: Space on a focused switch or
// checkbox sends one `clicked`.
void TestSpaceOnAFlipControlSendsItsClicked() {
  Rig of_switch;
  AddSwitch(of_switch);
  SpaceTheFirstControl(of_switch);
  Expect(ClickLog(of_switch) == Log{"app region 5 clicked"});
  Rig of_checkbox;
  AddChoices(of_checkbox);
  SpaceTheFirstControl(of_checkbox);
  Expect(ClickLog(of_checkbox) == Log{"app region 5 clicked"});
}

// Covers: controls-state-in-app-part-1 R6: a click on a label linked to a
// switch or a checkbox sends the control's `clicked`.
void TestAClickOnALinkedLabelSendsItsControlsClicked() {
  Rig of_switch;
  AddSwitch(of_switch);
  Rig of_checkbox;
  AddChoices(of_checkbox);
  for (Rig *rig : {&of_switch, &of_checkbox}) {
    Apply(rig->worker, Added(8, app::NodeKind::kText));
    auto label = Placed<app::SetText>(8, 10, 66, 40, 12);
    label.text = "Wi-Fi";
    label.colour = "text.body";
    label.label_for = 5;
    Apply(rig->worker, label);
    Apply(rig->worker, app::Commit{});
    LetTheFramesGo(*rig);
    rig->output.ForgetLog();
    ClickAt(*rig, 20, 70);
    Expect(ClickLog(*rig) == Log{"app region 5 clicked"});
  }
}

// Covers: controls-state-in-app-part-1 R6: a flip control's click leaves the
// count of a button's clicks as it was.
void TestAButtonsClickCountGoesOnAcrossAFlip() {
  Rig rig;
  AddSwitch(rig);
  Apply(rig.worker, Added(6, app::NodeKind::kButton));
  auto button = Placed<app::SetButton>(6, 40, 40, 30, 20);
  button.item.enabled = true;
  Apply(rig.worker, button);
  Apply(rig.worker, app::Commit{});
  LetTheFramesGo(rig);
  ClickAt(rig, 50, 50);
  ClickAt(rig, 20, 20);
  ClickAt(rig, 50, 50);
  Expect(TakeClicks(rig, 6) == Clicks{{1, 0}, {2, 0}});
}

// Covers: controls-state-in-app-part-1 R8: the clicks kept for a window that
// has closed are dropped.
void TestTheKeptClicksOfAClosedWindowAreDropped() {
  Rig rig;
  AddSwitch(rig);
  rig.output.SetAppRoom(0);
  ClickTheSwitch(rig);
  Apply(rig.worker, app::DestroyWindow{1});
  Apply(rig.worker, app::Commit{});
  rig.output.SetAppRoom(-1);
  rig.worker.OnAppWritable();
  Expect(rig.output.Count("app region") == 0);
}

// The divider 22 of `AddSplit`, at its pane's `width`.
app::SetDivider SplitDivider(int width) {
  auto divider = Placed<app::SetDivider>(22, 0, 0, 1, 80);
  divider.pane = 21;
  divider.width = width;
  divider.min = 10;
  divider.max = 60;
  divider.item.enabled = true;
  return divider;
}

// A window of a row 20 holding a pane 21 (30 wide), a divider 22 (1 wide, its
// pane's width 30 within 10 and 60) and a box 23.
void AddSplit(Rig &rig) {
  MakeWindow(rig.worker);
  Apply(rig.worker, Added(20, app::NodeKind::kBox));
  auto row = Placed<app::SetBox>(20, 0, 0, 100, 80);
  row.direction = app::Direction::kRow;
  Apply(rig.worker, row);
  Apply(rig.worker, Added(21, app::NodeKind::kBox, 20));
  Apply(rig.worker, Placed<app::SetBox>(21, 0, 0, 30, 80));
  Apply(rig.worker, Added(22, app::NodeKind::kDivider, 20));
  Apply(rig.worker, SplitDivider(30));
  Apply(rig.worker, Added(23, app::NodeKind::kBox, 20));
  Apply(rig.worker, Placed<app::SetBox>(23, 0, 0, 40, 80));
  Apply(rig.worker, app::Commit{});
  LetTheBuffersGo(rig);
}

// A pointer event of window 1 at (x, 40) units.
void PointerAt(Rig &rig, worker::PointerKind kind, int x) {
  CorePointer(rig.worker, 1, kind, worker::Button::kLeft, x, 40);
}

void MovePointer(Rig &rig, int x, int y) {
  CorePointer(rig.worker, 1, worker::PointerKind::kMotion,
              worker::Button::kNone, x, y);
}

// A drag of `AddSplit`'s divider from its place to 42, let go at `released`.
void DragTheDivider(Rig &rig, int released) {
  PointerAt(rig, worker::PointerKind::kPress, 32);
  PointerAt(rig, worker::PointerKind::kMotion, 42);
  PointerAt(rig, worker::PointerKind::kRelease, released);
}

// Covers: controls-state-in-app-part-1 R1, R14: a press, a drag and a release
// on the divider reach the app as a box's do, with no width and no region.
void TestADragOfTheDividerReachesTheAppAsABoxs() {
  Rig rig;
  AddSplit(rig);
  DragTheDivider(rig, 52);
  const std::string size = ",10240 of 256x20480 at 0";
  Expect(rig.output.Count("app box-pointer 1 22 press left 512" + size) == 1);
  Expect(rig.output.Count("app box-pointer 1 22 drag left 3072" + size) == 1);
  Expect(rig.output.Count("app box-pointer 1 22 release left 5632" + size) ==
         1);
  Expect(rig.output.Count("app divided") == 0);
  Expect(rig.output.Count("app region") == 0);
}

// Covers: controls-state-in-app-part-1 R1: a drag leaves the width as the app
// set it, so the app's set of another is what changes what is shown.
void TestADragLeavesTheDividersWidthToTheApp() {
  Rig rig;
  AddSplit(rig);
  DragTheDivider(rig, 42);
  LetTheLooksSettle(rig);
  Expect(Redraws(rig, SplitDivider(40)));
}

// Covers: controls-state-in-app-part-1 R15: a commit that leaves the divider
// as it is keeps its drag, whose places stay from where the press found it.
void TestACommitKeepsADividersDrag() {
  Rig rig;
  AddSplit(rig);
  PointerAt(rig, worker::PointerKind::kPress, 32);
  Apply(rig.worker, SplitDivider(40));
  Apply(rig.worker, app::Commit{});
  PointerAt(rig, worker::PointerKind::kMotion, 42);
  Expect(rig.output.Count("app box-pointer 1 22 cancel") == 0);
  Expect(rig.output.Count("app box-pointer 1 22 drag left 3072,") == 1);
}

// Covers: controls-state-in-app-part-1 R15: a commit that disables, hides or
// removes a held divider cancels its press, once.
void TestACommitThatTakesAHeldDividerAwayCancelsItsPress() {
  auto disabled = SplitDivider(30);
  disabled.item.enabled = false;
  // The row that holds the divider.
  auto hidden = Placed<app::SetBox>(20, 0, 0, 100, 80);
  hidden.direction = app::Direction::kRow;
  hidden.hidden = true;
  const std::array<std::function<void(Rig &)>, 3> takes_away{
      {[&](Rig &rig) { Apply(rig.worker, disabled); },
       [&](Rig &rig) { Apply(rig.worker, hidden); },
       [](Rig &rig) {
         Apply(rig.worker, app::NodeRemove{.window = 1, .node = 22});
       }}};
  for (const auto &take_away : takes_away) {
    Rig rig;
    AddSplit(rig);
    PointerAt(rig, worker::PointerKind::kPress, 32);
    take_away(rig);
    Apply(rig.worker, app::Commit{});
    PointerAt(rig, worker::PointerKind::kMotion, 42);
    PointerAt(rig, worker::PointerKind::kRelease, 42);
    Expect(rig.output.Count("app box-pointer 1 22 cancel") == 1);
    Expect(rig.output.Count("app box-pointer 1 22 drag") == 0);
  }
}

// Covers: controls-state-in-app-part-1 R3: the resize cursor stays while a
// divider's press holds, wherever the pointer is.
void TestTheResizeCursorStaysWhileADividerIsHeld() {
  Rig rig;
  AddSplit(rig);
  MovePointer(rig, 32, 40);
  Expect(rig.output.Count("core cursor 1 across") == 1);
  PointerAt(rig, worker::PointerKind::kPress, 32);
  MovePointer(rig, 60, 40);
  Expect(rig.output.Count("core cursor") == 1);
  PointerAt(rig, worker::PointerKind::kRelease, 60);
  Expect(rig.output.Count("core cursor 1 arrow") == 1);
}

// Covers: toolkit-showcase R47: the pointer resting on a widget with a tooltip
// has the worker's next frame due 500 ms later, with nothing sent to the app,
// as when the app is stopped.
void TestATooltipShowsWithNothingFromTheApp() {
  Rig rig;
  MakeWindow(rig.worker);
  Apply(rig.worker, Added(5, app::NodeKind::kButton));
  auto button = Placed<app::SetButton>(5, 10, 30, 20, 20);
  button.item.enabled = true;
  Apply(rig.worker, button);
  Apply(rig.worker,
        app::SetTooltip{.window = 1, .node = 5, .text = "Save", .beside = -1});
  Apply(rig.worker, app::Commit{});
  LetTheBuffersGo(rig);
  PointerAt(rig, worker::PointerKind::kMotion, 15);
  rig.output.ForgetLog();
  const auto deadline = rig.worker.NextDeadline();
  Expect(deadline.has_value());
  const std::size_t frames = rig.output.Count("core frame");
  Expect(rig.FramesAfter(400000) == frames);
  Expect(rig.FramesAfter(deadline.value_or(0) - rig.output.Now() + 1) ==
         frames + 1);
  Expect(rig.output.Count("app ") == 0);
}

// A newer `seen` than the switch's latest flip is the app's protocol error.
void TestASetSwitchOfANewerSeenIsAProblemOfTheApp() {
  Rig rig;
  AddSwitch(rig);
  auto set = Placed<app::SetSwitch>(5, 10, 10, 40, 24);
  set.seen = 1;
  const auto problem = rig.worker.OnApp(set);
  Expect(!problem.has_value());
}

// Covers: controls-state-in-app-part-1 R8: while the app's connection can't
// take messages, every click on a flip control is kept for it.
void TestEveryClickIsKeptWhileTheAppCannotTakeMessages() {
  Rig rig;
  AddSwitch(rig);
  rig.output.SetAppRoom(0);
  ClickTheSwitch(rig);
  LetTheFramesGo(rig);
  ClickTheSwitch(rig);
  Expect(rig.output.Count("app region") == 0);
  rig.output.SetAppRoom(-1);
  rig.worker.OnAppWritable();
  Expect(rig.output.Count("app region 5 clicked") == 2);
}

// Covers: toolkit-demo R36: a repeat of a taken key is the scene's again, and
// a repeat of a key no control takes goes to the app as a press.
void TestRepeatsAreRoutedAsPressesByWhoTookTheKey() {
  Rig rig;
  AddButtonAndField(rig);
  Expect(rig.worker.OnCore(worker::Focus{.window = 1, .focused = true})
             .has_value());
  rig.output.ForgetLog();
  Expect(rig.worker
             .OnCore(worker::Key{.window = 1,
                                 .keysym = 0xffbe,
                                 .text = "",
                                 .pressed = true,
                                 .repeat = true})
             .has_value());
  Expect(rig.output.Count("app key") == 1);
  // Covers: desktop R68: the app is told it is a repeat (`Window::OnKey`).
  Expect(rig.output.Count("app key 1  down repeat") == 1);
}

// Covers: toolkit-parts R3: a `key` carries the modifiers held as it is sent.
void TestAKeyCarriesTheModifiersHeldAsItIsSent() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.output.ForgetLog();
  CoreKey(rig.worker, 1, 0xffe1, "", true);
  CoreKey(rig.worker, 1, 0xffeb, "", true);
  CoreKey(rig.worker, 1, 0x41, "A", true);
  CoreKey(rig.worker, 1, 0xffe1, "", false);
  CoreKey(rig.worker, 1, 0x41, "A", false);
  Expect(rig.output.Count("app key 1  down mods 2") == 1);
  Expect(rig.output.Count("app key 1  down mods 3") == 1);
  Expect(rig.output.Count("app key 1 A down mods 3") == 1);
  Expect(rig.output.Count("app key 1  up mods 1") == 1);
  Expect(rig.output.Count("app key 1 A up mods 1") == 1);
}

// Covers: toolkit-parts R4: a click carries the modifiers held when it is made.
void TestAClickCarriesTheModifiersHeld() {
  Rig rig;
  AddButtonAndField(rig);
  CoreKey(rig.worker, 1, 0xffe3, "", true);
  CorePointer(rig.worker, 1, worker::PointerKind::kPress, worker::Button::kLeft,
              50, 15);
  CorePointer(rig.worker, 1, worker::PointerKind::kRelease,
              worker::Button::kLeft, 50, 15);
  Expect(rig.output.Count("app region 6 pressed") == 1);
  Expect(rig.output.Count("app region 6 clicked mods 8") == 1);
}

// Covers: toolkit-parts R10, R11, R12, R14: a window is told to the core with
// its buttons and its owner, and a panel window with its kind.
void TestAWindowIsToldWithItsButtonsOwnerAndKind() {
  Rig rig;
  MakeWindow(rig.worker);
  app::CreateWindow dialog = NormalWindow(2, 100, 80, "d");
  dialog.buttons = 3;
  dialog.owner = 1;
  Apply(rig.worker, dialog);
  app::CreateWindow panel = NormalWindow(3, 100, 80, "p");
  panel.kind = app::WindowKind::kPanel;
  Apply(rig.worker, panel);
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("core window 2 \"d\" 100x80 buttons 3 owner 1") == 1);
  Expect(rig.output.Count("core window 3 \"p\" 100x80 panel at 0,0") == 1);
  Expect(rig.output.Count("core window 1 \"t\" 100x80") == 1);
}

// Covers: toolkit-parts R14: an owner that is no shown normal window of the
// app is the app's protocol error.
void TestAnOwnerThatIsNoShownWindowIsAProtocolError() {
  Rig rig;
  MakeWindow(rig.worker);
  app::CreateWindow dialog = NormalWindow(2, 100, 80, "d");
  dialog.owner = 9;
  const auto problem = rig.worker.OnApp(dialog);
  Expect(!problem.has_value());
  Expect(problem.error() == "owner is not a shown normal window of the app");
}

// Covers: toolkit-parts R74: the pointer over an enabled link asks for the
// pointing hand, and leaving it for the arrow.
void TestTheWorkerAsksForThePointerOverAnEnabledLink() {
  Rig rig;
  AddButtonAndField(rig);
  auto link = Placed<app::SetButton>(6, 40, 10, 30, 20);
  link.item.enabled = true;
  link.item.role = "link";
  Apply(rig.worker, link);
  Apply(rig.worker, app::Commit{});
  MovePointer(rig, 50, 15);
  Expect(rig.output.Count("core cursor 1 pointer") == 1);
  MovePointer(rig, 50, 50);
  Expect(rig.output.Count("core cursor 1 text") == 1);
}

// Covers: toolkit-parts R31: the app's first `environment` carries its About
// values.
void TestTheEnvironmentCarriesTheAppsAboutValues() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker(output, unicode);
  worker::AboutValues about;
  about.name = "Files";
  Handshake(worker, true, 256, 3, 3, true, 1920, 1080, false, "", false, false,
            worker::ThemeVariant::kLight, about);
  Join(worker);
  Expect(output.Count("app environment 256 1920x1080 about Files") == 1);
}

// Covers: toolkit-parts R32: the core's `about` goes to the app, and waits for
// one that can't take it.
void TestTheCoresAboutGoesToTheApp() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.output.ForgetLog();
  Expect(rig.worker.OnCore(worker::About{}).has_value());
  Expect(rig.output.Count("app about") == 1);
  rig.output.SetAppRoom(0);
  Expect(rig.worker.OnCore(worker::About{}).has_value());
  Expect(rig.worker.OnCore(worker::About{}).has_value());
  Expect(rig.worker.WantsAppWritable());
  rig.output.SetAppRoom(-1);
  rig.worker.OnAppWritable();
  Expect(rig.output.Count("app about") == 2);
}

// Covers: toolkit-parts R32: the desktop's `open-about` reaches the core.
void TestTheDesktopsOpenAboutReachesTheCore() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker(output, unicode);
  Handshake(worker, true, 256, 3, 3, true, 1920, 1080, true);
  Join(worker);
  Apply(worker, app::OpenAbout{4});
  Expect(output.Count("core open-about 4") == 1);
}

// Covers: toolkit-demo R50: the worker sends `cursor` `text` when the pointer
// comes over an enabled field and `arrow` when it leaves, once for each change.
void TestTheWorkerSendsTheCursorShapeWhenItChanges() {
  Rig rig;
  AddButtonAndField(rig);
  MovePointer(rig, 50, 15);
  Expect(rig.output.Count("core cursor") == 0);
  MovePointer(rig, 50, 50);
  Expect(rig.output.Count("core cursor 1 text") == 1);
  MovePointer(rig, 55, 52);
  Expect(rig.output.Count("core cursor") == 1);
  MovePointer(rig, 50, 15);
  Expect(rig.output.Count("core cursor 1 arrow") == 1);
}

// Covers: desktop R26: the app is told the pointer came onto and left a button
// that asked for hover events, and nothing for one that did not.
void TestTheAppIsToldWhenThePointerComesOntoAndLeavesAButtonThatAsked() {
  Rig rig;
  MakeWindow(rig.worker);
  Apply(rig.worker, Added(6, app::NodeKind::kButton));
  auto asking = Placed<app::SetButton>(6, 40, 10, 30, 20);
  asking.item.enabled = true;
  asking.hover_events = true;
  Apply(rig.worker, asking);
  Apply(rig.worker, Added(7, app::NodeKind::kButton));
  auto silent = Placed<app::SetButton>(7, 40, 40, 30, 20);
  silent.item.enabled = true;
  Apply(rig.worker, silent);
  Apply(rig.worker, app::Commit{});
  LetTheBuffersGo(rig);
  MovePointer(rig, 50, 15);
  Expect(rig.output.Count("app hovered 1 6 in") == 1);
  MovePointer(rig, 55, 18);
  Expect(rig.output.Count("app hovered") == 1);
  MovePointer(rig, 50, 45);
  Expect(rig.output.Count("app hovered 1 6 out") == 1);
  Expect(rig.output.Count("app hovered") == 2);
}

// Covers: desktop R54: a title the app sets reaches the core at the commit,
// not before, and once.
void TestATitleTheAppSetsIsToldToTheCoreAtItsCommit() {
  Rig rig;
  MakeWindow(rig.worker);
  Apply(rig.worker, app::SetTitle{.window = 1, .title = "Documents"});
  Expect(rig.output.Count("core window-title") == 0);
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("core window-title 1 \"Documents\"") == 1);
  Apply(rig.worker, app::SetTitle{.window = 1, .title = "Documents"});
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("core window-title") == 1);
  Expect(
      !rig.worker.OnApp(app::SetTitle{.window = 9, .title = "x"}).has_value());
}

// Covers: toolkit-demo R50: a new core channel knows no shape, so the shape
// over a field is sent again once the handshake is done.
void TestTheShapeIsSentAgainToANewCoreChannel() {
  Rig rig;
  AddButtonAndField(rig);
  MovePointer(rig, 50, 50);
  Expect(rig.output.Count("core cursor 1 text") == 1);
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  rig.output.ForgetLog();
  Handshake(rig.worker, false);
  Expect(rig.output.Count("core cursor 1 text") == 1);
}

// Covers: toolkit-demo R28, R46: a focused field's caret changes every 500 ms,
// which is the worker's one deadline then, and a frame is made only at it.
void TestAFocusedFieldsCaretBlinksOnTheWorkersDeadline() {
  Rig rig;
  AddButtonAndField(rig);
  Expect(!rig.worker.NextDeadline().has_value());
  Expect(rig.worker.OnCore(worker::Focus{.window = 1, .focused = true})
             .has_value());
  const std::int64_t focused = rig.output.Now();
  Expect(rig.worker.OnCore(worker::Release{1}).has_value());
  Expect(rig.worker.NextDeadline() ==
         std::optional<std::int64_t>(focused + 500000));
  const std::size_t frames = rig.output.Count("core frame");
  rig.output.Advance(499999);
  rig.worker.OnTime();
  Expect(rig.output.Count("core frame") == frames);
  rig.output.Advance(1);
  rig.worker.OnTime();
  Expect(rig.output.Count("core frame") == frames + 1);
  Expect(rig.worker.OnCore(worker::Release{2}).has_value());
  Expect(rig.worker.NextDeadline() ==
         std::optional<std::int64_t>(focused + 1000000));
  // Without keyboard focus there is no caret and no deadline.
  Expect(rig.worker.OnCore(worker::Focus{.window = 1, .focused = false})
             .has_value());
  Expect(rig.worker.OnCore(worker::Release{1}).has_value());
  // Only the ping's 5 seconds are left, which the focus message made due.
  Expect(rig.worker.NextDeadline().value_or(0) >= rig.output.Now() + 4000000);
}

// Covers: toolkit-demo R28, R46: a blink waits for a buffer the core
// released, as a moving window does.
void TestABlinkingWindowWithBothBuffersHeldWaitsForARelease() {
  Rig rig;
  AddButtonAndField(rig);
  Expect(rig.worker.OnCore(worker::Focus{.window = 1, .focused = true})
             .has_value());
  rig.output.Advance(500000);
  rig.worker.OnTime();
  // Both buffers are held now: no blink deadline, no spinning; the ping's 5
  // seconds, which the focus message made due, are the only timer.
  Expect(rig.worker.NextDeadline().value_or(0) >= rig.output.Now() + 4000000);
  const std::size_t frames = rig.output.Count("core frame");
  Expect(rig.worker.OnCore(worker::Release{1}).has_value());
  Expect(rig.output.Count("core frame") == frames);
  Expect(rig.worker.NextDeadline() ==
         std::optional<std::int64_t>(rig.output.Now() + 500000));
}

void TestLosingKeyboardFocusWithAButtonKeyHeldReleasesTheButtonFirst() {
  Rig rig;
  AddButtonAndField(rig);
  Expect(rig.worker.OnCore(worker::Focus{.window = 1, .focused = true})
             .has_value());
  SendKey(rig, kTab, true);
  SendKey(rig, kTab, false);
  SendKey(rig, kSpace, true);
  rig.output.ForgetLog();
  Expect(rig.worker.OnCore(worker::Focus{.window = 1, .focused = false})
             .has_value());
  const Log log = AppLog(rig);
  Expect(log.size() >= 2);
  Expect(log.at(0) == "app region 6 released");
  Expect(rig.output.Count("app region 6 clicked") == 0);
  Expect(rig.output.Count("app focus out") == 1);
  SendKey(rig, kSpace, false);
  Expect(rig.output.Count("app region 6 clicked") == 0);
}

void TestAKeyForAWindowItDoesNotHaveGoesToTheAppAsBefore() {
  Rig rig;
  AddButtonAndField(rig);
  rig.output.ForgetLog();
  CoreKey(rig.worker, 2, kTab, "", true);
  Expect(rig.output.Count("app key 2") == 1);
}

void TestARejectedSceneMessageIsTheAppsProblem() {
  Rig rig;
  const auto problem = rig.worker.OnApp(app::DestroyWindow{9});
  Expect(!problem.has_value());
  Expect(problem.error() == "window 9 is not in use");
}

// Node 5's `set-surface` of 2 by 2 pixels at `x`, `x`, carrying `bytes` bytes.
app::SetSurface TwoByTwo(int x, std::uint64_t bytes) {
  auto surface = Placed<app::SetSurface>(5, x, x, 8, 8);
  surface.pixels.bytes = bytes;
  surface.pixel_width = 2;
  surface.pixel_height = 2;
  surface.stride = 8;
  return surface;
}

void TestASurfacesPixelsComeThroughThePort() {
  Rig rig;
  MakeWindow(rig.worker);
  Apply(rig.worker, Added(5, app::NodeKind::kSurface));
  Apply(rig.worker, TwoByTwo(0, 16));
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("core frame") == 2);
}

void TestASurfaceThePortCannotMapIsAProblemOfTheApp() {
  Rig rig;
  MakeWindow(rig.worker);
  Apply(rig.worker, Added(5, app::NodeKind::kSurface));
  rig.output.FailPixels("not sealed");
  app::SetSurface surface;
  surface.window = 1;
  surface.node = 5;
  surface.pixel_width = 2;
  surface.pixel_height = 2;
  surface.stride = 8;
  surface.pixels.bytes = 16;
  const auto problem = rig.worker.OnApp(std::move(surface));
  Expect(!problem.has_value());
  Expect(problem.error() == "not sealed");
}

// Covers: canvas-slider R26: a surface sent without pixels has no memfd to
// map.
void TestASurfaceSentWithoutPixelsAsksThePortForNone() {
  Rig rig;
  MakeWindow(rig.worker);
  Apply(rig.worker, Added(5, app::NodeKind::kSurface));
  Apply(rig.worker, TwoByTwo(0, 16));
  rig.output.FailPixels("not sealed");
  Expect(rig.worker.OnApp(TwoByTwo(4, 0)).has_value());
}

// A text area 5 in window 1, shown.
void AddArea(Worker &worker) {
  Apply(worker, Added(5, app::NodeKind::kTextArea));
  auto area = Placed<app::SetTextArea>(5, 0, 0, 80, 40);
  area.font = "font.body";
  area.item.enabled = true;
  Apply(worker, area);
  Apply(worker, app::Commit{});
}

app::SetAreaText SetAreaTextOf(std::uint32_t serial) {
  app::SetAreaText set;
  set.window = 1;
  set.node = 5;
  set.serial = serial;
  set.text.bytes = 5;
  return set;
}

// Covers: text-editor R10: a set is mapped, decided at the commit and
// answered with `area-set`.
void TestASetAreaTextIsMappedAndAnsweredAtTheCommit() {
  Rig rig;
  MakeWindow(rig.worker);
  AddArea(rig.worker);
  rig.output.SayAreaText("hello");
  rig.output.ForgetLog();
  Apply(rig.worker, SetAreaTextOf(0));
  Expect(rig.output.Count("app area-set") == 0);
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("app area-set 1 5") == 1);
}

// Covers: text-editor R10: a text that isn't text is a protocol error.
void TestASetOfBytesThatAreNoTextIsAProblemOfTheApp() {
  Rig rig;
  MakeWindow(rig.worker);
  AddArea(rig.worker);
  rig.output.SayAreaText(std::string("a\0b", 3));
  const auto problem = rig.worker.OnApp(SetAreaTextOf(0));
  Expect(!problem.has_value());
  Expect(problem.error() == "the text is not text");
}

// Covers: text-editor R10: a memfd the port refuses is a problem of the app.
void TestASetTheWorkerCannotMapIsAProblemOfTheApp() {
  Rig rig;
  MakeWindow(rig.worker);
  AddArea(rig.worker);
  rig.output.RefuseAreaText("not sealed");
  const auto problem = rig.worker.OnApp(SetAreaTextOf(0));
  Expect(!problem.has_value());
  Expect(problem.error() == "not sealed");
}

// A shown text area 5, focused, and a log that starts anew.
void FocusedArea(Rig &rig) {
  MakeWindow(rig.worker);
  AddArea(rig.worker);
  LetTheBuffersGo(rig);
  FocusAndForget(rig);
}

// Covers: file-tracking R39, R40: typed text in a focused area is the app's
// `key`, and the worker sends no `area-edited` and no `area-caret`.
void TestTextTypedInAFocusedAreaIsSentToTheAppAsAKey() {
  Rig rig;
  FocusedArea(rig);
  CoreKey(rig.worker, 1, 0x61, "a", true);
  CoreKey(rig.worker, 1, 0x62, "b", true);
  Expect(rig.output.Count("app key") == 2);
  Expect(rig.output.Count("app area-edited") == 0);
  Expect(rig.output.Count("app area-caret") == 0);
}

// An area 5 holding "hello" at serial 1, and a log that starts anew.
void AnAreaHoldingHello(Rig &rig) {
  FocusedArea(rig);
  rig.output.SayAreaText("hello");
  Apply(rig.worker, SetAreaTextOf(1));
  Apply(rig.worker, app::Commit{});
  rig.output.ForgetLog();
}

// A change of area 5 made on the text of `after`: `!` at the end, the text
// of `serial`.
app::ChangeAreaText ExclaimedOn(std::uint32_t after, std::uint32_t serial) {
  app::ChangeAreaText change;
  change.window = 1;
  change.node = 5;
  change.serial = serial;
  change.after = after;
  change.start = 5;
  change.end = 5;
  change.text = "!";
  change.caret = 6;
  change.anchor = 6;
  return change;
}

// Covers: file-tracking R40, R45: the worker applies the change the toolkit
// made and tells the toolkit the area's shown part, with the serial of the
// text it holds; it answers a change it held with nothing.
void TestAChangeTheToolkitMadeIsAppliedAndTheViewportIsTold() {
  Rig rig;
  AnAreaHoldingHello(rig);
  Apply(rig.worker, ExclaimedOn(1, 2));
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("app area-refused") == 0);
  Expect(rig.output.Count("app area-set") == 0);
  const std::size_t told = rig.output.Index("app text-viewport 1 5");
  Expect(told < rig.output.Log().size());
  Expect(rig.output.Log().at(told).ends_with(" serial 2"));
}

// Covers: file-tracking R40: a change made on another text than the one the
// worker holds is left out and answered with nothing.
void TestAChangeMadeOnAnotherTextIsLeftOutAndNotAnswered() {
  Rig rig;
  AnAreaHoldingHello(rig);
  Expect(rig.worker.OnApp(ExclaimedOn(0, 2)).has_value());
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("app area-refused") == 0);
}

// Covers: file-tracking R40: a change outside the text is a problem of the
// app.
void TestAChangeOutsideTheTextIsAProblemOfTheApp() {
  Rig rig;
  AnAreaHoldingHello(rig);
  auto change = ExclaimedOn(1, 2);
  change.start = 9;
  change.end = 9;
  Expect(!rig.worker.OnApp(std::move(change)).has_value());
}

// Covers: file-tracking R40: the set's answer carries its serial.
void TestTheAnswerOfASetCarriesItsSerial() {
  Rig rig;
  FocusedArea(rig);
  rig.output.SayAreaText("hello");
  Apply(rig.worker, SetAreaTextOf(7));
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("app area-set 1 5 serial 7") == 1);
}

// ----- A text area's bounds through the worker (text-editor R11, R45).

// A text of `bytes` bytes of the same line over and over.
std::shared_ptr<const std::string> RepeatedLines(std::size_t bytes) {
  const std::string line = "the quick brown fox jumps over the lazy dog\n";
  std::string text;
  text.reserve(bytes);
  while (text.size() + line.size() <= bytes) {
    text += line;
  }
  return std::make_shared<const std::string>(std::move(text));
}

void SendKeyEvent(Rig &rig, std::uint32_t keysym, const std::string &text) {
  CoreKey(rig.worker, 1, keysym, text, true);
  CoreKey(rig.worker, 1, keysym, text, false);
}

// A press and its release in the text area, near its top.
void ClickInTheArea(Rig &rig) {
  CorePointer(rig.worker, 1, worker::PointerKind::kPress, worker::Button::kLeft,
              30, 10, 1000);
  CorePointer(rig.worker, 1, worker::PointerKind::kRelease,
              worker::Button::kLeft, 30, 10, 2000);
}

// The bytes shaped for the same keys, presses, scrolls and frames over a text
// of `bytes` bytes, with the app's connection full throughout.
std::size_t ShapedForTheSameEvents(std::size_t bytes) {
  Rig rig;
  MakeWindow(rig.worker);
  AddArea(rig.worker);
  rig.output.SayAreaTextShared(RepeatedLines(bytes));
  Apply(rig.worker, SetAreaTextOf(0));
  Apply(rig.worker, app::Commit{});
  LetTheBuffersGo(rig);
  FocusAndForget(rig);
  rig.output.SetAppRoom(0);
  rig.output.ForgetShaped();
  // Two changes of the toolkit's, a press, a scroll with the pointer over the
  // area, and undo.
  Apply(rig.worker, ExclaimedOn(0, 1));
  Apply(rig.worker, app::Commit{});
  Apply(rig.worker, ExclaimedOn(1, 2));
  Apply(rig.worker, app::Commit{});
  rig.output.Advance(100'000);
  rig.worker.OnTime();
  ClickInTheArea(rig);
  CoreScroll(rig.worker, 1, worker::ScrollSource::kWheel, -240);
  rig.output.Advance(300'000);
  rig.worker.OnTime();
  CoreKey(rig.worker, 1, 0xffeb, "", true);
  SendKeyEvent(rig, 0x7a, "");
  CoreKey(rig.worker, 1, 0xffeb, "", false);
  rig.output.Advance(300'000);
  rig.worker.OnTime();
  return rig.output.ShapedBytes();
}

// Covers: text-editor R45: what is laid out and shaped for typing, presses,
// scrolls and undo while the app's connection is full is the same in a text
// of 1 MiB and one of 128 MiB.
void TestTheBytesShapedForTheSameEventsAreEqualIn1MiBAnd128MiB() {
  const std::size_t small = ShapedForTheSameEvents(std::size_t{1} << 20);
  const std::size_t large = ShapedForTheSameEvents(std::size_t{128} << 20);
  Expect(small > 0);
  Expect(small == large);
}

// Covers: file-tracking R46: a text area of an app whose connection is full
// still scrolls with the wheel and blinks its caret, each in a frame of the
// worker's own.
void TestAHungAppsAreaStillScrollsAndBlinks() {
  Rig rig;
  MakeWindow(rig.worker);
  AddArea(rig.worker);
  const auto text = RepeatedLines(std::size_t{1} << 16);
  rig.output.SayAreaTextShared(text);
  auto set = SetAreaTextOf(0);
  set.text.bytes = text->size();
  Apply(rig.worker, std::move(set));
  Apply(rig.worker, app::Commit{});
  LetTheBuffersGo(rig);
  FocusAndForget(rig);
  // A click in the area focuses it.
  ClickInTheArea(rig);
  LetTheBuffersGo(rig);
  // The app's connection is full from here on.
  rig.output.SetAppRoom(0);
  std::size_t frames = rig.output.Count("core frame");
  CorePointer(rig.worker, 1, worker::PointerKind::kMotion,
              worker::Button::kLeft, 31, 11, 3000);
  CoreScroll(rig.worker, 1, worker::ScrollSource::kWheel, 240);
  rig.output.Advance(300'000);
  rig.worker.OnTime();
  Expect(rig.output.Count("core frame") > frames);
  LetTheBuffersGo(rig);
  frames = rig.output.Count("core frame");
  const auto deadline = rig.worker.NextDeadline();
  Expect(deadline.has_value());
  rig.output.Advance(deadline.value_or(0) - rig.output.Now());
  rig.worker.OnTime();
  Expect(rig.output.Count("core frame") == frames + 1);
}

void TestADestroyedWindowIsGoneAndItsBuffersAreDropped() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.output.ForgetLog();
  Apply(rig.worker, app::DestroyWindow{1});
  Apply(rig.worker, app::Commit{});
  Expect((rig.output.Log() == Log{"core window-gone 1", "drop 1", "drop 2"}));
}

void TestAWindowDestroyedAndMadeAgainIsGoneThenNewWithBuffersOfItsOwn() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.output.ForgetLog();
  Apply(rig.worker, app::DestroyWindow{1});
  Apply(rig.worker, NormalWindow(1, 120, 90, "again"));
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Index("core window-gone 1") <
         rig.output.Index("core window 1 \"again\" 120x90"));
  Expect(rig.output.Count("make 3 120x90") == 1);
  Expect(rig.output.Count("core frame 1 buffer 3") == 1);
}

void TestABufferThePortCannotMakeEndsTheWorker() {
  Rig rig;
  rig.output.FailBuffers(24);
  MakeWindow(rig.worker);
  Expect(rig.output.Count("exit 1") == 1);
}

void TestWhenTheAppEndsTheCoreIsToldAndTheWindowsStay() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.output.ForgetLog();
  rig.worker.OnAppGone();
  Expect(rig.output.Log() == Log{"core app-gone"});
  rig.worker.OnAppGone();
  Expect(rig.output.Count("core app-gone") == 1);
}

void TestAWorkerWithNoWindowAndNoAppExits() {
  Rig rig;
  rig.worker.OnAppGone();
  Expect(rig.output.Count("exit 0") == 1);
}

void TestAfterTheAppEndsACloseRemovesTheWindowAtOnceAndEndsTheWorker() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.worker.OnAppGone();
  CloseWindowOneAfterTheAppEnded(rig);
}

void TestAfterTheAppEndsSyncsAreStillAnsweredAndKeysAreNot() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.worker.OnAppGone();
  rig.output.ForgetLog();
  Expect(rig.worker.OnCore(worker::Sync{2}).has_value());
  CoreKey(rig.worker, 1, 0x61, "a", true);
  Expect(rig.worker.OnCore(worker::Focus{.window = 1, .focused = true})
             .has_value());
  Expect(rig.output.Log() == Log{"core synced 2"});
}

void TestAfterTheAppEndsAVariantStillRedrawsTheWindowsInFull() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.worker.OnAppGone();
  TurnDark(rig);
  Expect(rig.output.Count("core frame 1 buffer 2 [0,0 100x80]") == 1);
}

void TestAfterTheAppEndsItsMessagesChangeNothing() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.worker.OnAppGone();
  rig.output.ForgetLog();
  Expect(rig.worker.OnApp(app::Commit{}).has_value());
  Expect(rig.worker.OnApp(NormalWindow(2, 64, 64)).has_value());
  Expect(rig.output.Log().empty());
}

void TestWhatTheAppLeftUncommittedIsNeverShownWhenAWindowIsClosedAfter() {
  Rig rig;
  MakeWindow(rig.worker);
  // A window made and one destroyed, neither committed, then the app dies.
  Apply(rig.worker, NormalWindow(2, 64, 64));
  Apply(rig.worker, app::DestroyWindow{1});
  rig.worker.OnAppGone();
  CloseWindowOneAfterTheAppEnded(rig);
}

void TestACloseAfterTheAppEndedWithTheMostChangesPendingStillRemovesTheWindow() {
  Rig rig;
  MakeWindow(rig.worker);
  for (int change = 0; change < 4096; ++change) {
    auto box = Placed<app::SetBox>(0, 0, 0, 100, 80);
    Apply(rig.worker, box);
  }
  rig.worker.OnAppGone();
  rig.output.ForgetLog();
  Expect(rig.worker.OnCore(worker::Close{1}).has_value());
  Expect(rig.output.Count("core window-gone 1") == 1);
}

void TestNothingIsSentOnANewChannelUntilItsHandshakeIsDone() {
  Rig rig;
  MakeWindow(rig.worker);
  ReconnectUntilTheHandshake(rig);
  // The app goes on: a window made, a change to the first, a window gone.
  MakeWindow(rig.worker, 2, 64, 64);
  AddBox(rig.worker, 7);
  Apply(rig.worker, app::DestroyWindow{2});
  Apply(rig.worker, app::Commit{});
  rig.worker.OnAppGone();
  Expect(rig.output.Count("core ") == 0);
  Expect(rig.output.Count("buffer") == 0);
  Expect(rig.output.Count("draw") == 0);
  // The handshake ends: the windows that are there are told once, in full.
  Handshake(rig.worker, false, 256, 3, 3, false);
  Expect(rig.output.Count("core window 1 \"t\" 100x80") == 1);
  Expect(rig.output.Count("core window 2") == 0);
  Expect(rig.output.Count("core window-gone") == 0);
  Expect(rig.output.Count("core frame 1 buffer") == 1);
  Expect(rig.output.Count("core app-gone") == 1);
}

void TestAWindowMadeDuringANewChannelsHandshakeIsToldOnceAfterIt() {
  Rig rig;
  MakeWindow(rig.worker);
  ReconnectUntilTheHandshake(rig);
  MakeWindow(rig.worker, 2, 64, 64);
  Expect(rig.output.Count("core ") == 0);
  Handshake(rig.worker, false, 256, 3, 3, false);
  Expect(rig.output.Count("core window 1") == 1);
  Expect(rig.output.Count("core window 2 \"t\" 64x64") == 1);
  Expect(rig.output.Count("buffer 3 for 2") == 1);
  Expect(rig.output.Count("buffer 4 for 2") == 1);
  Expect(rig.output.Count("core frame 2 buffer") == 1);
}

void TestALostChannelKeepsTheWorkerAndANewOneStartsWithAHello() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.worker.OnChannelLost();
  rig.output.ForgetLog();
  rig.worker.OnReconnected();
  Expect(rig.output.Log() == Log{"core hello"});
  Expect(rig.worker.Ready());
}

void TestANewChannelsWindowsAreToldAgainWithTheirBuffersAndAFullFrame() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  rig.output.ForgetLog();
  Handshake(rig.worker, false);
  // The same scale: the buffers stay, are sent again and are released.
  Expect(rig.output.Count("make") == 0);
  Expect(rig.output.Count("drop") == 0);
  Expect(rig.output.Index("core window 1 \"t\" 100x80") <
         rig.output.Index("buffer 1 for 1"));
  Expect(rig.output.Index("buffer 2 for 1") < rig.output.Index("core frame"));
  Expect(rig.output.Count("core frame 1 buffer") == 1);
  Expect(rig.output.Count("draw") == 1);
}

void TestANewChannelAtAnotherScaleRemakesTheBuffersAtTheNewSize() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  rig.output.ForgetLog();
  Handshake(rig.worker, false, 512);
  Expect(rig.output.Count("drop 1") == 1);
  Expect(rig.output.Count("drop 2") == 1);
  Expect(rig.output.Count("make 3 200x160") == 1);
  Expect(rig.output.Count("make 4 200x160") == 1);
  Expect(rig.output.Count("core frame 1 buffer 3 [0,0 200x160]") == 1);
}

void TestANewChannelTellsTheCoreOfAnEndedAppAfterTheWindows() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.worker.OnAppGone();
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  rig.output.ForgetLog();
  Handshake(rig.worker, false);
  Expect(rig.output.Index("core frame") < rig.output.Index("core app-gone"));
  Expect(rig.output.Count("core app-gone") == 1);
}

void TestALostChannelDropsTheSyncItWasToAnswer() {
  Rig rig;
  MakeWindow(rig.worker);
  AddBox(rig.worker, 5);
  AddBox(rig.worker, 6);
  Expect(rig.worker.OnCore(worker::Sync{4}).has_value());
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  rig.output.ForgetLog();
  Handshake(rig.worker, false);
  Expect(rig.output.Count("core synced") == 0);
}

// A list of 1000 rows of 20 units in a box of 100 by 60, node 1 of window 1.
void AddList(Worker &worker) {
  Apply(worker, Added(1, app::NodeKind::kList));
  auto list = Placed<app::SetList>(1, 0, 0, 100, 60);
  list.rows = 1000;
  list.row_height = 20;
  Apply(worker, list);
  Apply(worker, app::Commit{});
}

// Covers: toolkit-demo R42, R48: the rows a list wants go to the app as a
// message, and the ping follows it.
void TestAListThatHoldsNoRowsAsksTheAppForThemBeforeThePing() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.output.ForgetLog();
  AddList(rig.worker);
  Expect(rig.output.Count("app rows-wanted 1 1 0-5") == 1);
  Expect(rig.output.Index("app rows-wanted") < rig.output.Index("app ping"));
}

// A `set-menu` of one item.
solibre::display::testing::Listed MenuOf(std::uint32_t menu, std::uint32_t item,
                                         const std::string &title = "File") {
  return {.head = app::SetMenu{.menu = menu, .title = title, .count = 0},
          .items = {app::MenuItem{
              .item = item, .title = "Item", .enabled = true, .shortcut = ""}}};
}

// Covers: desktop R22: the app menus are sent after the commit that changed
// them, `menus-begin`, a `menu` for each and `menus-end`.
void TestTheMenusAreSentAfterTheCommitThatChangedThem() {
  Rig rig;
  Apply(rig.worker, MenuOf(0, 1));
  Apply(rig.worker, MenuOf(1, 2, "Edit"));
  Apply(rig.worker, app::SetApp{true});
  Expect(rig.output.Count("core menus") == 0);
  Apply(rig.worker, app::Commit{});
  Expect((rig.output.Log() ==
          Log{"core menus-begin", "core menu 0 \"File\" 1 items",
              "core menu 1 \"Edit\" 1 items", "core menus-end 2 settings"}));
  // A commit that changes nothing in them sends nothing.
  rig.output.ForgetLog();
  Apply(rig.worker, MenuOf(1, 2, "Edit"));
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("core menus") == 0);
}

// Covers: toolkit-polish R46: an item's check goes to the core with its menu.
void TestAnItemsCheckIsSentToTheCoreWithItsMenu() {
  Rig rig;
  Apply(rig.worker,
        {.head = app::SetMenu{.menu = 0, .title = "Show", .count = 0},
         .items = {app::MenuItem{.item = 4,
                                 .title = "Grid",
                                 .enabled = true,
                                 .shortcut = "",
                                 .checkable = false,
                                 .checked = false},
                   app::MenuItem{.item = 5,
                                 .title = "Ruler",
                                 .enabled = true,
                                 .shortcut = "",
                                 .checkable = true,
                                 .checked = true},
                   app::MenuItem{.item = 6,
                                 .title = "Guides",
                                 .enabled = true,
                                 .shortcut = "",
                                 .checkable = true,
                                 .checked = false}}});
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("core menu 0 \"Show\" 3 items checks 1:on 2:off") ==
         1);
}

// Covers: file-tracking R42: a long menu goes to the core in batches of 32,
// none of its items cut.
void TestALongMenuIsSentToTheCoreInBatches() {
  Rig rig;
  std::vector<app::MenuItem> items;
  for (std::uint32_t item = 1; item <= 40; ++item) {
    items.push_back(
        {.item = item, .title = "Item", .enabled = true, .shortcut = ""});
  }
  Apply(rig.worker,
        {.head = app::SetMenu{.menu = 0, .title = "Long", .count = 0},
         .items = items});
  Apply(rig.worker, app::Commit{});
  using Batches = std::vector<std::pair<std::uint32_t, std::size_t>>;
  Expect((rig.output.MenuBatches() == Batches{{0, 32}, {0, 8}}));
  Expect(rig.output.Count("core menu 0 \"Long\" 40 items") == 1);
}

// Covers: file-tracking R42, R29: a submenu's list follows its menu's own.
void TestASubmenusListFollowsItsMenusOwn() {
  Rig rig;
  // The lists are written out: `Apply` turns a `set-menu` into one list.
  const auto send = [&](app::FromApp message) {
    Expect(rig.worker.OnApp(std::move(message)).has_value());
  };
  send(app::SetMenu{.menu = 0, .title = "File", .count = 1});
  send(app::MenuItems{.kind = 0,
                      .target = 0,
                      .list = 0,
                      .count = 1,
                      .items = {{.item = 5,
                                 .title = "Recent",
                                 .enabled = true,
                                 .shortcut = "",
                                 .checkable = false,
                                 .checked = false,
                                 .submenu = true}}});
  send(app::MenuItemsEnd{.kind = 0, .target = 0, .list = 0});
  send(app::MenuItems{
      .kind = 0,
      .target = 0,
      .list = 5,
      .count = 2,
      .items = {{.item = 6, .title = "A", .enabled = true, .shortcut = ""},
                {.item = 7, .title = "B", .enabled = true, .shortcut = ""}}});
  send(app::MenuItemsEnd{.kind = 0, .target = 0, .list = 5});
  send(app::Commit{});
  using Batches = std::vector<std::pair<std::uint32_t, std::size_t>>;
  Expect((rig.output.MenuBatches() == Batches{{0, 1}, {5, 2}}));
}

// Covers: desktop R22, R49: a transaction that breaks a Limits rule as a
// whole is a protocol error at its commit, and sends nothing.
void TestAMenuTransactionThatBreaksALimitIsAProtocolError() {
  Rig rig;
  Apply(rig.worker, MenuOf(0, 1));
  Apply(rig.worker, MenuOf(1, 1));
  Expect(!rig.worker.OnApp(app::Commit{}).has_value());
  Expect(rig.output.Count("core menus") == 0);
}

// Covers: desktop R22: a set that was never committed is never sent.
void TestMenusTheAppLeftUncommittedAreNeverSent() {
  Rig rig;
  Apply(rig.worker, MenuOf(0, 1));
  rig.worker.OnAppGone();
  Expect(rig.output.Count("core menus") == 0);
}

// Covers: desktop R22: the set goes again, whole, after a new core channel's
// handshake, and not while it runs.
void TestTheMenusAreSentAgainAfterANewChannelsHandshake() {
  Rig rig;
  Apply(rig.worker, MenuOf(0, 1));
  Apply(rig.worker, app::Commit{});
  ReconnectUntilTheHandshake(rig);
  Apply(rig.worker, MenuOf(0, 1, "New"));
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("core menus") == 0);
  Handshake(rig.worker, false, 256, 3, 3, false);
  Expect(rig.output.Count("core menus-begin") == 1);
  Expect(rig.output.Count("core menu 0 \"New\" 1 items") == 1);
  Expect(rig.output.Count("core menus-end 1") == 1);
}

// Covers: file-tracking R42: the core's `send-menus` makes the set go again.
void TestSendMenusMakesTheSetGoAgain() {
  Rig rig;
  Apply(rig.worker, MenuOf(0, 1));
  Apply(rig.worker, app::Commit{});
  rig.output.ForgetLog();
  Expect(rig.worker.OnCore(worker::SendMenus{}).has_value());
  Expect(rig.output.Count("core menus-begin") == 1);
  Expect(rig.output.Count("core menus-end 1") == 1);
}

// Covers: desktop R22: a set the channel refused part of stops at the first
// refusal, and goes again whole 16 ms later.
void TestARefusedMenuSetStopsAndGoesAgainWholeSixteenMillisecondsLater() {
  Rig rig;
  rig.output.SetCoreRoom(2);
  Apply(rig.worker, MenuOf(0, 1));
  Apply(rig.worker, MenuOf(1, 2, "Edit"));
  Apply(rig.worker, app::Commit{});
  Expect((rig.output.Log() ==
          Log{"core menus-begin", "core menu 0 \"File\" 1 items"}));
  Expect(rig.worker.NextDeadline().has_value());
  rig.output.ForgetLog();
  // Not before its time, whatever room the channel has.
  rig.output.SetCoreRoom(-1);
  rig.output.Advance(15000);
  rig.worker.OnTime();
  Expect(rig.output.Count("core menus") == 0);
  rig.output.Advance(1000);
  rig.worker.OnTime();
  Expect((rig.output.Log() ==
          Log{"core menus-begin", "core menu 0 \"File\" 1 items",
              "core menu 1 \"Edit\" 1 items", "core menus-end 2"}));
  Expect(!rig.worker.NextDeadline().has_value());
}

// Covers: desktop R22: a set refused again waits another 16 ms, and a later
// commit that changes the menus sends the new set whole at once.
void TestARefusedMenuSetIsTriedAgainAndANewSetReplacesIt() {
  Rig rig;
  rig.output.SetCoreRoom(0);
  Apply(rig.worker, MenuOf(0, 1));
  Apply(rig.worker, app::Commit{});
  rig.output.Advance(16000);
  rig.worker.OnTime();
  Expect(rig.output.Count("core menus") == 0);
  Expect(rig.worker.NextDeadline().has_value());
  rig.output.SetCoreRoom(-1);
  Apply(rig.worker, MenuOf(0, 1, "Other"));
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("core menus-begin") == 1);
  Expect(rig.output.Count("core menu 0 \"Other\" 1 items") == 1);
  Expect(!rig.worker.NextDeadline().has_value());
}

// ----- The environment and the desktop's windows (desktop R34, R35, R42).

bool Logged(const FakeWorkerOutput &output, const std::string &entry) {
  const Log &log = output.Log();
  return std::ranges::find(log, entry) != log.end();
}

// Whether a log line holds the text.
bool LoggedPart(const FakeWorkerOutput &output, const std::string &part) {
  return std::ranges::any_of(output.Log(), [&](const std::string &line) {
    return line.contains(part);
  });
}

void TestTheEnvironmentFollowsTheJoinWithTheScaleAndTheScreen() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker(output, unicode);
  Handshake(worker, true, 384);
  output.ForgetLog();
  Join(worker);
  Expect(Logged(output, "app environment 384 1920x1080"));
}

// The line the fake logs for the sample theme sent in `variant`, with its
// three fonts.
std::string ThemeLine(const std::string &variant) {
  return "app text-theme " + variant + " " +
         std::to_string(solibre::display::testing::SampleThemeText().size()) +
         " 3";
}

// Covers: file-tracking R44: the app is sent the theme and its fonts after the
// environment, as the join gives it, and again with a reconnect's theme.
void TestTheThemeAndItsFontsFollowTheEnvironmentOnTheJoin() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker(output, unicode);
  Handshake(worker, true, 384);
  output.ForgetLog();
  Join(worker);
  Expect(Logged(output, "app environment 384 1920x1080"));
  Expect(LoggedPart(output, ThemeLine("light")));
}

void TestAReconnectsThemeIsSentToTheApp() {
  Rig rig;
  rig.output.ForgetLog();
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  Handshake(rig.worker, false, 512, 3, 3, true, 0, 0, false, "", false, false,
            worker::ThemeVariant::kDark);
  Expect(LoggedPart(rig.output, ThemeLine("dark")));
}

void TestTheEnvironmentOfTheDesktopSaysSoAndNamesItsBundle() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker(output, unicode);
  Handshake(worker, true, 256, 3, 3, true, 1280, 720, true, "/b/desktop");
  output.ForgetLog();
  Join(worker);
  Expect(Logged(output, "app environment 256 1280x720 desktop /b/desktop"));
}

void TestANewScreenSizeIsSentOnAsANewEnvironment() {
  Rig rig;
  Expect(rig.worker.OnCore(worker::Screen{.width = 1024, .height = 768})
             .has_value());
  Expect(rig.output.Log() == Log{"app environment 256 1024x768"});
}

void TestANewScaleOnAReconnectIsSentOnAsANewEnvironment() {
  Rig rig;
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  Handshake(rig.worker, false, 512);
  Expect(Logged(rig.output, "app environment 512 1920x1080"));
}

void TestNoEnvironmentComesBeforeTheAppHasJoinedOrTheScreenIsKnown() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker(output, unicode);
  Handshake(worker, true, 256, 3, 3, true, 0, 0);
  Join(worker);
  Expect(!Logged(output, "app environment 256 1920x1080"));
  output.ForgetLog();
  Expect(
      worker.OnCore(worker::Screen{.width = 1920, .height = 1080}).has_value());
  Expect(output.Log() == Log{"app environment 256 1920x1080"});
}

// ----- The theme right and the variant (system-settings R7, R8, R28).

constexpr auto kDark = worker::ThemeVariant::kDark;
constexpr auto kLight = worker::ThemeVariant::kLight;

// A worker whose app holds the theme right, joined, with the core in `light`
// and the log forgotten.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain pair that the cases read.
struct ThemeRig {
  explicit ThemeRig(worker::ThemeVariant variant = kLight)
      : worker(output, unicode) {
    Handshake(worker, true, 256, 3, 3, true, 1920, 1080, false, "", false, true,
              variant);
    Join(worker);
    output.ForgetLog();
  }

  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Covers: system-settings R8: an app with the right is told the variant
// before its first environment, which says it holds the right.
void TestAnAppWithTheThemeRightIsToldTheVariantBeforeItsFirstEnvironment() {
  for (const auto variant : {kLight, kDark}) {
    FakeWorkerOutput output;
    FakeUnicode unicode;
    Worker worker(output, unicode);
    Handshake(worker, true, 256, 3, 3, true, 1920, 1080, false, "", false, true,
              variant);
    output.ForgetLog();
    Join(worker);
    Expect(output.Log() ==
           (Log{variant == kDark ? "app variant dark" : "app variant light",
                "app environment 256 1920x1080 theme",
                ThemeLine(variant == kDark ? "dark" : "light")}));
  }
}

// Covers: system-settings R8: no other connection is sent `variant`, and its
// environment says it holds no right.
void TestAnAppWithoutTheThemeRightIsNeverToldTheVariant() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker(output, unicode);
  Handshake(worker, true, 256, 3, 3, true, 1920, 1080, false, "", false, false,
            kDark);
  output.ForgetLog();
  Join(worker);
  Expect(output.Log() ==
         (Log{"app environment 256 1920x1080", ThemeLine("dark")}));
  output.ForgetLog();
  Expect(worker.OnCore(worker::Variant{.variant = kLight, .requested = false})
             .has_value());
  Expect(worker.OnCore(worker::Variant{.variant = kDark, .requested = true})
             .has_value());
  Expect(output.Count("app variant") == 0);
}

// Covers: system-settings R8: the variant waits for the first environment
// when the screen isn't known yet, and goes with it.
void TestTheVariantGoesWithTheEnvironmentThatWaitsForTheScreen() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker(output, unicode);
  Handshake(worker, true, 256, 3, 3, true, 0, 0, false, "", false, true,
            kLight);
  Join(worker);
  Expect(worker.OnCore(worker::Variant{.variant = kDark, .requested = false})
             .has_value());
  output.ForgetLog();
  Expect(
      worker.OnCore(worker::Screen{.width = 1920, .height = 1080}).has_value());
  Expect(output.Log() ==
         (Log{"app variant dark", "app environment 256 1920x1080 theme"}));
}

// Covers: system-settings R8: a `variant` the core didn't make for this
// worker's app, when it differs from the one the app knows, is told.
void TestAVariantThatIsNotRequestedAndDiffersIsToldToTheApp() {
  ThemeRig rig;
  Expect(
      rig.worker.OnCore(worker::Variant{.variant = kDark, .requested = false})
          .has_value());
  Expect(rig.output.Count("app variant dark") == 1);
  rig.output.ForgetLog();
  // The same again changes nothing for the app.
  Expect(
      rig.worker.OnCore(worker::Variant{.variant = kDark, .requested = false})
          .has_value());
  Expect(rig.output.Count("app variant") == 0);
  Expect(
      rig.worker.OnCore(worker::Variant{.variant = kLight, .requested = false})
          .has_value());
  Expect(rig.output.Count("app variant light") == 1);
}

// Covers: system-settings R8: no `variant` for a switch the app's own
// `set-variant` made, which the app asked for.
void TestTheVariantTheAppAskedForIsNotToldBack() {
  ThemeRig rig;
  Apply(rig.worker, app::SetVariant{app::ThemeVariant::kDark});
  Expect(rig.output.Count("core set-variant dark") == 1);
  Expect(rig.worker.OnCore(worker::Variant{.variant = kDark, .requested = true})
             .has_value());
  Expect(rig.output.Count("app variant") == 0);
  // A later switch that wasn't asked for is told.
  Expect(
      rig.worker.OnCore(worker::Variant{.variant = kLight, .requested = false})
          .has_value());
  Expect(rig.output.Count("app variant light") == 1);
}

// Covers: system-settings R8: two quick asks never flicker back as the
// core's answers arrive.
void TestTwoAsksInARowAreNeverToldBackWhenTheAnswersArrive() {
  ThemeRig rig;
  Apply(rig.worker, app::SetVariant{app::ThemeVariant::kDark});
  Apply(rig.worker, app::SetVariant{app::ThemeVariant::kLight});
  Expect(rig.worker.OnCore(worker::Variant{.variant = kDark, .requested = true})
             .has_value());
  Expect(
      rig.worker.OnCore(worker::Variant{.variant = kLight, .requested = true})
          .has_value());
  Expect(rig.output.Count("app variant") == 0);
}

// Covers: system-settings R8: a request a restarted core lost is corrected by
// the new channel's theme, in the variant it holds.
void TestANewChannelInAnotherVariantCorrectsALostRequest() {
  ThemeRig rig;
  // jscpd:ignore-start (each test sets up its own channel)
  Apply(rig.worker, app::SetVariant{app::ThemeVariant::kDark});
  rig.output.ForgetLog();
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  Handshake(rig.worker, false, 256, 3, 3, true, 1920, 1080, false, "", false,
            false, kLight);
  // jscpd:ignore-end
  Expect(rig.output.Count("app variant light") == 1);
}

// Covers: system-settings R8: a new channel in the variant the app knows
// tells it nothing.
void TestANewChannelInTheVariantTheAppKnowsTellsItNothing() {
  ThemeRig rig;
  Apply(rig.worker, app::SetVariant{app::ThemeVariant::kDark});
  // jscpd:ignore-start (each test sets up its own channel)
  Expect(rig.worker.OnCore(worker::Variant{.variant = kDark, .requested = true})
             .has_value());
  rig.output.ForgetLog();
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  Handshake(rig.worker, false, 256, 3, 3, true, 1920, 1080, false, "", false,
            false, kDark);
  // jscpd:ignore-end
  Expect(rig.output.Count("app variant") == 0);
}

// Covers: system-settings R8: while the app's connection is full, the outbox
// keeps the newest `variant` for it.
void TestAFullConnectionKeepsTheNewestVariantForTheApp() {
  ThemeRig rig;
  rig.output.SetAppRoom(0);
  Expect(
      rig.worker.OnCore(worker::Variant{.variant = kDark, .requested = false})
          .has_value());
  Expect(
      rig.worker.OnCore(worker::Variant{.variant = kLight, .requested = false})
          .has_value());
  Expect(
      rig.worker.OnCore(worker::Variant{.variant = kDark, .requested = false})
          .has_value());
  rig.output.SetAppRoom(-1);
  rig.worker.OnAppWritable();
  Expect(rig.output.Count("app variant") == 1);
  Expect(rig.output.Count("app variant dark") == 1);
}

// Covers: system-settings R7: a `set-variant` from an app that holds no right
// is the app's protocol error.
void TestASetVariantFromAnAppWithoutTheRightIsAProtocolError() {
  Rig rig;
  const auto problem =
      rig.worker.OnApp(app::SetVariant{app::ThemeVariant::kDark});
  Expect(!problem.has_value());
  Expect(rig.output.Count("core set-variant") == 0);
}

// ----- Opening documents and raising a window (text-editor R14 to R16).

// Covers: text-editor R14: the first environment says `opening` when the
// core's start did.
void TestTheFirstEnvironmentSaysOpeningWhenTheStartDid() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker(output, unicode);
  Handshake(worker, true, 256, 3, 3, true, 1920, 1080, false, "", true);
  output.ForgetLog();
  Join(worker);
  Expect(output.Log() ==
         (Log{"app environment 256 1920x1080 opening", ThemeLine("light")}));
  output.ForgetLog();
  Expect(
      worker.OnCore(worker::Screen{.width = 1024, .height = 768}).has_value());
  Expect(output.Log() == Log{"app environment 256 1024x768"});
}

// The log less the pings the events make due.
Log NoPings(Log log) {
  std::erase_if(log, [](const std::string &line) {
    return line.starts_with("app ping");
  });
  return log;
}

// Covers: text-editor R14, R15: an `open` that comes before the first
// environment is held, and the environment says `opening`.
void TestAnOpenBeforeTheFirstEnvironmentIsHeldAndSentAfterIt() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker(output, unicode);
  Handshake(worker, true, 256, 3, 3, true, 0, 0);
  Join(worker);
  output.ForgetLog();
  Expect(worker.OnCore(worker::Open{"/a"}).has_value());
  Expect(worker.OnCore(worker::Open{"/b"}).has_value());
  Expect(output.Log().empty());
  Expect(
      worker.OnCore(worker::Screen{.width = 1920, .height = 1080}).has_value());
  Expect(NoPings(output.Log()) == (Log{"app environment 256 1920x1080 opening",
                                       "app open /a", "app open /b"}));
}

// Covers: text-editor R15: at most 8 are held, a ninth dropped.
void TestANinthOpenBeforeTheFirstEnvironmentIsDropped() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker(output, unicode);
  Handshake(worker, true, 256, 3, 3, true, 0, 0);
  Join(worker);
  for (int i = 1; i <= 9; ++i) {
    Expect(worker.OnCore(worker::Open{"/" + std::to_string(i)}).has_value());
  }
  output.ForgetLog();
  Expect(
      worker.OnCore(worker::Screen{.width = 1920, .height = 1080}).has_value());
  Expect(output.Count("app open") == 8U);
  Expect(!Logged(output, "app open /9"));
}

// Covers: text-editor R14: after the environment an `open` goes at once, and
// is kept for a full connection like `picked`.
void TestAnOpenAfterTheEnvironmentGoesAtOnceOrWaitsForAFullConnection() {
  Rig rig;
  Expect(rig.worker.OnCore(worker::Open{"/c"}).has_value());
  Expect(Logged(rig.output, "app open /c"));
  rig.output.ForgetLog();
  rig.output.SetAppRoom(0);
  Expect(rig.worker.OnCore(worker::Open{"/d"}).has_value());
  Expect(rig.worker.WantsAppWritable());
  rig.output.SetAppRoom(-1);
  rig.worker.OnAppWritable();
  Expect(Logged(rig.output, "app open /d"));
}

// Covers: text-editor R14: any app but the desktop may ask to open a path,
// which goes to the core.
void TestAnOpenDocumentGoesToTheCore() {
  Rig rig;
  Apply(rig.worker, app::OpenDocument{"/home/a.txt"});
  Expect(rig.output.Log() == Log{"core open-document /home/a.txt"});
}

// Covers: text-editor R14: a path that isn't absolute, or the desktop's own
// request, is a protocol error.
void TestAnOpenDocumentOfARelativePathOrFromTheDesktopIsAProblem() {
  Rig rig;
  Expect(!rig.worker.OnApp(app::OpenDocument{"a.txt"}).has_value());
  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker desktop(output, unicode);
  Handshake(desktop, true, 256, 3, 3, true, 1920, 1080, true, "/b/desktop");
  Join(desktop);
  Expect(!desktop.OnApp(app::OpenDocument{"/a.txt"}).has_value());
}

// Covers: text-editor R16: an app raises its own normal window, and no other.
void TestAnAppRaisesItsOwnNormalWindowOnly() {
  Rig rig;
  MakeWindow(rig.worker);
  Apply(rig.worker, app::RaiseWindow{1});
  Expect(rig.output.Log().back() == "core raise-window 1");
  rig.output.ForgetLog();
  Expect(!rig.worker.OnApp(app::RaiseWindow{9}).has_value());
  Expect(rig.output.Log().empty());
}

// The creation of the bar, window 1, 1920 by 28, titled `title` at (x, y).
app::CreateWindow BarWindow(std::string title, int x = 0, int y = 0) {
  return {.window = 1,
          .title = std::move(title),
          .width = 1920,
          .height = 28,
          .min_width = 64,
          .min_height = 64,
          .resizable = false,
          .kind = app::WindowKind::kBar,
          .x = x,
          .y = y,
          .anchor = -1};
}

void TestOnlyTheDesktopMakesWindowsOfTheDesktopsKinds() {
  Rig rig;
  const auto problem = rig.worker.OnApp(BarWindow("t"));
  Expect(!problem.has_value());
}

// A desktop worker with its first handshake done and the app joined.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain triple that the cases read.
struct DesktopRig {
  DesktopRig() : worker(output, unicode) {
    Handshake(worker, true, 256, 3, 3, true, 1920, 1080, true, "/b/desktop");
    Join(worker);
    output.ForgetLog();
  }

  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestTheCoreIsToldAWindowsKindAndPlace() {
  DesktopRig rig;
  Apply(rig.worker, BarWindow("t", 4, 5));
  Apply(rig.worker, app::Commit{});
  Expect(Logged(rig.output, "core window 1 \"t\" 1920x28 bar at 4,5"));
}

// The desktop's bar, 1920 by 28, holding a title (node 3) at 100, 0 of 60 by
// 28.
void MakeABar(Worker &worker) {
  Apply(worker, BarWindow("bar"));
  Apply(worker, Added(3, app::NodeKind::kBox));
  Apply(worker, Placed<app::SetBox>(3, 100, 0, 60, 28));
  Apply(worker, app::Commit{});
}

// A fitted menu 2 anchored to the bar's title, with no item yet.
app::CreateWindow AnchoredMenu() {
  return app::CreateWindow{.window = 2,
                           .title = "menu",
                           .width = 0,
                           .height = 0,
                           .min_width = 64,
                           .min_height = 64,
                           .resizable = false,
                           .kind = app::WindowKind::kMenu,
                           .x = 7,
                           .y = 7,
                           .anchor = 3};
}

// The bar and the menu anchored to it, built from its three items (R27).
void MakeABarAndAnAnchoredMenu(Worker &worker) {
  MakeABar(worker);
  Apply(worker,
        {.head = AnchoredMenu(),
         .items = {
             {.item = 7, .title = "Open", .enabled = true, .shortcut = ""},
             {.item = 0, .title = "", .enabled = true, .shortcut = ""},
             {.item = 8, .title = "Quit", .enabled = true, .shortcut = ""}}});
  Apply(worker, app::Commit{});
}

void TestAnAnchoredMenuIsFittedAndPlacedBelowItsAnchorInTheBar() {
  DesktopRig rig;
  MakeABarAndAnAnchoredMenu(rig.worker);
  Expect(LoggedPart(rig.output, "core window 2 \"menu\" "));
  Expect(LoggedPart(rig.output, " menu at 100,28"));
}

// Covers: file-tracking R43: a menu-bar menu taller than the screen below the
// bar, at 28, is as high as that room.
void TestAMenuTallerThanTheScreenIsAsHighAsItsRoom() {
  DesktopRig rig;
  MakeABar(rig.worker);
  solibre::display::testing::Listed menu{.head = AnchoredMenu(), .items = {}};
  for (std::uint32_t i = 0; i < 100; ++i) {
    menu.items.push_back({.item = i + 1,
                          .title = "Item " + std::to_string(i),
                          .enabled = true,
                          .shortcut = ""});
  }
  Apply(rig.worker, menu);
  Apply(rig.worker, app::Commit{});
  const auto &windows = rig.output.SentWindows();
  Expect(!windows.empty());
  if (windows.empty()) {
    return;
  }
  Expect(windows.back().window == 2);
  Expect(windows.back().height == 1080 - 28);
}

void TestAMenuStaysWhereItWasMadeWhenItsAnchorMovesAfterwards() {
  DesktopRig rig;
  MakeABarAndAnAnchoredMenu(rig.worker);
  rig.output.ForgetLog();
  Apply(rig.worker, Placed<app::SetBox>(3, 300, 0, 60, 28));
  Apply(rig.worker, app::Commit{});
  for (const std::string &entry : rig.output.Log()) {
    Expect(!entry.starts_with("core window "));
  }
}

// The log without the pings that follow what the app is sent (R48).
Log WithoutPings(const Log &log) {
  Log kept;
  for (const std::string &entry : log) {
    if (!entry.starts_with("app ping")) {
      kept.push_back(entry);
    }
  }
  return kept;
}

// Covers: desktop R27, R33, R34: the core's desktop messages reach the
// desktop as the app interface's.
void TestTheCoresDesktopMessagesReachTheDesktop() {
  DesktopRig rig;
  Expect(rig.worker
             .OnCore(worker::FoundApp{.app = 0,
                                      .count = 2,
                                      .id = "org.a.0",
                                      .name = "App 0",
                                      .bundle = "/a0",
                                      .icon = ""})
             .has_value());
  Expect(rig.worker
             .OnCore(worker::AppState{
                 .app = 0, .state = worker::RunState::kRunning, .windows = 1})
             .has_value());
  Expect(rig.worker.OnCore(worker::FocusedApp{.app = 0, .settings = true})
             .has_value());
  Expect(
      rig.worker
          .OnCore(worker::FocusedMenu{.menu = 0, .title = "File", .count = {}})
          .has_value());
  Expect(rig.worker.OnCore(worker::FocusedMenusEnd{}).has_value());
  Expect(rig.worker.OnCore(worker::Dismiss{}).has_value());
  Expect(WithoutPings(rig.output.Log()) ==
         (Log{"app found-app 0 of 2 org.a.0", "app app-state 0 running 1",
              "app focused-app 0 settings", "app focused-menu 0 File",
              "app focused-menus-end", "app dismiss"}));
}

// Gives the desktop, whose connection is full, a focused set too long to keep.
void GiveAFocusedSetTooLongToKeep(DesktopRig &rig) {
  rig.output.SetAppRoom(0);
  Expect(rig.worker.OnCore(worker::FocusedApp{.app = 0, .settings = false})
             .has_value());
  Expect(rig.worker
             .OnCore(
                 worker::FocusedMenu{.menu = 0, .title = "File", .count = 2000})
             .has_value());
  for (int batch = 0; batch < 2000; ++batch) {
    Expect(rig.worker
               .OnCore(worker::FocusedMenuItems{
                   .target = 0, .list = 0, .count = 2000, .items = {}})
               .has_value());
  }
}

// Covers: file-tracking R42: a focused set dropped for a full connection is
// asked for again, once the connection has taken what is kept, and once.
void TestTheDesktopsDroppedFocusedSetIsAskedForAgainOnceItsConnectionDrains() {
  DesktopRig rig;
  GiveAFocusedSetTooLongToKeep(rig);
  Expect(rig.worker.WantsAppWritable());
  Expect(rig.output.Count("core menus-dropped") == 0);
  rig.output.SetAppRoom(-1);
  rig.worker.OnAppWritable();
  Expect(rig.output.Count("core menus-dropped") == 1);
  rig.worker.OnAppWritable();
  Expect(rig.output.Count("core menus-dropped") == 1);
  Expect(!rig.worker.WantsAppWritable());
}

// Covers: file-tracking R42: a `menus-dropped` the core's channel refuses is
// sent again 16 ms later.
void TestARefusedMenusDroppedIsSentAgainSixteenMillisecondsLater() {
  DesktopRig rig;
  rig.output.SetCoreRoom(0);
  GiveAFocusedSetTooLongToKeep(rig);
  rig.output.SetAppRoom(-1);
  const std::int64_t refused = rig.output.Now();
  rig.worker.OnAppWritable();
  Expect(rig.output.Count("core menus-dropped") == 0);
  Expect(rig.worker.NextDeadline() ==
         std::optional<std::int64_t>(refused + 16000));
  rig.output.SetCoreRoom(-1);
  rig.output.Advance(15000);
  rig.worker.OnTime();
  Expect(rig.output.Count("core menus-dropped") == 0);
  rig.output.Advance(1000);
  rig.worker.OnTime();
  Expect(rig.output.Count("core menus-dropped") == 1);
}

// Covers: file-tracking R42: a `menus-dropped` waiting to be sent again is not
// sent once the app is gone.
void TestARetryOfMenusDroppedIsNotSentOnceTheAppIsGone() {
  DesktopRig rig;
  rig.output.SetCoreRoom(0);
  GiveAFocusedSetTooLongToKeep(rig);
  rig.output.SetAppRoom(-1);
  rig.worker.OnAppWritable();
  rig.worker.OnAppGone();
  rig.output.SetCoreRoom(-1);
  rig.output.Advance(16000);
  rig.worker.OnTime();
  Expect(rig.output.Count("core menus-dropped") == 0);
}

// Covers: desktop R28, R39: the desktop's requests reach the core.
void TestTheDesktopsRequestsReachTheCore() {
  DesktopRig rig;
  Apply(rig.worker, app::Activate{1});
  Apply(rig.worker, app::QuitApp{2});
  Apply(rig.worker, app::OpenSettings{3});
  Apply(rig.worker, app::Pick{.app = 4, .item = 50});
  Apply(rig.worker, app::RaiseWindow{6});
  Expect(rig.output.Log() ==
         (Log{"core activate 1", "core quit-app 2", "core open-settings 3",
              "core pick 4 50", "core raise-window 6"}));
}

// Covers: desktop R28: any app is sent `quit`, `reopen`, `settings` and
// `picked`, and the app that is not responding gets them when it can.
void TestAnAppIsSentTheCoresQuitReopenSettingsAndPicked() {
  Rig rig;
  Apply(rig.worker, MenuOf(0, 9));
  Apply(rig.worker, app::Commit{});
  rig.output.ForgetLog();
  Expect(rig.worker.OnCore(worker::Quit{}).has_value());
  Expect(rig.worker.OnCore(worker::Reopen{}).has_value());
  Expect(rig.worker.OnCore(worker::Settings{}).has_value());
  Expect(rig.worker.OnCore(worker::Picked{9}).has_value());
  Expect(WithoutPings(rig.output.Log()) ==
         (Log{"app quit", "app reopen", "app settings", "app picked 9"}));
}

void TestAPickedIsKeptWhileTheAppsConnectionIsFull() {
  Rig rig;
  Apply(rig.worker, MenuOf(0, 9));
  Apply(rig.worker, app::Commit{});
  rig.output.ForgetLog();
  rig.output.SetAppRoom(0);
  Expect(rig.worker.OnCore(worker::Picked{9}).has_value());
  Expect(rig.output.Log().empty());
  Expect(rig.worker.WantsAppWritable());
  rig.output.SetAppRoom(-1);
  rig.worker.OnAppWritable();
  Expect(WithoutPings(rig.output.Log()) == Log{"app picked 9"});
  Expect(!rig.worker.WantsAppWritable());
}

// Covers: file-tracking R42: a pick of an item the app's menus don't hold, or
// hold disabled, is dropped.
void TestAPickedOfAnItemNotHeldIsDropped() {
  Rig rig;
  Apply(rig.worker, MenuOf(0, 9));
  Apply(rig.worker,
        {.head = app::SetMenu{.menu = 1, .title = "Edit", .count = 0},
         .items = {app::MenuItem{
             .item = 7, .title = "Off", .enabled = false, .shortcut = ""}}});
  Apply(rig.worker, app::Commit{});
  rig.output.ForgetLog();
  Expect(rig.worker.OnCore(worker::Picked{8}).has_value());
  Expect(rig.worker.OnCore(worker::Picked{7}).has_value());
  Expect(WithoutPings(rig.output.Log()).empty());
  Expect(rig.worker.OnCore(worker::Picked{9}).has_value());
  Expect(WithoutPings(rig.output.Log()) == Log{"app picked 9"});
}

// Covers: desktop R34: an app that is not the desktop sends no request of the
// desktop's, and is sent none of its messages.
void TestAnAppThatIsNotTheDesktopHasNoDesktopMessages() {
  Rig rig;
  const auto request = rig.worker.OnApp(app::Activate{0});
  Expect(!request.has_value());
  Expect(request.error().contains("not the desktop"));
  const auto sent = rig.worker.OnCore(worker::Dismiss{});
  Expect(!sent.has_value());
  Expect(rig.output.Log().empty());
}

// ----- Pop-up menus (toolkit-parts R24 to R27).

using Items = std::vector<app::MenuItem>;

Items PopUpItems() {
  return {{.item = 7, .title = "Copy", .enabled = true, .shortcut = "Super+C"},
          {.item = 0, .title = "", .enabled = true, .shortcut = ""},
          {.item = 8, .title = "Paste", .enabled = true, .shortcut = ""}};
}

solibre::display::testing::Listed PopUpBelow(std::uint32_t pop_up,
                                             std::uint32_t owner,
                                             std::int32_t anchor) {
  return {.head = app::OpenPopUp{.pop_up = pop_up,
                                 .owner = owner,
                                 .anchor = anchor,
                                 .x = 0,
                                 .y = 0,
                                 .beside = -1,
                                 .count = 0},
          .items = PopUpItems()};
}

// Window 1's pop-up 5 of `items` at (12, 34), with no anchor.
solibre::display::testing::Listed PopUpAtTwelveThirtyFour(Items items) {
  return {.head = app::OpenPopUp{.pop_up = 5,
                                 .owner = 1,
                                 .anchor = -1,
                                 .x = 12,
                                 .y = 34,
                                 .beside = -1,
                                 .count = 0},
          .items = std::move(items)};
}

// A window 1 with a button, node 6, from (40, 10) of 30 by 20, that has the
// keyboard focus.
void FocusedOwner(Rig &rig) {
  AddButtonAndField(rig);
  FocusTheWindow(rig);
  rig.output.ForgetLog();
}

// The focused owner's pop-up 5 below its button is open, and the log starts
// anew.
void OpenAPopUp(Rig &rig) {
  FocusedOwner(rig);
  Apply(rig.worker, PopUpBelow(5, 1, 6));
  rig.output.ForgetLog();
}

// Covers: toolkit-parts R24, R26: a pop-up is placed below its anchor, from
// its owner's content, and is owned by it.
void TestAPopUpIsPlacedBelowItsAnchorAndOwnedByItsWindow() {
  Rig rig;
  FocusedOwner(rig);
  Apply(rig.worker, PopUpBelow(5, 1, 6));
  Expect(LoggedPart(rig.output, "core window 5 \"\" "));
  Expect(LoggedPart(rig.output, " pop-up at 40,30 buttons 0 owner 1"));
}

// Covers: toolkit-parts R24: a pop-up at a point is at it.
void TestAPopUpAtAPointIsAtThePoint() {
  Rig rig;
  FocusedOwner(rig);
  Apply(rig.worker, PopUpAtTwelveThirtyFour(PopUpItems()));
  Expect(LoggedPart(rig.output, " pop-up at 12,34 buttons 0 owner 1"));
}

// A pop-up of 100 items, titled "Item 0" on.
Items ManyPopUpItems() {
  Items items;
  for (std::uint32_t i = 0; i < 100; ++i) {
    items.push_back({.item = i + 1,
                     .title = "Item " + std::to_string(i),
                     .enabled = true,
                     .shortcut = ""});
  }
  return items;
}

// The focused owner's pop-up 5 of 100 items, at 12, 34, is open.
void OpenATallPopUp(Rig &rig) {
  FocusedOwner(rig);
  Apply(rig.worker, PopUpAtTwelveThirtyFour(ManyPopUpItems()));
}

// Covers: file-tracking R43: a pop-up taller than the screen below its top is
// as high as that room, which is 1,080 less 34.
void TestAPopUpTallerThanTheScreenIsAsHighAsItsRoom() {
  Rig rig;
  OpenATallPopUp(rig);
  const auto &windows = rig.output.SentWindows();
  Expect(!windows.empty());
  if (windows.empty()) {
    return;
  }
  Expect(windows.back().window == 5);
  Expect(windows.back().height == 1080 - 34);
}

// Whether the encoder takes every `window` message the core channel took, as
// the real port sends only those on.
bool EveryWindowEncodes(const FakeWorkerOutput &output) {
  return std::ranges::all_of(
      output.SentWindows(),
      [](const worker::Window &window) { return Encode(window).has_value(); });
}

// The focused owner's pop-up 5 of one item, Copy, at 12, 34, is open.
void OpenACopyPopUp(Rig &rig) {
  FocusedOwner(rig);
  Apply(rig.worker,
        PopUpAtTwelveThirtyFour(
            {{.item = 7, .title = "Copy", .enabled = true, .shortcut = ""}}));
}

// Covers: debug-popup-kills-worker R1: a pop-up's window message is one the
// encoder takes.
void TestAPopUpsWindowMessageIsOneTheEncoderTakes() {
  Rig rig;
  OpenACopyPopUp(rig);
  Expect(LoggedPart(rig.output, "core window 5 \"\" "));
  Expect(EveryWindowEncodes(rig.output));
}

// The protocol's least window height; a pop-up of one item is less.
constexpr int kLeastWindowHeight = 64;

// Covers: debug-popup-kills-worker R3: a pop-up smaller than the protocol's
// least keeps the size its items need.
void TestAPopUpSmallerThanTheMinimumKeepsTheSizeItsItemsNeed() {
  Rig rig;
  OpenACopyPopUp(rig);
  const auto &windows = rig.output.SentWindows();
  Expect(!windows.empty());
  if (windows.empty()) {
    return;
  }
  const worker::Window &pop_up = windows.back();
  Expect(pop_up.window == 5);
  Expect(pop_up.height > 0 && pop_up.height < kLeastWindowHeight);
}

// Covers: debug-popup-kills-worker R2: a pop-up below a button is one the
// encoder takes too.
void TestAPopUpBelowAButtonIsOneTheEncoderTakes() {
  Rig rig;
  FocusedOwner(rig);
  Apply(rig.worker, PopUpBelow(5, 1, 6));
  Expect(rig.output.Count("core window 5") == 1);
  Expect(EveryWindowEncodes(rig.output));
}

// Covers: debug-popup-kills-worker R5: a pop-up opened and closed 5 times
// keeps the worker, and each of its windows is one the encoder takes.
void TestAPopUpOpenedAndClosedFiveTimesKeepsTheWorker() {
  Rig rig;
  FocusedOwner(rig);
  for (std::uint32_t pop_up = 5; pop_up < 10; ++pop_up) {
    Apply(rig.worker, PopUpBelow(pop_up, 1, 6));
    Expect(rig.worker.OnCore(worker::Close{pop_up}).has_value());
  }
  Expect(rig.output.Count("core window ") == 5);
  Expect(rig.output.Count("core window-gone ") == 5);
  Expect(rig.output.Count("exit") == 0);
  Expect(EveryWindowEncodes(rig.output));
}

// A button, node 8, at (x, y) of 30 by 20, and a pop-up below it, with the log
// forgotten before.
void OpenPopUpBelowAButtonAt(Rig &rig, int x, int y) {
  Apply(rig.worker, Added(8, app::NodeKind::kButton));
  auto button = Placed<app::SetButton>(8, x, y, 30, 20);
  button.item.enabled = true;
  Apply(rig.worker, button);
  Apply(rig.worker, app::Commit{});
  rig.output.ForgetLog();
  Apply(rig.worker, PopUpBelow(5, 1, 8));
}

// Covers: debug-popup-kills-worker R4: a pop-up below a widget above the
// window's top opens at the top, and its window message is one the encoder
// takes.
void TestAPopUpBelowAWidgetAboveTheTopOpensAtTheTop() {
  Rig rig;
  FocusedOwner(rig);
  OpenPopUpBelowAButtonAt(rig, 12, -40);
  Expect(LoggedPart(rig.output, " pop-up at 12,0 buttons 0 owner 1"));
  Expect(EveryWindowEncodes(rig.output));
}

// Covers: debug-popup-kills-worker R4: a pop-up below a widget left of the
// window's content opens at the left, and its window message is one the
// encoder takes.
void TestAPopUpBelowAWidgetLeftOfTheWindowOpensAtTheLeft() {
  Rig rig;
  FocusedOwner(rig);
  OpenPopUpBelowAButtonAt(rig, -40, 10);
  Expect(LoggedPart(rig.output, " pop-up at 0,30 buttons 0 owner 1"));
  Expect(EveryWindowEncodes(rig.output));
}

// A button 8 at (60, y) of 30 by 20, and pop-up 6 opened at it beside button 6,
// which is at (40, 10) of 30 by 20, with the log forgotten before.
void OpenPopUpBesideButtonSix(Rig &rig, int y) {
  OpenPopUpBelowAButtonAt(rig, 60, y);
  Expect(rig.worker.OnCore(worker::Close{5}).has_value());
  rig.output.ForgetLog();
  auto open = PopUpBelow(6, 1, 8);
  std::get<app::OpenPopUp>(open.head).beside = 6;
  Apply(rig.worker, open);
}

// Covers: toolkit-showcase R17: a pop-up with `beside` set opens 4 units after
// that node's trailing edge, its top at the anchor's.
void TestAPopUpBesideANodeOpensAfterItAtTheAnchorsTop() {
  Rig rig;
  FocusedOwner(rig);
  OpenPopUpBesideButtonSix(rig, 50);
  Expect(LoggedPart(rig.output, " pop-up at 74,50 buttons 0 owner 1"));
}

// Covers: toolkit-showcase R17: a pop-up beside a node, with an anchor above
// the window's top, opens at the top, never below 0.
void TestAPopUpBesideANodeAboveTheTopOpensAtTheTop() {
  Rig rig;
  FocusedOwner(rig);
  OpenPopUpBesideButtonSix(rig, -40);
  Expect(LoggedPart(rig.output, " pop-up at 74,0 buttons 0 owner 1"));
}

// Covers: toolkit-showcase R17: a pop-up below a node of a scrolled pane opens
// below the node where it is shown, not where the layout puts it.
void TestAPopUpBelowANodeOfAScrolledPaneOpensBelowItWhereItIsShown() {
  Rig rig;
  MakeWindow(rig.worker);
  Apply(rig.worker, Added(8, app::NodeKind::kScroll));
  Apply(rig.worker, Placed<app::SetScroll>(8, 0, 0, 100, 80));
  Apply(rig.worker, Added(9, app::NodeKind::kBox, 8));
  Apply(rig.worker, Placed<app::SetBox>(9, 0, 0, 100, 400));
  Apply(rig.worker, Added(10, app::NodeKind::kButton, 9));
  auto button = Placed<app::SetButton>(10, 5, 150, 30, 20);
  button.item.enabled = true;
  Apply(rig.worker, button);
  Apply(rig.worker, app::Commit{});
  LetTheBuffersGo(rig);
  PointerAtFiftyThirty(rig);
  CoreScroll(rig.worker, 1, worker::ScrollSource::kFinger, 100 * 256);
  FocusTheWindow(rig);
  rig.output.ForgetLog();
  Apply(rig.worker, PopUpBelow(5, 1, 10));
  // The button is shown at y 50 to 70, not 150 to 170.
  Expect(LoggedPart(rig.output, " pop-up at 5,70 buttons 0 owner 1"));
}

// The encoder refuses every window message from now on.
void RefuseWindowMessages(Rig &rig) {
  rig.output.RefuseWindows("window: min-width out of range");
}

// The channel is lost and made again, with its log forgotten, and the handshake
// at `scale` is made with the encoder refusing window messages or not.
void ReshowOnANewChannel(Rig &rig, std::uint32_t scale, bool refuse) {
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  rig.output.ForgetLog();
  if (refuse) {
    RefuseWindowMessages(rig);
  }
  Handshake(rig.worker, false, scale);
}

// Covers: canvas-slider R10: what is kept for a window the encoder refuses when
// it is shown again on a new channel is dropped.
void TestARefusedWindowsKeptBoxEventsAreDropped() {
  Rig rig;
  PressABox(rig, 0);
  ReshowOnANewChannel(rig, 256, true);
  DrainTheApp(rig);
  Expect(rig.output.Count("app box-pointer") == 0);
}

// Pop-up 5 was never shown to the core, the app was answered none, and the
// worker is still running.
void ExpectPopUpFiveForgotten(const Rig &rig) {
  Expect(rig.output.Count("core window 5") == 0);
  Expect(rig.output.Count("core frame 5") == 0);
  Expect(rig.output.Count("buffer ") == 0);
  Expect(rig.output.Count("app pop-up-answer 5 0") == 1);
  Expect(rig.output.Count("exit") == 0);
}

// Covers: debug-popup-kills-worker R7: a pop-up whose window message the
// encoder refuses is forgotten: no buffer for it, the app is answered none at
// once, and the worker goes on.
void TestAPopUpWhoseWindowIsRefusedIsForgottenAndAnsweredNone() {
  Rig rig;
  FocusedOwner(rig);
  RefuseWindowMessages(rig);
  Apply(rig.worker, PopUpBelow(5, 1, 6));
  Expect(rig.output.Count("buffer ") == 0);
  ExpectPopUpFiveForgotten(rig);
}

// Covers: debug-popup-kills-worker R7: a pop-up whose window message the
// encoder refuses when the window is shown again on a new channel is
// forgotten there too: no buffer or frame for it, and the app is answered
// none.
void TestAPopUpRefusedWhenShownAgainOnANewChannelIsForgotten() {
  Rig rig;
  FocusedOwner(rig);
  Apply(rig.worker, PopUpBelow(5, 1, 6));
  ReshowOnANewChannel(rig, 256, true);
  ExpectPopUpFiveForgotten(rig);
}

// Covers: debug-popup-kills-worker R7: the same on a new channel with another
// scale, where the buffers are made again: none is announced.
void TestAPopUpRefusedWhenShownAgainAtANewScaleIsForgotten() {
  Rig rig;
  FocusedOwner(rig);
  Apply(rig.worker, PopUpBelow(5, 1, 6));
  ReshowOnANewChannel(rig, 512, true);
  ExpectPopUpFiveForgotten(rig);
}

// Covers: debug-popup-kills-worker R7: a refused window that is not a pop-up
// menu is forgotten and the app is told nothing.
void TestARefusedWindowThatIsNotAPopUpIsForgottenAndTheAppToldNothing() {
  // What the app hears of a handshake that refuses nothing.
  Rig accepted;
  MakeWindow(accepted.worker);
  ReshowOnANewChannel(accepted, 256, false);

  Rig rig;
  MakeWindow(rig.worker);
  ReshowOnANewChannel(rig, 256, true);
  Expect(rig.output.Count("core window 1") == 0);
  Expect(rig.output.Count("core frame 1") == 0);
  Expect(rig.output.Count("app pop-up-answer") == 0);
  Expect(rig.output.Count("app ") == accepted.output.Count("app "));
}

// Covers: debug-popup-kills-worker R7: after a refused pop-up the worker
// takes the next one whose window is accepted.
void TestAPopUpAfterARefusedOneIsShown() {
  Rig rig;
  FocusedOwner(rig);
  RefuseWindowMessages(rig);
  Apply(rig.worker, PopUpBelow(5, 1, 6));
  rig.output.RefuseWindows("");
  Apply(rig.worker, PopUpBelow(7, 1, 6));
  Expect(rig.output.Count("core window 7") == 1);
}

// Covers: debug-popup-kills-worker R8: a menu set the encoder refuses is not
// sent again until the menus change.
void TestARefusedMenuSetIsNotSentAgainUntilTheMenusChange() {
  Rig rig;
  rig.output.RefuseMenuMessages("menu: title out of range");
  Apply(rig.worker, MenuOf(0, 1));
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.MenuRefusals() == 1);
  Expect(!rig.worker.NextDeadline().has_value());
  rig.output.Advance(1000000);
  rig.worker.OnTime();
  Expect(rig.output.MenuRefusals() == 1);
  rig.output.RefuseMenuMessages("");
  Apply(rig.worker, MenuOf(0, 1, "Other"));
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("core menus-begin") == 1);
}

// Covers: toolkit-parts R26: a pop-up shown while its owner has not the
// keyboard focus is closed at once, answering none, and shows nothing.
void TestAPopUpOfAWindowWithoutTheFocusAnswersNoneAtOnce() {
  Rig rig;
  AddButtonAndField(rig);
  Apply(rig.worker, PopUpBelow(5, 1, 6));
  Expect(rig.output.Count("app pop-up-answer 5 0") == 1);
  Expect(rig.output.Count("core window 5") == 0);
}

// Covers: toolkit-parts R14, R25: a second pop-up closes the first, answering
// none, and shows.
void TestASecondPopUpClosesTheFirstAnsweringNone() {
  Rig rig;
  FocusedOwner(rig);
  Apply(rig.worker, PopUpBelow(5, 1, 6));
  Apply(rig.worker, PopUpBelow(7, 1, 6));
  Expect(rig.output.Count("app pop-up-answer 5 0") == 1);
  Expect(rig.output.Count("core window-gone 5") == 1);
  Expect(rig.output.Count("core window 7") == 1);
  Expect(rig.output.Count("app pop-up-answer 7") == 0);
}

// A click at (20, 16) of the window, which is in the first item of a menu.
void ClickInMenuAt(Worker &worker, std::uint32_t window, int y) {
  for (const auto kind :
       {worker::PointerKind::kPress, worker::PointerKind::kRelease}) {
    CorePointer(worker, window, kind, worker::Button::kLeft, 20, y);
  }
}

void ClickInFirstItem(Worker &worker, std::uint32_t window) {
  ClickInMenuAt(worker, window, 16);
}

// Covers: file-tracking R43: the pointer on the `▼` row of a pop-up 1,046 high,
// at 1,029, moves the items an item's height every 50 ms, so after two steps
// the first item shown is item 2, which a click at 40 picks.
void TestThePointerOnTheArrowRowScrollsEvery50Milliseconds() {
  Rig rig;
  OpenATallPopUp(rig);
  CorePointer(rig.worker, 5, worker::PointerKind::kMotion,
              worker::Button::kLeft, 20, 1029);
  Expect(rig.output.Count("app pop-up-answer") == 0);
  for (int step = 0; step < 2; ++step) {
    rig.output.Advance(50'000);
    rig.worker.OnTime();
  }
  ClickInMenuAt(rig.worker, 5, 40);
  Expect(rig.output.Count("app pop-up-answer 5 3") == 1);
}

// Covers: file-tracking R43: a wheel notch over a menu moves its items 48
// units, two items, and the `▲` row stands above them, so the first item shown
// is item 2, which a click at 40 picks.
void TestAWheelNotchOverATallPopUpScrollsItsItems() {
  Rig rig;
  OpenATallPopUp(rig);
  CoreScroll(rig.worker, 5, worker::ScrollSource::kWheel, 120);
  ClickInMenuAt(rig.worker, 5, 40);
  Expect(rig.output.Count("app pop-up-answer 5 3") == 1);
}

// Covers: file-tracking R43: a finger or touchpad scroll of 48 units' points
// moves a menu's items as far as a wheel notch does, so the first item shown is
// item 2, which a click at 40 picks.
void TestAFingerScrollOverATallPopUpScrollsItsItemsByItsPoints() {
  Rig rig;
  OpenATallPopUp(rig);
  CoreScroll(rig.worker, 5, worker::ScrollSource::kFinger, 48 * 256);
  ClickInMenuAt(rig.worker, 5, 40);
  Expect(rig.output.Count("app pop-up-answer 5 3") == 1);
}

// Covers: file-tracking R43: an arrow row picks nothing and closes
// nothing (what it hovers is the scroll tests'): a press and a release on it
// leave the pop-up open and answer nothing.
void TestAnArrowRowPicksNothingAndClosesNothing() {
  Rig rig;
  OpenATallPopUp(rig);
  ClickInMenuAt(rig.worker, 5, 1029);
  Expect(rig.output.Count("app pop-up-answer") == 0);
  Expect(rig.output.Count("core window-gone 5") == 0);
}

// Covers: file-tracking R43, scene-workers R24: a menu's scroll builds its own
// window only; what the app has sent and not committed is not shown, by a wheel
// notch or by an arrow row's step.
void TestAMenusScrollDoesNotShowTheAppsUncommittedChange() {
  Rig rig;
  OpenATallPopUp(rig);
  Apply(rig.worker, app::SetTitle{.window = 1, .title = "Half sent"});
  CoreScroll(rig.worker, 5, worker::ScrollSource::kWheel, 120);
  Expect(rig.output.Count("core window-title") == 0);
  CorePointer(rig.worker, 5, worker::PointerKind::kMotion,
              worker::Button::kLeft, 20, 1029);
  rig.output.Advance(50'000);
  rig.worker.OnTime();
  Expect(rig.output.Count("core window-title") == 0);
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("core window-title 1 \"Half sent\"") == 1);
}

// Covers: toolkit-parts R25: a click on an enabled item answers it and closes
// the pop-up; nothing goes to the app but the answer.
void TestAClickOnAnItemAnswersItAndClosesThePopUp() {
  Rig rig;
  OpenAPopUp(rig);
  ClickInFirstItem(rig.worker, 5);
  Expect(rig.output.Count("app pop-up-answer 5 7") == 1);
  Expect(rig.output.Count("core window-gone 5") == 1);
  Expect(rig.output.Count("app region") == 0);
}

// Covers: toolkit-parts R25: Escape closes the pop-up, answering none, and the
// key goes no further.
void TestEscapeClosesAPopUpAnsweringNone() {
  Rig rig;
  OpenAPopUp(rig);
  CoreKey(rig.worker, 5, 0xff1b, "", true);
  Expect(rig.output.Count("app pop-up-answer 5 0") == 1);
  Expect(rig.output.Count("core window-gone 5") == 1);
  Expect(rig.output.Count("app key") == 0);
}

// Covers: toolkit-parts R25: another key does not close it.
void TestAnotherKeyLeavesAPopUpOpen() {
  Rig rig;
  OpenAPopUp(rig);
  CoreKey(rig.worker, 5, 0x61, "a", true);
  Expect(rig.output.Count("app pop-up-answer") == 0);
  Expect(rig.output.Count("core window-gone") == 0);
}

// Covers: toolkit-parts R25: the core's `close` notice, of a press outside or
// the focus moving, answers none, and the app is not told of a closed window.
void TestTheCoresCloseOfAPopUpAnswersNone() {
  Rig rig;
  OpenAPopUp(rig);
  Expect(rig.worker.OnCore(worker::Close{5}).has_value());
  Expect(rig.output.Count("app pop-up-answer 5 0") == 1);
  Expect(rig.output.Count("core window-gone 5") == 1);
  Expect(rig.output.Count("app close") == 0);
}

// Covers: toolkit-parts R25: its window closing closes it, answering none.
void TestAPopUpClosesWithItsOwner() {
  Rig rig;
  OpenAPopUp(rig);
  Apply(rig.worker, app::DestroyWindow{1});
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("app pop-up-answer 5 0") == 1);
  Expect(rig.output.Count("core window-gone 5") == 1);
  Expect(rig.output.Count("core window-gone 1") == 1);
}

// Covers: toolkit-parts R25 (spec-reviewer 4): a pop-up closing while its app
// is stopped is closed, and nothing is sent the app.
void TestAPopUpClosesWhileItsAppIsStopped() {
  Rig rig;
  OpenAPopUp(rig);
  rig.worker.OnAppGone();
  Expect(rig.worker.OnCore(worker::Close{5}).has_value());
  Expect(rig.output.Count("core window-gone 5") == 1);
  Expect(rig.output.Count("app pop-up-answer") == 0);
}

// Covers: toolkit-parts R14, R24, R26: what the rules refuse is a protocol
// error and shows nothing.
void TestAPopUpTheRulesRefuseIsAProtocolError() {
  Rig rig;
  FocusedOwner(rig);
  const auto refused = [&](const app::OpenPopUp &head, const Items &items) {
    Expect(!TakesAll(rig.worker, {.head = head, .items = items}));
  };
  refused(app::OpenPopUp{.pop_up = 5,
                         .owner = 1,
                         .anchor = 6,
                         .x = 0,
                         .y = 0,
                         .beside = -1,
                         .count = 0},
          {});
  refused(app::OpenPopUp{.pop_up = 5,
                         .owner = 9,
                         .anchor = 6,
                         .x = 0,
                         .y = 0,
                         .beside = -1,
                         .count = 0},
          PopUpItems());
  refused(app::OpenPopUp{.pop_up = 5,
                         .owner = 1,
                         .anchor = 99,
                         .x = 0,
                         .y = 0,
                         .beside = -1,
                         .count = 0},
          PopUpItems());
  refused(app::OpenPopUp{.pop_up = 5,
                         .owner = 1,
                         .anchor = -1,
                         .x = 500,
                         .y = 0,
                         .beside = -1,
                         .count = 0},
          PopUpItems());
  Items repeated = PopUpItems();
  repeated.at(2).item = 7;
  refused(app::OpenPopUp{.pop_up = 5,
                         .owner = 1,
                         .anchor = 6,
                         .x = 0,
                         .y = 0,
                         .beside = -1,
                         .count = 0},
          repeated);
  refused(app::OpenPopUp{.pop_up = 1,
                         .owner = 1,
                         .anchor = 6,
                         .x = 0,
                         .y = 0,
                         .beside = -1,
                         .count = 0},
          PopUpItems());
  Expect(rig.output.Count("core window 5") == 0);
}

// Covers: toolkit-parts R14: no node message of the app names a pop-up window.
void TestNoNodeMessageNamesAPopUpWindow() {
  Rig rig;
  FocusedOwner(rig);
  Apply(rig.worker, PopUpBelow(5, 1, 6));
  auto add = Added(40, app::NodeKind::kBox);
  add.window = 5;
  Expect(!rig.worker.OnApp(add).has_value());
}

// Covers: toolkit-parts R14: a pop-up from the desktop's connection is a
// protocol error.
void TestADesktopPopUpIsAProtocolError() {
  DesktopRig rig;
  MakeWindow(rig.worker);
  Expect(rig.worker.OnCore(worker::Focus{.window = 1, .focused = true})
             .has_value());
  Expect(!TakesAll(rig.worker, PopUpBelow(5, 1, -1)));
}

// The digits a text starts with, as a number.
int LeadingNumber(std::string_view text) {
  int number = 0;
  for (const char digit : text) {
    if (digit < '0' || digit > '9') {
      break;
    }
    number = number * 10 + (digit - '0');
  }
  return number;
}

// Covers: toolkit-parts R24: the menu is never past the most width and height.
void TestTheLargestPopUpIsWithinTheBounds() {
  Rig rig;
  FocusedOwner(rig);
  Items items;
  for (std::uint32_t i = 1; i <= 32; ++i) {
    items.push_back({.item = i,
                     .title = std::string(64, 'W'),
                     .enabled = true,
                     .shortcut = "Super+Shift+W"});
  }
  Apply(rig.worker, {.head = app::OpenPopUp{.pop_up = 5,
                                            .owner = 1,
                                            .anchor = 6,
                                            .x = 0,
                                            .y = 0,
                                            .beside = -1,
                                            .count = 0},
                     .items = items});
  const Log &log = rig.output.Log();
  const auto found = std::ranges::find_if(log, [](const std::string &line) {
    return line.starts_with("core window 5 ");
  });
  Expect(found != log.end());
  const std::string_view size = std::string_view(*found).substr(
      std::string_view("core window 5 \"\" ").size());
  const std::size_t cross = size.find('x');
  Expect(cross != std::string_view::npos);
  const int width = LeadingNumber(size);
  const int height = LeadingNumber(size.substr(cross + 1));
  Expect(width <= 480);
  Expect(height <= 32 * 24 + 8);
}

// Covers: toolkit-parts R27: a desktop `menu` window is built from its items
// and reports a pick and Escape, and the desktop closes it.
void TestADesktopMenuReportsPicksAndEscapeAndStaysOpen() {
  DesktopRig rig;
  MakeABarAndAnAnchoredMenu(rig.worker);
  rig.output.ForgetLog();
  ClickInFirstItem(rig.worker, 2);
  Expect(rig.output.Count("app pop-up-answer 2 7") == 1);
  Expect(rig.output.Count("core window-gone") == 0);
  CoreKey(rig.worker, 2, 0xff1b, "", true);
  Expect(rig.output.Count("app pop-up-answer 2 0") == 1);
  Expect(rig.output.Count("core window-gone") == 0);
}

// The bar, and a fitted menu 2 anchored in it of Open (7) and a submenu item
// Recent (10) of One (11) and Two (12), which opens in the reserved window 3.
void MakeAMenuWithASubmenu(Worker &worker) {
  MakeABar(worker);
  app::CreateWindow menu = AnchoredMenu();
  menu.submenu_window = 3;
  Apply(
      worker,
      {.head = menu,
       .items = {{.item = 7, .title = "Open", .enabled = true, .shortcut = ""},
                 {.item = 0, .title = "", .enabled = true, .shortcut = ""},
                 {.item = 10,
                  .title = "Recent",
                  .enabled = true,
                  .shortcut = "",
                  .checkable = false,
                  .checked = false,
                  .submenu = true}}});
  Apply(
      worker,
      app::MenuItems{
          .kind = 1,
          .target = 2,
          .list = 10,
          .count = 2,
          .items = {
              {.item = 11, .title = "One", .enabled = true, .shortcut = ""},
              {.item = 12, .title = "Two", .enabled = true, .shortcut = ""}}});
  Apply(worker, app::MenuItemsEnd{.kind = 1, .target = 2, .list = 10});
  Apply(worker, app::Commit{});
}

// Covers: file-tracking R36: a click on a submenu item opens its submenu in
// the window the app reserved, owned by the menu, and picks nothing.
void TestAClickOnASubmenuItemOpensItsSubmenuWindow() {
  DesktopRig rig;
  MakeAMenuWithASubmenu(rig.worker);
  rig.output.ForgetLog();
  // Open is 5 to 29 high, the separator 29 to 38, Recent 38 to 62.
  ClickInMenuAt(rig.worker, 2, 40);
  Expect(LoggedPart(rig.output, "core window 3 \"\" "));
  Expect(LoggedPart(rig.output, " menu at "));
  Expect(LoggedPart(rig.output, " owner 2"));
  Expect(rig.output.Count("app pop-up-answer") == 0);
}

// The pointer moves to `y` of the window.
void MovePointerInMenuTo(Worker &worker, std::uint32_t window, int y) {
  CorePointer(worker, window, worker::PointerKind::kMotion,
              worker::Button::kLeft, 20, y);
}

// Covers: file-tracking R36: the pointer coming onto an enabled submenu item
// opens its submenu at once.
void TestThePointerOnASubmenuItemOpensItsSubmenuWindow() {
  DesktopRig rig;
  MakeAMenuWithASubmenu(rig.worker);
  rig.output.ForgetLog();
  MovePointerInMenuTo(rig.worker, 2, 50);
  Expect(LoggedPart(rig.output, "core window 3 \"\" "));
  Expect(LoggedPart(rig.output, " owner 2"));
}

// Covers: file-tracking R36: the pointer coming onto another item of the menu
// closes the submenu.
void TestThePointerOnAnotherItemClosesTheSubmenu() {
  DesktopRig rig;
  MakeAMenuWithASubmenu(rig.worker);
  MovePointerInMenuTo(rig.worker, 2, 50);
  rig.output.ForgetLog();
  MovePointerInMenuTo(rig.worker, 2, 10);
  Expect(rig.output.Count("core window-gone 3") == 1);
}

// Covers: file-tracking R36: the pointer on the menu's padding leaves the
// submenu open, and on a separator closes it.
void TestThePointerOnPaddingKeepsTheSubmenuAndOnASeparatorClosesIt() {
  DesktopRig rig;
  MakeAMenuWithASubmenu(rig.worker);
  MovePointerInMenuTo(rig.worker, 2, 50);
  rig.output.ForgetLog();
  MovePointerInMenuTo(rig.worker, 2, 2);
  Expect(rig.output.Count("core window-gone 3") == 0);
  MovePointerInMenuTo(rig.worker, 2, 33);
  Expect(rig.output.Count("core window-gone 3") == 1);
}

// Covers: file-tracking R36: whatever closes the menu closes its submenu.
void TestDestroyingTheMenuClosesItsSubmenu() {
  DesktopRig rig;
  MakeAMenuWithASubmenu(rig.worker);
  MovePointerInMenuTo(rig.worker, 2, 50);
  rig.output.ForgetLog();
  Apply(rig.worker, app::DestroyWindow{2});
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("core window-gone 3") == 1);
}

// Covers: file-tracking R36: a pick in the submenu answers the app for the
// menu window, with the item picked.
void TestAPickInTheSubmenuAnswersForItsMenu() {
  DesktopRig rig;
  MakeAMenuWithASubmenu(rig.worker);
  MovePointerInMenuTo(rig.worker, 2, 50);
  rig.output.ForgetLog();
  ClickInFirstItem(rig.worker, 3);
  Expect(rig.output.Count("app pop-up-answer 2 11") == 1);
}

// Covers: toolkit-parts R27: a window of another kind with items is a
// protocol error, and no node message names a built menu. A `menu` window
// with no item is one too.
void TestAMenuWindowHasItsItemsAndNoOtherWindowHasAny() {
  DesktopRig rig;
  MakeABarAndAnAnchoredMenu(rig.worker);
  app::CreateWindow normal = NormalWindow(4);
  normal.count = 1;
  Expect(!rig.worker.OnApp(normal).has_value());
  auto add = Added(40, app::NodeKind::kBox);
  add.window = 2;
  Expect(!rig.worker.OnApp(add).has_value());
  const app::CreateWindow bare{.window = 5,
                               .title = "menu",
                               .width = 0,
                               .height = 0,
                               .min_width = 64,
                               .min_height = 64,
                               .resizable = false,
                               .kind = app::WindowKind::kMenu,
                               .x = 0,
                               .y = 0,
                               .anchor = 3};
  Expect(!TakesAll(rig.worker, {.head = bare, .items = {}}));
}

}  // namespace

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAPressOnABoxAndItsDragAndReleaseReachTheApp();
  TestACommitThatRemovesAPressedBoxSendsItsCancelAtOnce();
  TestARestartedCoreEndsThePressAndTheNextPressIsHeard();
  TestABoxsKeepDragsSaysWhichDragsABusyAppGets();
  TestAClosedWindowsKeptBoxEventsAreDropped();
  TestARefusedWindowsKeptBoxEventsAreDropped();
  TestAPopUpIsPlacedBelowItsAnchorAndOwnedByItsWindow();
  TestAPopUpAtAPointIsAtThePoint();
  TestAPopUpTallerThanTheScreenIsAsHighAsItsRoom();
  TestAWheelNotchOverATallPopUpScrollsItsItems();
  TestAFingerScrollOverATallPopUpScrollsItsItemsByItsPoints();
  TestAnArrowRowPicksNothingAndClosesNothing();
  TestAMenusScrollDoesNotShowTheAppsUncommittedChange();
  TestThePointerOnTheArrowRowScrollsEvery50Milliseconds();
  TestAPopUpsWindowMessageIsOneTheEncoderTakes();
  TestAPopUpSmallerThanTheMinimumKeepsTheSizeItsItemsNeed();
  TestAPopUpBelowAButtonIsOneTheEncoderTakes();
  TestAPopUpOpenedAndClosedFiveTimesKeepsTheWorker();
  TestAPopUpBelowAWidgetAboveTheTopOpensAtTheTop();
  TestAPopUpBelowAWidgetLeftOfTheWindowOpensAtTheLeft();
  TestAPopUpBesideANodeOpensAfterItAtTheAnchorsTop();
  TestAPopUpBesideANodeAboveTheTopOpensAtTheTop();
  TestAPopUpBelowANodeOfAScrolledPaneOpensBelowItWhereItIsShown();
  TestAPopUpWhoseWindowIsRefusedIsForgottenAndAnsweredNone();
  TestAPopUpRefusedWhenShownAgainOnANewChannelIsForgotten();
  TestAPopUpRefusedWhenShownAgainAtANewScaleIsForgotten();
  TestARefusedWindowThatIsNotAPopUpIsForgottenAndTheAppToldNothing();
  TestAPopUpAfterARefusedOneIsShown();
  TestARefusedMenuSetIsNotSentAgainUntilTheMenusChange();
  TestAPopUpOfAWindowWithoutTheFocusAnswersNoneAtOnce();
  TestASecondPopUpClosesTheFirstAnsweringNone();
  TestAClickOnAnItemAnswersItAndClosesThePopUp();
  TestEscapeClosesAPopUpAnsweringNone();
  TestAnotherKeyLeavesAPopUpOpen();
  TestTheCoresCloseOfAPopUpAnswersNone();
  TestAPopUpClosesWithItsOwner();
  TestAPopUpClosesWhileItsAppIsStopped();
  TestAPopUpTheRulesRefuseIsAProtocolError();
  TestNoNodeMessageNamesAPopUpWindow();
  TestADesktopPopUpIsAProtocolError();
  TestTheLargestPopUpIsWithinTheBounds();
  TestAClickOnASubmenuItemOpensItsSubmenuWindow();
  TestThePointerOnASubmenuItemOpensItsSubmenuWindow();
  TestThePointerOnAnotherItemClosesTheSubmenu();
  TestThePointerOnPaddingKeepsTheSubmenuAndOnASeparatorClosesIt();
  TestDestroyingTheMenuClosesItsSubmenu();
  TestAPickInTheSubmenuAnswersForItsMenu();
  TestADesktopMenuReportsPicksAndEscapeAndStaysOpen();
  TestAMenuWindowHasItsItemsAndNoOtherWindowHasAny();
  TestAKeyCarriesTheModifiersHeldAsItIsSent();
  TestAClickCarriesTheModifiersHeld();
  TestAWindowIsToldWithItsButtonsOwnerAndKind();
  TestAnOwnerThatIsNoShownWindowIsAProtocolError();
  TestTheWorkerAsksForThePointerOverAnEnabledLink();
  TestTheEnvironmentCarriesTheAppsAboutValues();
  TestTheCoresAboutGoesToTheApp();
  TestTheDesktopsOpenAboutReachesTheCore();
  TestTheCoresDesktopMessagesReachTheDesktop();
  TestTheDesktopsRequestsReachTheCore();
  TestAnAppIsSentTheCoresQuitReopenSettingsAndPicked();
  TestAPickedIsKeptWhileTheAppsConnectionIsFull();
  TestAnAppThatIsNotTheDesktopHasNoDesktopMessages();
  TestTheEnvironmentFollowsTheJoinWithTheScaleAndTheScreen();
  TestTheThemeAndItsFontsFollowTheEnvironmentOnTheJoin();
  TestAReconnectsThemeIsSentToTheApp();
  TestTheEnvironmentOfTheDesktopSaysSoAndNamesItsBundle();
  TestANewScreenSizeIsSentOnAsANewEnvironment();
  TestANewScaleOnAReconnectIsSentOnAsANewEnvironment();
  TestNoEnvironmentComesBeforeTheAppHasJoinedOrTheScreenIsKnown();
  TestAnAppWithTheThemeRightIsToldTheVariantBeforeItsFirstEnvironment();
  TestAnAppWithoutTheThemeRightIsNeverToldTheVariant();
  TestTheVariantGoesWithTheEnvironmentThatWaitsForTheScreen();
  TestAVariantThatIsNotRequestedAndDiffersIsToldToTheApp();
  TestTheVariantTheAppAskedForIsNotToldBack();
  TestTwoAsksInARowAreNeverToldBackWhenTheAnswersArrive();
  TestANewChannelInAnotherVariantCorrectsALostRequest();
  TestANewChannelInTheVariantTheAppKnowsTellsItNothing();
  TestAFullConnectionKeepsTheNewestVariantForTheApp();
  TestASetVariantFromAnAppWithoutTheRightIsAProtocolError();
  TestTheFirstEnvironmentSaysOpeningWhenTheStartDid();
  TestAnOpenBeforeTheFirstEnvironmentIsHeldAndSentAfterIt();
  TestANinthOpenBeforeTheFirstEnvironmentIsDropped();
  TestAnOpenAfterTheEnvironmentGoesAtOnceOrWaitsForAFullConnection();
  TestAnOpenDocumentGoesToTheCore();
  TestAnOpenDocumentOfARelativePathOrFromTheDesktopIsAProblem();
  TestAnAppRaisesItsOwnNormalWindowOnly();
  TestOnlyTheDesktopMakesWindowsOfTheDesktopsKinds();
  TestTheCoreIsToldAWindowsKindAndPlace();
  TestAnAnchoredMenuIsFittedAndPlacedBelowItsAnchorInTheBar();
  TestAMenuTallerThanTheScreenIsAsHighAsItsRoom();
  TestAMenuStaysWhereItWasMadeWhenItsAnchorMovesAfterwards();
  TestTheWindowMessageCarriesTheMinimumAndResizable();
  TestAResizeIsAnsweredByResizedThenNewBuffersThenAFrame();
  TestOldBuffersAreClosedWhenReleasedAndHeldOnesWhenTheCoreReleasesThem();
  TestAWindowGoneWhileItsOldBufferIsHeldClosesEveryBuffer();
  TestASilentAppsWindowStillResizesAndItsResizedIsKept();
  TestAResizeLaysTheTreeOutAtTheNewSize();
  TestAResizeOfAWindowItDoesNotHaveIsIgnored();
  TestANewCoreChannelIsToldTheResizedWindowAtItsSize();
  TestANewCoreChannelDropsTheOldBuffersTheOldChannelHeld();
  TestAWorkerStartsWithItsHelloToTheCore();
  TestTheFirstHandshakeUsesTheThemeAndGreetsTheAppWithItsSession();
  TestATroubleWithTheThemeIsAProblemAndTheWorkerIsNotReady();
  TestAHandshakeProblemIsTheCoresProblem();
  TestOnlyTheOneJoinOpensTheAppsPacketsToDecoding();
  TestAMessageOfTheCoresAfterTheHandshakeThatIsNotOneToActOnIsAProblem();
  TestANewWindowIsToldBeforeItsBuffersAndFramedAfterThem();
  TestTheFirstFrameIsWholeAndDrawnIntoTheFirstBuffer();
  TestTheSecondFrameGoesIntoTheOtherBufferAndTheThirdWaitsForARelease();
  TestAFrameListsTheDamageOfTheBufferItDrewInto();
  TestAFramesDrawTimeIsTheTimeItsWorkTook();
  TestADrawTimeIsKeptWithinItsRange();
  TestACommitThatChangesNothingSendsNoFrameAndLaysNothingOutAgain();
  TestANewThemeLaysEveryWindowOutAgain();
  TestAWorkerWithNothingMovingHasNoDeadline();
  TestAMovingWindowsNextFrameIsDueSixteenMillisecondsAfterTheLast();
  TestAWindowCreatedWithAnAnimationRunsItFromItsFirstCommit();
  TestAMovingWindowWithBothBuffersHeldWaitsForARelease();
  TestASyncIsAnsweredAtOnceWhenNothingWaits();
  TestASyncWaitsForTheFramesItsMessagesNeedAndAnswersAfterThem();
  TestAReleaseOfABufferItDoesNotHoldChangesNothing();
  TestAVariantRedrawsEveryWindowInFull();
  TestPointerEventsOfARegionBecomeRegionEventsForTheApp();
  TestOnePingStandsForTheEventsWhileOneIsOutstanding();
  TestAnEventThatSendsTheAppNothingMakesNoPing();
  TestAnIdleAppIsNeverPingedAndHasNoTimer();
  TestAnAppThatDoesNotAnswerAPingIsMarkedAfterFiveSecondsAndAnswersEndsIt();
  TestAPingTheAppConnectionCouldNotTakeIsKeptSentFirstAndTimedFromItsKeeping();
  TestAKeptPingMarksTheAppAfterFiveSecondsFromWhenItWasKept();
  TestAPongOfNoPingIsAProtocolErrorOfTheApp();
  TestWhenTheAppEndsThereIsNoMoreMarkNoPingAndNoTimer();
  TestAListThatHoldsNoRowsAsksTheAppForThemBeforeThePing();
  TestAMarkedAppStillDrawsItsWindowsAndAChannelThatIsNewIsToldAgain();
  TestANotRespondingMarkDuringANewChannelsHandshakeIsToldAfterIt();
  TestAPointerEventForAWindowItDoesNotHaveIsIgnored();
  TestKeyFocusAndCloseGoToTheAppUnchanged();
  TestTakenKeysDoNotReachTheAppButTheirRegionEventsDo();
  TestAKeyNotTakenCarriesTheFocusedControlToTheApp();
  TestABoxThatReportsItsSizeTellsTheAppOnItsFirstFrame();
  TestEnterOnTheFirstFieldGoesToTheAppAsAKeyAndSubmitsNothing();
  TestTypedTextAndFieldKeysOnAFocusedFieldReachTheAppAsKeys();
  TestAPressOnAFieldSendsTheFocusAndTheTextPointer();
  TestAScrollIsAcceptedAndIsNotAnAppMessage();
  TestAScrollOverAListIsShownInTheNextFrameAndAsksForTheRowsItWants();
  TestAWheelNotchGivesTheWorkerDeadlinesThroughTheEaseTheHoldAndTheFade();
  TestARemovedListEndsItsScrollsDeadlines();
  TestAPressHeldInTheTrackPagesAgainWhenTheWorkerWakesForIt();
  TestARemovedListEndsItsDragAndItsDeadlines();
  TestACommitsFocusMessagesMoveTheFocusAndTheAppIsTold();
  TestAFocusMessageThatBreaksR39IsAProblemOfTheApp();
  TestACommitsScrollToRowIsShownInAFrame();
  TestAClickOnASwitchSendsItsClicked();
  TestAFlipsClickedCarriesTheModifiersHeld();
  TestSpaceOnAFlipControlSendsItsClicked();
  TestAClickOnALinkedLabelSendsItsControlsClicked();
  TestAButtonsClickCountGoesOnAcrossAFlip();
  TestTheKeptClicksOfAClosedWindowAreDropped();
  TestAClickLeavesASwitchsStateToTheApp();
  TestAClickOnAChoiceSendsItsClicked();
  TestAClickLeavesACheckboxsStateToTheApp();
  TestAnArrowOnARadioOptionGoesToTheAppAsAKey();
  TestSpaceOnARadioOptionSendsNothing();
  TestADragOfTheDividerReachesTheAppAsABoxs();
  TestADragLeavesTheDividersWidthToTheApp();
  TestACommitKeepsADividersDrag();
  TestACommitThatTakesAHeldDividerAwayCancelsItsPress();
  TestTheResizeCursorStaysWhileADividerIsHeld();
  TestATooltipShowsWithNothingFromTheApp();
  TestASetSwitchOfANewerSeenIsAProblemOfTheApp();
  TestEveryClickIsKeptWhileTheAppCannotTakeMessages();
  TestRepeatsAreRoutedAsPressesByWhoTookTheKey();
  TestTheWorkerSendsTheCursorShapeWhenItChanges();
  TestTheAppIsToldWhenThePointerComesOntoAndLeavesAButtonThatAsked();
  TestATitleTheAppSetsIsToldToTheCoreAtItsCommit();
  TestTheShapeIsSentAgainToANewCoreChannel();
  TestAFocusedFieldsCaretBlinksOnTheWorkersDeadline();
  TestABlinkingWindowWithBothBuffersHeldWaitsForARelease();
  TestLosingKeyboardFocusWithAButtonKeyHeldReleasesTheButtonFirst();
  TestAKeyForAWindowItDoesNotHaveGoesToTheAppAsBefore();
  TestARejectedSceneMessageIsTheAppsProblem();
  TestASurfacesPixelsComeThroughThePort();
  TestASurfaceThePortCannotMapIsAProblemOfTheApp();
  TestASurfaceSentWithoutPixelsAsksThePortForNone();
  TestASetAreaTextIsMappedAndAnsweredAtTheCommit();
  TestASetOfBytesThatAreNoTextIsAProblemOfTheApp();
  TestASetTheWorkerCannotMapIsAProblemOfTheApp();
  TestTextTypedInAFocusedAreaIsSentToTheAppAsAKey();
  TestAChangeTheToolkitMadeIsAppliedAndTheViewportIsTold();
  TestAChangeMadeOnAnotherTextIsLeftOutAndNotAnswered();
  TestAChangeOutsideTheTextIsAProblemOfTheApp();
  TestTheAnswerOfASetCarriesItsSerial();
  TestTheBytesShapedForTheSameEventsAreEqualIn1MiBAnd128MiB();
  TestAHungAppsAreaStillScrollsAndBlinks();
  TestADestroyedWindowIsGoneAndItsBuffersAreDropped();
  TestAWindowDestroyedAndMadeAgainIsGoneThenNewWithBuffersOfItsOwn();
  TestABufferThePortCannotMakeEndsTheWorker();
  TestWhenTheAppEndsTheCoreIsToldAndTheWindowsStay();
  TestAWorkerWithNoWindowAndNoAppExits();
  TestAfterTheAppEndsACloseRemovesTheWindowAtOnceAndEndsTheWorker();
  TestAfterTheAppEndsSyncsAreStillAnsweredAndKeysAreNot();
  TestAfterTheAppEndsAVariantStillRedrawsTheWindowsInFull();
  TestAfterTheAppEndsItsMessagesChangeNothing();
  TestWhatTheAppLeftUncommittedIsNeverShownWhenAWindowIsClosedAfter();
  TestACloseAfterTheAppEndedWithTheMostChangesPendingStillRemovesTheWindow();
  TestNothingIsSentOnANewChannelUntilItsHandshakeIsDone();
  TestAWindowMadeDuringANewChannelsHandshakeIsToldOnceAfterIt();
  TestALostChannelKeepsTheWorkerAndANewOneStartsWithAHello();
  TestANewChannelsWindowsAreToldAgainWithTheirBuffersAndAFullFrame();
  TestANewChannelAtAnotherScaleRemakesTheBuffersAtTheNewSize();
  TestANewChannelTellsTheCoreOfAnEndedAppAfterTheWindows();
  TestALostChannelDropsTheSyncItWasToAnswer();
  TestTheMenusAreSentAfterTheCommitThatChangedThem();
  TestAnItemsCheckIsSentToTheCoreWithItsMenu();
  TestALongMenuIsSentToTheCoreInBatches();
  TestASubmenusListFollowsItsMenusOwn();
  TestAMenuTransactionThatBreaksALimitIsAProtocolError();
  TestMenusTheAppLeftUncommittedAreNeverSent();
  TestTheMenusAreSentAgainAfterANewChannelsHandshake();
  TestSendMenusMakesTheSetGoAgain();
  TestTheDesktopsDroppedFocusedSetIsAskedForAgainOnceItsConnectionDrains();
  TestARefusedMenusDroppedIsSentAgainSixteenMillisecondsLater();
  TestARetryOfMenusDroppedIsNotSentOnceTheAppIsGone();
  TestAPickedOfAnItemNotHeldIsDropped();
  TestARefusedMenuSetStopsAndGoesAgainWholeSixteenMillisecondsLater();
  TestARefusedMenuSetIsTriedAgainAndANewSetReplacesIt();
  return check_status();
}
