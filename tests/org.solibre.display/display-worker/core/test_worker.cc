// Covers: scene-workers R21, R23, R26, R29, R30, R31, R33
//
// The worker against a fake port: the handshake, the order of `window`,
// `buffer` and `frame`, damage and the two buffers, syncs, region events,
// the app's end, and a new core channel.
#include "core/worker.h"

#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "fake_output.h"
#include "fake_unicode.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "protocol/worker.h"

// The numbers are the cases' ids, sizes and scales.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Worker;
using solibre::display::testing::FakeUnicode;
using solibre::display::testing::FakeWorkerOutput;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;

using Log = std::vector<std::string>;

// The core's handshake on a channel: `hello`, `start` when it is the first
// channel, the theme at `scale` (in 256ths) and its three fonts.
void Handshake(Worker &worker, bool first, std::uint32_t scale = 256,
               std::uint32_t session = 3, int fonts = 3, bool hello = true) {
  if (hello) {
    Expect(worker.OnCore(worker::Hello{2, 2}).has_value());
  }
  if (first) {
    Expect(worker.OnCore(worker::Start{session}).has_value());
  }
  worker::Theme theme;
  theme.text.bytes = 1;
  theme.scale = scale;
  theme.fonts = 3;
  Expect(worker.OnCore(std::move(theme)).has_value());
  for (int i = 0; i < fonts; ++i) {
    worker::Font font;
    font.font = UniqueFd(::dup(1));
    Expect(worker.OnCore(std::move(font)).has_value());
  }
}

// The app's side: it answers `session 3`, then makes window 1, 100 by 80.
void Join(Worker &worker, std::uint32_t session = 3) {
  Expect(worker.OnApp(app::Hello{2, 2}).has_value());
  Expect(worker.OnApp(app::Join{session}).has_value());
}

void Apply(Worker &worker, app::FromApp message) {
  Expect(worker.OnApp(std::move(message)).has_value());
}

void MakeWindow(Worker &worker, std::uint32_t id = 1, int width = 100,
                int height = 80) {
  Apply(worker, app::CreateWindow{id, "t", width, height, 64, 64, false});
  Apply(worker, app::Commit{});
}

// A box at (1, 1) of 10 by 10 on the card's fill, a real change to draw.
void AddBox(Worker &worker, std::uint32_t node) {
  Apply(worker, app::NodeAdd{1, node, 0, app::NodeKind::kBox, 0, 0});
  app::SetBox box;
  box.window = 1;
  box.node = node;
  box.item.x = 1;
  box.item.y = 1;
  box.item.width = 10;
  box.item.height = 10;
  box.container.fill = "card.fill";
  Apply(worker, box);
  Apply(worker, app::Commit{});
}

// A text of 50 by 20 on the button's colour, which the worker lays out.
void SetText(Worker &worker, std::uint32_t node, const std::string &text) {
  app::SetText set;
  set.window = 1;
  set.node = node;
  set.item.width = 50;
  set.item.height = 20;
  set.text = text;
  set.colour = "button.text";
  Apply(worker, set);
  Apply(worker, app::Commit{});
}

void AddText(Worker &worker, std::uint32_t node, const std::string &text) {
  Apply(worker, app::NodeAdd{1, node, 0, app::NodeKind::kText, 0, 0});
  SetText(worker, node, text);
}

// A worker with its first handshake done and the app joined.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain pair that the cases read.
struct Rig {
  Rig() : worker(output, unicode) {
    Handshake(worker, true);
    Join(worker);
    output.ForgetLog();
  }

  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestAWorkerStartsWithItsHelloToTheCore() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  const Worker worker(output, unicode);
  Expect(output.Log() == Log{"core hello"});
  Expect(!worker.Ready());
}

