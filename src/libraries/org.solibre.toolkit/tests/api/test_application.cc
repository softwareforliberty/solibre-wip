// Covers: toolkit-demo R51, R52, R54, R55, R56, R57, desktop R46, R47, R48,
// R51, R67, desktop R49, toolkit-parts R26, R33, R53, text-editor R14, R16
//
// The application and its windows through the public API, over a fake
// platform: the connection, the one window factory and the errors it gives,
// what a window sends, one commit for a turn's changes, the replay for a new
// session, the posts and timers, and the three ends of `Run`.
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "api/testing.h"
#include "application_cases.h"
#include "core/ports.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/image.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/menu.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

// The numbers are ids, serials, sizes and milliseconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Application;
using solibre::toolkit::Environment;
using solibre::toolkit::Error;
using solibre::toolkit::Image;
using solibre::toolkit::Label;
using solibre::toolkit::Size;
using solibre::toolkit::Variant;
using solibre::toolkit::Window;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::EnvironmentWithTheme;
using solibre::toolkit::testing::FakePlatform;
using solibre::toolkit::testing::WorkerHello;
// jscpd:ignore-start (each test names the headers and symbols it uses)
using solibre::toolkit::Box;
using solibre::toolkit::Column;
using solibre::toolkit::testing::ExpectAnAboutWithNoHandlerShowsTheAboutWindow;
using solibre::toolkit::testing::
    ExpectAWindowsUndoStackIsItsOwnUntilItIsGivenAnother;
using solibre::toolkit::testing::ExpectOnlyAShownNormalWindowOwnsAPopUpMenu;
using solibre::toolkit::testing::ExpectRemovingOneOfTwoMenusLeavesTheOtherValid;
using solibre::toolkit::testing::FirstEnvironment;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
using std::chrono::milliseconds;
// jscpd:ignore-end

void TestAnApplicationWithNoDisplayIsNotConnected() {
  Application application;

  Expect(Is(application.Connect(), Error::kNotConnected));
  Expect(
      Is(application.CreateWindow("Demo", {.width = 560, .height = 640},
                                  {.minimum = {.width = 360, .height = 480}}),
         Error::kNotConnected));
  Expect(application.Run() == 1);
  // Nothing to run them on, so these change nothing and do not crash.
  application.Quit(3);
  application.Post([] {});
  application.After(milliseconds{5}, [] {});
}

// Covers: toolkit-demo R57: why `Run` gave 1 is the app's to read and say.
void TestRunsFailureIsTheCauseTheConnectionEndedWith() {
  Harness harness;
  Expect(harness.App().LastFailure().empty());
  solibre::toolkit::detail::Received ended;
  ended.ended = true;
  ended.failure = "cannot receive: errno 104";
  harness.Platform().script.push_back(std::move(ended));

  Expect(harness.App().Run() == 1);

  Expect(harness.App().LastFailure() == "cannot receive: errno 104");
}

void TestAnApplicationThatIsNotConnectedHasNoFailure() {
  const Application application;
  Expect(application.LastFailure().empty());
}

void TestASecondConnectIsRefusedAndSendsNothing() {
  Harness harness;

  const auto again = harness.App().Connect();
  Expect(Is(again, Error::kAlreadyConnected));
  Expect(harness.Run() == 1);
  // The handshake alone: no window, so no transaction.
  Expect(harness.Platform().Sent().size() == 2);
  Expect(harness.Platform().Count<app::Hello>() == 1);
  Expect(harness.Platform().Count<app::Join>() == 1);
}

