// Covers: toolkit-demo R51, R52, R54, R55, R56, R57
//
// The application and its windows through the public API, over a fake
// platform: the connection, the one window factory and the errors it gives,
// what a window sends, one commit for a turn's changes, the replay for a new
// session, the posts and timers, and the three ends of `Run`.
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "../fake_platform.h"
#include "core/ports.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

// The numbers are ids, serials, sizes and milliseconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Application;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::Size;
using solibre::toolkit::Window;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
using std::chrono::milliseconds;

bool Is(const auto &result, Error error) {
  return !result.has_value() && result.error() == error;
}

void TestAnApplicationWithNoDisplayIsNotConnected() {
  Application application;

  Expect(Is(application.Connect(), Error::kNotConnected));
  Expect(Is(application.CreateWindow("Demo", {560, 640}, {360, 480}, true),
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
      harness.App().CreateWindow("Demo", {560, 640}, {360, 480}, true);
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

void TestEachCallThatBreaksARuleGivesItsErrorAndSendsNothing() {
  Harness harness;
  Application &application = harness.App();

  Expect(Is(application.CreateWindow("", {560, 640}, {360, 480}, true),
            Error::kOutOfRange));
  Expect(Is(application.CreateWindow(std::string(129, 'a'), {560, 640},
                                     {360, 480}, true),
            Error::kOutOfRange));
  Expect(Is(application.CreateWindow("Demo", {4097, 640}, {360, 480}, true),
            Error::kWindowTooWide));
  Expect(Is(application.CreateWindow("Demo", {560, 640}, {63, 480}, true),
            Error::kMinimumOutOfRange));
  Expect(Is(application.CreateWindow("Demo", {560, 640}, {561, 480}, true),
            Error::kMinimumOutOfRange));
  for (int i = 0; i < 8; ++i) {
    Expect(application.CreateWindow("Demo", {100, 100}, {64, 64}, false)
               .has_value());
  }
  Expect(Is(application.CreateWindow("Demo", {100, 100}, {64, 64}, false),
            Error::kTooManyWindows));

  Expect(harness.Run() == 1);
  Expect(harness.Platform().Count<app::CreateWindow>() == 8);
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

  Expect(harness.Run({Messages({}), Messages({})}) == 1);

  // The window's replay, then the content in the posted turn: two commits,
  // and the idle turns after them send none.
  Expect(harness.Platform().Count<app::Commit>() == 2);
  const auto texts = SentOf<app::SetText>(harness.Platform());
  Expect(texts.size() == 1);
  Expect(texts.at(0).text == "three");
}

void TestTheCloseButtonClosesTheWindowAndEndsRunWithZero() {
  Harness harness;
  Window &window = harness.MakeWindow();
  int closes = 0;
  window.OnClose([&] {
    ++closes;
    return true;
  });

  const int status = harness.Run({Messages({app::Close{1}})});

  Expect(status == 0);
  Expect(closes == 1);
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

void TestAWindowWithNoCloseHandlerClosesOnTheCloseButton() {
  Harness harness;
  (void)harness.MakeWindow();

  Expect(harness.Run({Messages({app::Close{1}})}) == 0);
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

  const int status = harness.Run({Messages({app::Close{1}})});

  Expect(status == 1);
  Expect(closes == 1);
  Expect(harness.Platform().Count<app::DestroyWindow>() == 0);
}

void TestClosingAWindowFromTheAppEndsRunWithZero() {
  Harness harness;
  Window &window = harness.MakeWindow();
  harness.App().Post([&window] { window.Close(); });

  Expect(harness.Run() == 0);
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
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
  harness.Platform().script.push_back(Messages({}));
  Expect(harness.App().Run() == 1);
  Expect(order == (std::vector<int>{1, 2}));

  harness.Platform().Advance(milliseconds{60});
  harness.Platform().script.push_back(Messages({}));
  Expect(harness.App().Run() == 1);
  Expect(order == (std::vector<int>{1, 2, 3}));
}

void TestANewSessionCreatesTheWindowAgainAtItsLatestSize() {
  Harness harness;
  Window &window = harness.MakeWindow();
  std::vector<Size> sizes;
  window.OnResized([&sizes](Size size) { sizes.push_back(size); });
  auto content = window.SetContent(std::make_unique<Label>("hello"));
  Expect(content.has_value());

  const int status = harness.Run(
      {Messages({app::Resized{1, 400, 500}}), Messages({app::Session{4}})});

  Expect(status == 1);
  Expect(sizes == (std::vector<Size>{{400, 500}}));
  const auto creates = SentOf<app::CreateWindow>(harness.Platform());
  Expect(creates.size() == 2);
  Expect(creates.at(1).width == 400 && creates.at(1).height == 500);
  const auto texts = SentOf<app::SetText>(harness.Platform());
  Expect(texts.size() == 2);
  Expect(texts.at(1).text == "hello");
  Expect(harness.Platform().Count<app::Commit>() == 2);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnApplicationWithNoDisplayIsNotConnected();
  TestRunsFailureIsTheCauseTheConnectionEndedWith();
  TestAnApplicationThatIsNotConnectedHasNoFailure();
  TestASecondConnectIsRefusedAndSendsNothing();
  TestAWindowIsCreatedWithItsRootInOneTransaction();
  TestEachCallThatBreaksARuleGivesItsErrorAndSendsNothing();
  TestChangesInOneTurnAreOneTransactionAndNoChangeSendsNone();
  TestTheCloseButtonClosesTheWindowAndEndsRunWithZero();
  TestAWindowWithNoCloseHandlerClosesOnTheCloseButton();
  TestACloseHandlerThatSaysNoKeepsTheWindow();
  TestClosingAWindowFromTheAppEndsRunWithZero();
  TestQuitEndsRunWithItsFirstCode();
  TestPostedFunctionsRunInOrderAndTimersWhenDue();
  TestANewSessionCreatesTheWindowAgainAtItsLatestSize();
  return check_status();
}