void TestAWorkerKeepsTheTextPortItWasGiven() {
  FakeWorkerOutput output;
  FakeUnicode unicode;
  const Worker worker(output, unicode);
  Expect(&worker.Text() == &unicode);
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
  const auto problem = worker.OnCore(worker::Start{3});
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
  const auto problem = rig.worker.OnCore(worker::Hello{2, 2});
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

// A box of 10 by 10 whose opacity animates for ever.
void AnimateBox(Worker &worker, std::uint32_t node) {
  Apply(worker, app::NodeAdd{1, node, 0, app::NodeKind::kBox, 0, 0});
  app::SetBox box;
  box.window = 1;
  box.node = node;
  box.item.width = 10;
  box.item.height = 10;
  box.container.fill = "card.fill";
  Apply(worker, box);
  Apply(worker, app::Animate{1, node, app::Property::kOpacity, "0", "100",
                             "1000", app::Easing::kLinear, 0, false});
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
  rig.output.Advance(5000);
  rig.worker.OnTime();
  Expect(rig.output.Count("core frame") == frames);
  rig.output.Advance(deadline.value_or(0) - rig.output.Now() + 1);
  rig.worker.OnTime();
  Expect(rig.output.Count("core frame") == frames + 1);
}

// An animation added with its window, in the transaction that creates it,
// runs from that commit.
void TestAWindowCreatedWithAnAnimationRunsItFromItsFirstCommit() {
  Rig rig;
  Apply(rig.worker, app::CreateWindow{1, "t", 100, 80, 64, 64, false});
  Apply(rig.worker, app::NodeAdd{1, 5, 0, app::NodeKind::kBox, 0, 0});
  Apply(rig.worker, app::Animate{1, 5, app::Property::kOpacity, "0", "100",
                                 "1000", app::Easing::kLinear, 0, false});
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
  Expect(rig.worker.OnCore(worker::Variant{worker::ThemeVariant::kDark})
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
  Expect(rig.worker.OnCore(worker::Hello{2, 2}).has_value());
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

void TestPointerEventsOfARegionBecomeRegionEventsForTheApp() {
  Rig rig;
  MakeWindow(rig.worker);
  Apply(rig.worker, app::NodeAdd{1, 5, 0, app::NodeKind::kRegion, 0, 0});
  app::SetRegion region;
  region.window = 1;
  region.node = 5;
  region.item.x = 10;
  region.item.y = 10;
  region.item.width = 20;
  region.item.height = 20;
  Apply(rig.worker, region);
  Apply(rig.worker, app::Commit{});
  rig.output.ForgetLog();
  Expect(rig.worker
             .OnCore(worker::Pointer{1, worker::PointerKind::kPress,
                                     worker::Button::kLeft, 15 * 256, 15 * 256})
             .has_value());
  Expect(rig.worker
             .OnCore(worker::Pointer{1, worker::PointerKind::kRelease,
                                     worker::Button::kLeft, 15 * 256, 15 * 256})
             .has_value());
  Expect(
      (rig.output.Log() == Log{"app region 5 pressed", "app region 5 released",
                               "app region 5 clicked"}));
}

void TestAPointerEventForAWindowItDoesNotHaveIsIgnored() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.output.ForgetLog();
  Expect(rig.worker
             .OnCore(worker::Pointer{2, worker::PointerKind::kPress,
                                     worker::Button::kLeft, 15 * 256, 15 * 256})
             .has_value());
  Expect(rig.output.Log().empty());
}

void TestKeyFocusAndCloseGoToTheAppUnchanged() {
  Rig rig;
  MakeWindow(rig.worker);
  rig.output.ForgetLog();
  Expect(rig.worker.OnCore(worker::Key{1, 0x61, "a", true}).has_value());
  Expect(rig.worker.OnCore(worker::Focus{1, true}).has_value());
  Expect(rig.worker.OnCore(worker::Close{1}).has_value());
  Expect((rig.output.Log() ==
          Log{"app key 1 a down", "app focus in", "app close 1"}));
}

void TestARejectedSceneMessageIsTheAppsProblem() {
  Rig rig;
  const auto problem = rig.worker.OnApp(app::DestroyWindow{9});
  Expect(!problem.has_value());
  Expect(problem.error() == "window 9 is not in use");
}

void TestASurfacesPixelsComeThroughThePort() {
  Rig rig;
  MakeWindow(rig.worker);
  Apply(rig.worker, app::NodeAdd{1, 5, 0, app::NodeKind::kSurface, 0, 0});
  app::SetSurface surface;
  surface.window = 1;
  surface.node = 5;
  surface.item.width = 8;
  surface.item.height = 8;
  surface.pixels.bytes = 4 * 2 * 4;
  surface.pixel_width = 2;
  surface.pixel_height = 2;
  surface.stride = 8;
  Apply(rig.worker, std::move(surface));
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("core frame") == 2);
}

void TestASurfaceThePortCannotMapIsAProblemOfTheApp() {
  Rig rig;
  MakeWindow(rig.worker);
  Apply(rig.worker, app::NodeAdd{1, 5, 0, app::NodeKind::kSurface, 0, 0});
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
  Apply(rig.worker, app::CreateWindow{1, "again", 120, 90, 64, 64, false});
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
  Expect(rig.worker.OnCore(worker::Key{1, 0x61, "a", true}).has_value());
  Expect(rig.worker.OnCore(worker::Focus{1, true}).has_value());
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
  Expect(rig.worker.OnApp(app::CreateWindow{2, "t", 64, 64, 64, 64, false})
             .has_value());
  Expect(rig.output.Log().empty());
}

void TestWhatTheAppLeftUncommittedIsNeverShownWhenAWindowIsClosedAfter() {
  Rig rig;
  MakeWindow(rig.worker);
  // A window made and one destroyed, neither committed, then the app dies.
  Apply(rig.worker, app::CreateWindow{2, "t", 64, 64, 64, 64, false});
  Apply(rig.worker, app::DestroyWindow{1});
  rig.worker.OnAppGone();
  CloseWindowOneAfterTheAppEnded(rig);
}

void TestACloseAfterTheAppEndedWithTheMostChangesPendingStillRemovesTheWindow() {
  Rig rig;
  MakeWindow(rig.worker);
  for (int change = 0; change < 4096; ++change) {
    app::SetBox box;
    box.window = 1;
    box.node = 0;
    box.item.width = 100;
    box.item.height = 80;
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

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAWorkerStartsWithItsHelloToTheCore();
  TestAWorkerKeepsTheTextPortItWasGiven();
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
  TestAPointerEventForAWindowItDoesNotHaveIsIgnored();
  TestKeyFocusAndCloseGoToTheAppUnchanged();
  TestARejectedSceneMessageIsTheAppsProblem();
  TestASurfacesPixelsComeThroughThePort();
  TestASurfaceThePortCannotMapIsAProblemOfTheApp();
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
  return check_status();
}