void TestAWindowIsCreatedWithItsRootInOneTransaction() {
  Harness harness;
  const auto window =
      harness.App().CreateWindow("Demo", {.width = 560, .height = 640},
                                 {.minimum = {.width = 360, .height = 480}});
  Expect(window.has_value());

  Expect(harness.Run() == 1);

  const auto create = SentOf<app::CreateWindow>(harness.Platform());
  Expect(create.size() == 1);
  Expect(create.at(0).window == 1);
  Expect(create.at(0).title == "Demo");
  Expect(create.at(0).width == 560 && create.at(0).height == 640);
  Expect(create.at(0).min_width == 360 && create.at(0).min_height == 480);
  Expect(create.at(0).resizable);
  const auto roots = SentOf<app::SetBox>(harness.Platform());
  Expect(roots.size() == 1);
  Expect(roots.at(0).node == 0);
  Expect(roots.at(0).item.role == "window");
  Expect(harness.Platform().Count<app::Commit>() == 1);
}

// Covers: desktop R53, Limits: the windows of an application hold 64 Mi device
// pixels in all, so a fifth window of 4,096 by 4,096 units is refused.
void TestTheDevicePixelsOfAllTheWindowsAreLimited() {
  Harness harness;
  Application &application = harness.App();
  std::vector<std::reference_wrapper<Window>> made;
  for (int i = 0; i < 4; ++i) {
    auto window = application.CreateWindow(
        "Big", {.width = 4096, .height = 4096},
        {.resizable = false, .minimum = {.width = 64, .height = 64}});
    Expect(window.has_value());
    if (window) {
      made.push_back(*window);
    }
  }

  Expect(Is(application.CreateWindow(
                "Big", {.width = 64, .height = 64},
                {.resizable = false, .minimum = {.width = 64, .height = 64}}),
            Error::kTooManyDevicePixels));
  Expect(harness.Run() == 1);
  Expect(harness.Platform().Count<app::CreateWindow>() == 4);
}

void TestEachCallThatBreaksARuleGivesItsErrorAndSendsNothing() {
  Harness harness;
  Application &application = harness.App();

  Expect(
      Is(application.CreateWindow("", {.width = 560, .height = 640},
                                  {.minimum = {.width = 360, .height = 480}}),
         Error::kOutOfRange));
  Expect(Is(application.CreateWindow(
                std::string(129, 'a'), {.width = 560, .height = 640},
                {.minimum = {.width = 360, .height = 480}}),
            Error::kOutOfRange));
  Expect(
      Is(application.CreateWindow("Demo", {.width = 4097, .height = 640},
                                  {.minimum = {.width = 360, .height = 480}}),
         Error::kWindowTooWide));
  Expect(Is(application.CreateWindow("Demo", {.width = 560, .height = 640},
                                     {.minimum = {.width = 63, .height = 480}}),
            Error::kMinimumOutOfRange));
  Expect(
      Is(application.CreateWindow("Demo", {.width = 560, .height = 640},
                                  {.minimum = {.width = 561, .height = 480}}),
         Error::kMinimumOutOfRange));
  for (int i = 0; i < 256; ++i) {
    Expect(application
               .CreateWindow(
                   "Demo", {.width = 100, .height = 100},
                   {.resizable = false, .minimum = {.width = 64, .height = 64}})
               .has_value());
  }
  Expect(Is(application.CreateWindow(
                "Demo", {.width = 100, .height = 100},
                {.resizable = false, .minimum = {.width = 64, .height = 64}}),
            Error::kTooManyWindows));

  Expect(harness.Run() == 1);
  Expect(harness.Platform().Count<app::CreateWindow>() == 256);
}

void TestChangesInOneTurnAreOneTransactionAndNoChangeSendsNone() {
  Harness harness;
  Window &window = harness.MakeWindow();
  harness.App().Post([&window] {
    auto content = window.SetContent(std::make_unique<Label>("one"));
    Expect(content.has_value());
    Label &label = content->get();
    Expect(label.SetText("two").has_value());
    Expect(label.SetText("three").has_value());
  });

  Expect(harness.Run({Messages(), Messages()}) == 1);

  // The window's replay, then the content in the posted turn: two commits,
  // and the idle turns after them send none.
  Expect(harness.Platform().Count<app::Commit>() == 2);
  const auto texts = SentOf<app::SetText>(harness.Platform());
  Expect(texts.size() == 1);
  Expect(texts.at(0).text == "three");
}

// Covers: desktop R46: the last window going does not end `Run`.
void TestTheCloseButtonClosesTheWindowAndRunGoesOn() {
  Harness harness;
  Window &window = harness.MakeWindow();
  int closes = 0;
  window.OnClose([&] {
    ++closes;
    return true;
  });

  const int status = harness.Run({Messages(app::Close{1})});

  // Only the connection's end ended it.
  Expect(status == 1);
  Expect(closes == 1);
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

void TestAWindowWithNoCloseHandlerClosesOnTheCloseButton() {
  Harness harness;
  (void)harness.MakeWindow();

  Expect(harness.Run({Messages(app::Close{1})}) == 1);
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

void TestACloseHandlerThatSaysNoKeepsTheWindow() {
  Harness harness;
  Window &window = harness.MakeWindow();
  int closes = 0;
  window.OnClose([&] {
    ++closes;
    return false;
  });

  const int status = harness.Run({Messages(app::Close{1})});

  Expect(status == 1);
  Expect(closes == 1);
  Expect(harness.Platform().Count<app::DestroyWindow>() == 0);
}

void TestClosingAWindowFromTheAppDoesNotEndRun() {
  Harness harness;
  Window &window = harness.MakeWindow();
  harness.App().Post([&window] { window.Close(); });

  Expect(harness.Run() == 1);
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

// A label reading "one" in a window of its own.
Label &LabelInAWindow(Harness &harness) {
  const auto content =
      harness.MakeWindow().SetContent(std::make_unique<Label>("one"));
  Expect(content.has_value());
  return content->get();
}

// The nodes of a window that closes in the turn that made them are never
// sent: the transaction of another window's change goes without them, and they
// take nothing from the next one's count.
void TestAWindowClosedInItsFirstTurnLeavesTheOthersEditable() {
  Harness harness;
  Label &label = LabelInAWindow(harness);

  InTurns(
      harness,
      {[&] {
         Expect(label.SetText("two").has_value());
         Window &brief = harness.MakeWindow();
         Expect(brief.SetContent(std::make_unique<Label>("brief")).has_value());
         brief.Close();
       },
       [&] { Expect(label.SetText("three").has_value()); }});
}

// A turn whose only change was a window made and closed in it sends nothing,
// and nothing of it is counted in a later one, which then holds the 4,096
// changes a turn takes: 2,048 boxes.
void TestATurnThatSendsNothingLeavesNoChangeCounted() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);

  InTurns(harness, {[] {}, [&harness] { harness.MakeWindow().Close(); },
                    [&column] {
                      for (int box = 0; box < 2048; ++box) {
                        Expect(column.Add(std::make_unique<Box>()).has_value());
                      }
                    }});
}

// A new session is not told of a window about to go, whose unsent nodes then
// take nothing from the count of what it is told.
void TestAWindowClosingAsASessionStartsLeavesTheOthersEditable() {
  Harness harness;
  Label &label = LabelInAWindow(harness);
  Window &going = harness.MakeWindow();
  going.OnClose([&going] {
    Expect(going.SetContent(std::make_unique<Label>("last")).has_value());
    return true;
  });

  InTurns(harness,
          {[] {}, [] {}, [&] { Expect(label.SetText("two").has_value()); }},
          {Messages(app::Close{2}, app::Session{4}), Messages()});
}

// Covers: desktop R47: no handler, or a handler that says yes, closes every
// window and ends `Run` with 0.
void TestAQuitWithNoHandlerClosesEveryWindowAndRunGivesZero() {
  Harness harness;
  (void)harness.MakeWindow();
  (void)harness.MakeWindow();

  Expect(harness.Run({Messages(app::Quit{})}) == 0);

  Expect(harness.Platform().Count<app::DestroyWindow>() == 2);
}

void TestAQuitTheHandlerAllowsClosesEveryWindow() {
  Harness harness;
  (void)harness.MakeWindow();
  int asked = 0;
  harness.App().OnQuit([&asked] {
    ++asked;
    return true;
  });

  Expect(harness.Run({Messages(app::Quit{})}) == 0);

  Expect(asked == 1);
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

void TestAQuitTheHandlerRefusesChangesNothing() {
  Harness harness;
  (void)harness.MakeWindow();
  harness.App().OnQuit([] { return false; });

  Expect(harness.Run({Messages(app::Quit{})}) == 1);

  Expect(harness.Platform().Count<app::DestroyWindow>() == 0);
}

// Covers: desktop R48: each handler is called by its message, and a message
// with no handler changes nothing.
void TestReopenAndSettingsCallTheirHandlers() {
  Harness harness;
  int reopened = 0;
  int settings = 0;
  harness.App().OnReopen([&reopened] { ++reopened; });
  harness.App().OnSettings([&settings] { ++settings; });

  Expect(harness.Run(
             {Messages(app::Reopen{}, app::Settings{}, app::Settings{})}) == 1);

  Expect(reopened == 1);
  Expect(settings == 2);
}

void TestReopenAndSettingsWithNoHandlerChangeNothing() {
  Harness harness;

  Expect(harness.Run({Messages(app::Reopen{}, app::Settings{})}) == 1);

  Expect(harness.Platform().Count<app::SetApp>() == 0);
  Expect(harness.Platform().Count<app::Commit>() == 0);
}

// Covers: desktop R48: setting `OnSettings` sends `set-app` with `settings`
// true, in the next transaction, once.
void TestSettingTheSettingsHandlerSendsSetAppWithSettingsTrue() {
  Harness harness;
  harness.App().OnSettings([] {});

  Expect(harness.Run({Messages(), Messages()}) == 1);

  const auto sent = SentOf<app::SetApp>(harness.Platform());
  Expect(sent.size() == 1);
  Expect(sent.at(0).settings);
  Expect(harness.Platform().Count<app::Commit>() == 1);
}

// Covers: desktop R51: the latest `environment` is what the calls give.
void TestTheEnvironmentCallsGiveTheLatestEnvironment() {
  Harness harness;
  std::vector<Environment> heard;
  harness.App().OnEnvironment(
      [&heard](const Environment &next) { heard.push_back(next); });

  Expect(harness.Run({Messages(app::Environment{.scale = 384,
                                                .width = 800,
                                                .height = 600,
                                                .desktop = true,
                                                .bundle = "/a.app"})}) == 1);

  Expect(harness.App().Scale() == 1.5);
  Expect(harness.App().ScreenSize() == (Size{.width = 800, .height = 600}));
  Expect(harness.App().BundleFolder() == "/a.app");
  Expect(heard.size() == 2);
  Expect(heard.at(0).scale == 1.0 && !heard.at(0).desktop);
  Expect(heard.at(1).scale == 1.5 && heard.at(1).desktop);
  Expect(heard.at(1).screen == (Size{.width = 800, .height = 600}));
}

// Covers: system-settings R15: the variant is light before any `variant`, and
// each `variant` is kept and given to `OnVariant`.
void TestTheCurrentVariantFollowsEachVariantTheWorkerSends() {
  Harness harness;
  Expect(harness.App().CurrentVariant() == Variant::kLight);
  std::vector<Variant> heard;
  harness.App().OnVariant(
      [&heard](Variant variant) { heard.push_back(variant); });

  Expect(harness.Run({Messages(app::Variant{app::ThemeVariant::kDark}),
                      Messages(app::Variant{app::ThemeVariant::kLight}),
                      Messages(app::Variant{app::ThemeVariant::kDark})}) == 1);

  Expect(heard == (std::vector<Variant>{Variant::kDark, Variant::kLight,
                                        Variant::kDark}));
  Expect(harness.App().CurrentVariant() == Variant::kDark);
}

// Covers: system-settings R15: `SetVariant` sends `set-variant` in the turn's
// transaction on a connection whose `environment` says it has the theme right.
void TestSetVariantIsSentInTheTransactionWithTheThemeRight() {
  Harness harness;
  std::vector<bool> results;
  harness.App().OnEnvironment([&harness, &results](const Environment &next) {
    if (next.theme) {
      results.push_back(harness.App().SetVariant(Variant::kDark).has_value());
    }
  });

  Expect(harness.Run({Messages(EnvironmentWithTheme())}) == 1);

  Expect(results == std::vector<bool>{true});
  const auto sent = SentOf<app::SetVariant>(harness.Platform());
  Expect(sent.size() == 1 && sent.at(0).variant == app::ThemeVariant::kDark);
  Expect(harness.Platform().Count<app::Commit>() == 1);
  // The display sends no `variant` back to the asker, so it is the one asked.
  Expect(harness.App().CurrentVariant() == Variant::kDark);
}

void TestSetVariantWithoutTheThemeRightIsNotPermittedAndSendsNothing() {
  Harness harness;
  Expect(Is(harness.App().SetVariant(Variant::kDark), Error::kNotPermitted));

  Expect(harness.Run() == 1);

  Expect(SentOf<app::SetVariant>(harness.Platform()).empty());
}

void TestSetVariantBeforeConnectingIsNotConnected() {
  Application application;

  Expect(Is(application.SetVariant(Variant::kDark), Error::kNotConnected));
  Expect(application.CurrentVariant() == Variant::kLight);
}

// Covers: text-editor R14: `StartedToOpen` is the latest `environment`'s
// `opening`.
void TestAnApplicationKnowsWhetherItWasStartedToOpenADocument() {
  Harness harness;
  Expect(!harness.App().StartedToOpen());

  Expect(harness.Run({Messages(app::Environment{.scale = 256,
                                                .width = 800,
                                                .height = 600,
                                                .desktop = false,
                                                .bundle = "",
                                                .opening = true})}) == 1);

  Expect(harness.App().StartedToOpen());
}

// Covers: text-editor R14: the `open`s that came before `OnOpen` is set are
// given at once, up to 8, and later ones as they come.
void TestOpensBeforeTheHandlerAreGivenAtOnceAndLaterOnesAsTheyCome() {
  Harness harness;
  Window &window = harness.MakeWindow();
  std::vector<std::string> heard;
  window.OnResized([&](Size) {
    harness.App().OnOpen(
        [&heard](const std::string &path) { heard.push_back(path); });
  });
  std::vector<solibre::toolkit::testing::Batch> batches;
  batches.emplace_back(solibre::toolkit::testing::NumberedOpens(9));
  batches.emplace_back(
      Messages(app::Resized{.window = 1, .width = 400, .height = 500}));
  batches.emplace_back(Messages(app::Open{"/later"}));

  Expect(harness.Run(batches) == 1);

  Expect(heard.size() == 9);
  Expect(heard.size() == 9 && heard.front() == "/0" && heard.at(7) == "/7");
  Expect(heard.size() == 9 && heard.back() == "/later");
}

void TestANewOnOpenHandlerTakesTheOpensThatFollow() {
  Harness harness;
  std::vector<std::string> first;
  std::vector<std::string> second;
  harness.App().OnOpen([&](const std::string &path) {
    first.push_back(path);
    harness.App().OnOpen(
        [&second](const std::string &next) { second.push_back(next); });
  });

  Expect(harness.Run({Messages(app::Open{"/a"}), Messages(app::Open{"/b"})}) ==
         1);

  Expect(first == std::vector<std::string>{"/a"});
  Expect(second == std::vector<std::string>{"/b"});
}

// Covers: text-editor R14: `OpenDocument` sends the request, or gives
// `kPathInvalid` for a path the core refuses.
void TestOpenDocumentSendsTheRequestAndRefusesABadPath() {
  Harness harness;
  Expect(Is(harness.App().OpenDocument("relative"), Error::kPathInvalid));
  Expect(Is(harness.App().OpenDocument(""), Error::kPathInvalid));

  Expect(harness.App().OpenDocument("/home/user/a.txt").has_value());
  Expect(harness.Run() == 1);

  const auto sent = SentOf<app::OpenDocument>(harness.Platform());
  Expect(sent.size() == 1 && sent.at(0).path == "/home/user/a.txt");
}

void TestOpenDocumentBeforeConnectingIsNotConnected() {
  Application application;

  Expect(Is(application.OpenDocument("/a"), Error::kNotConnected));
}

// Covers: text-editor R16: `Raise` asks the core to raise the window.
void TestRaiseSendsTheRequestForTheWindow() {
  Harness harness;
  Window &window = harness.MakeWindow();

  Expect(window.Raise().has_value());
  Expect(harness.Run() == 1);

  const auto sent = SentOf<app::RaiseWindow>(harness.Platform());
  Expect(sent.size() == 1 && sent.at(0).window == 1);
}

// Covers: desktop R51: before any `environment` the screen is the unit one.
void TestTheEnvironmentIsUnitUntilOneComes() {
  Harness harness;

  Expect(harness.App().Scale() == 1.0);
  Expect(harness.App().ScreenSize() == (Size{}));
  Expect(!harness.App().BundleFolder().has_value());
}

// A fake worker that answers the hello with a session.
std::unique_ptr<FakePlatform> WorkerAfterTheHello() {
  auto fake = std::make_unique<FakePlatform>();
  fake->script.push_back(Messages(WorkerHello(), app::Session{0}));
  return fake;
}

// Covers: desktop R51: `Connect` returns once the first `environment` came,
// and fails when the connection ends first.
void TestConnectReturnsOnceTheFirstEnvironmentHasCome() {
  Application application;
  auto fake = WorkerAfterTheHello();
  fake->script.push_back(Messages(FirstEnvironment()));

  Expect(solibre::toolkit::detail::Connector::ConnectAwaiting(application,
                                                              std::move(fake))
             .has_value());

  Expect(application.Scale() == 1.0);
  Expect(application.ScreenSize() == (Size{.width = 1280, .height = 720}));
}

void TestConnectFailsWhenTheConnectionEndsBeforeTheEnvironment() {
  Application application;
  auto fake = WorkerAfterTheHello();

  Expect(Is(solibre::toolkit::detail::Connector::ConnectAwaiting(
                application, std::move(fake)),
            Error::kNotConnected));
}

// Covers: system-settings R15: `Connect` returns knowing the variant that came
// before the first `environment`.
void TestConnectReturnsKnowingTheVariantThatCameBeforeTheEnvironment() {
  Application application;
  auto fake = WorkerAfterTheHello();
  fake->script.push_back(
      Messages(app::Variant{app::ThemeVariant::kDark}, EnvironmentWithTheme()));

  Expect(solibre::toolkit::detail::Connector::ConnectAwaiting(application,
                                                              std::move(fake))
             .has_value());

  Expect(application.CurrentVariant() == Variant::kDark);
}

// Covers: desktop R46: `Run` returns with windows left, each holding an image,
// and the application goes with the windows first.
void TestRunReturnsWithWindowsHoldingImages() {
  {
    Harness harness;
    Window &window = harness.MakeWindow();
    auto content = window.SetContent(std::make_unique<Image>(harness.App()));
    Expect(content.has_value());
    harness.Platform().SealPixels(true);
    const std::vector<std::uint32_t> pixels(4, 0xff00ff00U);
    Expect(content->get().SetPixels(pixels, 2, 2).has_value());

    Expect(harness.Run({Messages(app::Close{99})}) == 1);

    Expect(harness.Platform().Count<app::DestroyWindow>() == 0);
  }
}

void TestQuitEndsRunWithItsFirstCode() {
  Harness harness;
  (void)harness.MakeWindow();
  harness.App().Post([&harness] {
    harness.App().Quit(7);
    harness.App().Quit(9);
  });

  Expect(harness.Run() == 7);
}

void TestPostedFunctionsRunInOrderAndTimersWhenDue() {
  Harness harness;
  std::vector<int> order;
  harness.App().Post([&order] { order.push_back(1); });
  harness.App().Post([&order] { order.push_back(2); });
  harness.App().After(milliseconds{50}, [&order] { order.push_back(3); });

  harness.Platform().script.push_back(solibre::toolkit::testing::Handshake());
  harness.Platform().script.push_back(Messages());
  Expect(harness.App().Run() == 1);
  Expect(order == (std::vector<int>{1, 2}));

  harness.Platform().Advance(milliseconds{60});
  harness.Platform().script.push_back(Messages());
  Expect(harness.App().Run() == 1);
  Expect(order == (std::vector<int>{1, 2, 3}));
}

void TestANewSessionCreatesTheWindowAgainAtItsLatestSize() {
  Harness harness;
  Window &window = harness.MakeWindow();
  std::vector<Size> sizes;
  window.OnResized([&sizes](Size size) { sizes.push_back(size); });
  const auto content = window.SetContent(std::make_unique<Label>("hello"));
  Expect(content.has_value());

  const int status = harness.Run(
      {Messages(app::Resized{.window = 1, .width = 400, .height = 500}),
       Messages(app::Session{4})});

  Expect(status == 1);
  Expect(sizes == (std::vector<Size>{{.width = 400, .height = 500}}));
  const auto creates = SentOf<app::CreateWindow>(harness.Platform());
  Expect(creates.size() == 2);
  Expect(creates.at(1).width == 400 && creates.at(1).height == 500);
  const auto texts = SentOf<app::SetText>(harness.Platform());
  Expect(texts.size() == 2);
  Expect(texts.at(1).text == "hello");
  Expect(harness.Platform().Count<app::Commit>() == 2);
}

// Covers: desktop R68: `SetTitle` sends `set-title` in the turn's transaction,
// the title again in a new session's creation, and a title outside 1 to 128
// bytes gives `kOutOfRange` and sends nothing.
void TestATitleIsSentInTheTurnAndAgainInANewSessionsCreation() {
  Harness harness;
  Window &window = harness.MakeWindow();
  harness.App().Post([&window] {
    Expect(window.SetTitle("Files - Documents").has_value());
    Expect(Is(window.SetTitle(""), Error::kOutOfRange));
    Expect(Is(window.SetTitle(std::string(129, 'x')), Error::kOutOfRange));
  });

  const int status = harness.Run({Messages(), Messages(app::Session{2})});

  Expect(status == 1);
  const auto titles = SentOf<app::SetTitle>(harness.Platform());
  Expect(titles.size() == 1);
  Expect(titles.empty() || (titles.front().window == 1 &&
                            titles.front().title == "Files - Documents"));
  const auto creates = SentOf<app::CreateWindow>(harness.Platform());
  Expect(creates.size() == 2);
  Expect(creates.size() < 2 || creates.at(1).title == "Files - Documents");
}

// Covers: desktop R68: `OnKey` is given each key the worker sends the window,
// and `OnFocused` each change of its keyboard focus.
void TestAWindowHearsItsKeysAndItsFocus() {
  Harness harness;
  Window &window = harness.MakeWindow();
  std::vector<solibre::toolkit::Key> keys;
  std::vector<bool> focus;
  window.OnKey(
      [&keys](const solibre::toolkit::Key &key) { keys.push_back(key); });
  window.OnFocused([&focus](bool focused) { focus.push_back(focused); });

  const int status =
      harness.Run({Messages(app::Focus{.window = 1, .focused = true},
                            app::Key{.window = 1,
                                     .keysym = 0xff1b,
                                     .text = "",
                                     .pressed = true,
                                     .repeat = false}),
                   Messages(app::Key{.window = 1,
                                     .keysym = 0x61,
                                     .text = "a",
                                     .pressed = false,
                                     .repeat = true},
                            app::Focus{.window = 1, .focused = false},
                            app::Key{.window = 2,
                                     .keysym = 0x62,
                                     .text = "b",
                                     .pressed = true,
                                     .repeat = false})});

  Expect(status == 1);
  const std::vector<solibre::toolkit::Key> expected{
      {.keysym = 0xff1b, .text = "", .pressed = true, .repeat = false},
      {.keysym = 0x61, .text = "a", .pressed = false, .repeat = true}};
  Expect(keys == expected);
  Expect(focus == (std::vector<bool>{true, false}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnApplicationWithNoDisplayIsNotConnected();
  TestRunsFailureIsTheCauseTheConnectionEndedWith();
  TestAnApplicationThatIsNotConnectedHasNoFailure();
  TestASecondConnectIsRefusedAndSendsNothing();
  TestAWindowIsCreatedWithItsRootInOneTransaction();
  TestTheDevicePixelsOfAllTheWindowsAreLimited();
  TestEachCallThatBreaksARuleGivesItsErrorAndSendsNothing();
  TestChangesInOneTurnAreOneTransactionAndNoChangeSendsNone();
  TestTheCloseButtonClosesTheWindowAndRunGoesOn();
  TestAWindowWithNoCloseHandlerClosesOnTheCloseButton();
  TestACloseHandlerThatSaysNoKeepsTheWindow();
  TestClosingAWindowFromTheAppDoesNotEndRun();
  TestAWindowClosedInItsFirstTurnLeavesTheOthersEditable();
  TestAWindowClosingAsASessionStartsLeavesTheOthersEditable();
  TestATurnThatSendsNothingLeavesNoChangeCounted();
  TestAQuitWithNoHandlerClosesEveryWindowAndRunGivesZero();
  TestAQuitTheHandlerAllowsClosesEveryWindow();
  TestAQuitTheHandlerRefusesChangesNothing();
  TestReopenAndSettingsCallTheirHandlers();
  TestReopenAndSettingsWithNoHandlerChangeNothing();
  TestSettingTheSettingsHandlerSendsSetAppWithSettingsTrue();
  TestTheEnvironmentCallsGiveTheLatestEnvironment();
  TestTheEnvironmentIsUnitUntilOneComes();
  TestTheCurrentVariantFollowsEachVariantTheWorkerSends();
  TestConnectReturnsKnowingTheVariantThatCameBeforeTheEnvironment();
  TestSetVariantIsSentInTheTransactionWithTheThemeRight();
  TestSetVariantWithoutTheThemeRightIsNotPermittedAndSendsNothing();
  TestSetVariantBeforeConnectingIsNotConnected();
  TestOpensBeforeTheHandlerAreGivenAtOnceAndLaterOnesAsTheyCome();
  TestANewOnOpenHandlerTakesTheOpensThatFollow();
  TestOpenDocumentSendsTheRequestAndRefusesABadPath();
  TestOpenDocumentBeforeConnectingIsNotConnected();
  TestRaiseSendsTheRequestForTheWindow();
  TestAnApplicationKnowsWhetherItWasStartedToOpenADocument();
  TestConnectReturnsOnceTheFirstEnvironmentHasCome();
  TestConnectFailsWhenTheConnectionEndsBeforeTheEnvironment();
  TestRunReturnsWithWindowsHoldingImages();
  TestQuitEndsRunWithItsFirstCode();
  TestPostedFunctionsRunInOrderAndTimersWhenDue();
  TestANewSessionCreatesTheWindowAgainAtItsLatestSize();
  TestATitleIsSentInTheTurnAndAgainInANewSessionsCreation();
  TestAWindowHearsItsKeysAndItsFocus();
  ExpectAnAboutWithNoHandlerShowsTheAboutWindow();
  ExpectRemovingOneOfTwoMenusLeavesTheOtherValid();
  ExpectOnlyAShownNormalWindowOwnsAPopUpMenu();
  ExpectAWindowsUndoStackIsItsOwnUntilItIsGivenAnother();
  return check_status();
}
