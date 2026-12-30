// Covers: system-settings R16, R17, R19, R28, Messages
//
// System Settings' whole run over a fake platform: the line each failure says,
// the window it opens, one at most, reopened when there is none, and the
// status, as the other apps' runs are tested.
#include "run_system_settings.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <cstddef>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/run_cases.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/types.h"
// jscpd:ignore-end

// The numbers are a small window's size.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::systemsettings::RunSystemSettings;
using solibre::testing::Expect;
using solibre::toolkit::Application;
using solibre::toolkit::Size;
using solibre::toolkit::testing::EnvironmentWithTheme;
using solibre::toolkit::testing::
    ExpectOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder;
using solibre::toolkit::testing::ExpectSaysWhenItCannotMakeTheWindow;
using solibre::toolkit::testing::ExpectSaysWhenThereIsNoDisplay;
using solibre::toolkit::testing::ExpectSaysWhyTheConnectionFailed;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::RunOutcome;
using solibre::toolkit::testing::SentOf;

RunOutcome RunTheSettings(Application &application) {
  RunOutcome outcome;
  outcome.status = RunSystemSettings(
      application,
      [&outcome](const std::string &line) { outcome.lines.push_back(line); });
  return outcome;
}

// Covers: system-settings R19, Messages: with no display to connect to System
// Settings says so and exits 1.
void TestItSaysWhenThereIsNoDisplayToConnectTo() {
  ExpectSaysWhenThereIsNoDisplay(
      RunTheSettings, "system-settings: cannot connect to the display");
}

// Covers: system-settings R17, Messages: a window the toolkit refuses at the
// start is said, and System Settings exits 1.
void TestItSaysWhenItCannotMakeTheWindow() {
  ExpectSaysWhenItCannotMakeTheWindow(
      RunTheSettings, "system-settings: cannot make the window");
}

// Covers: system-settings R19, Messages: a connection that failed has its
// cause said after `Run`, with the status 1.
void TestItSaysWhyTheConnectionFailed() {
  ExpectSaysWhyTheConnectionFailed(RunTheSettings,
                                   "system-settings: cannot receive: errno 5");
}

// Covers: system-settings R16, R17, Messages: a connection that ends in order
// exits 1 with no cause and says nothing, after System Settings has shown its
// window.
void TestItShowsTheSettingsWindowAndSaysNothingWhenTheConnectionEnds() {
  ExpectOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder(
      RunTheSettings, "System Settings");
}

// Covers: system-settings R17: `reopen` with the window open makes no second
// one.
void TestReopenWithTheWindowOpenMakesNoSecondWindow() {
  Harness harness;
  harness.Script({Messages(app::Reopen{})});

  const RunOutcome outcome = RunTheSettings(harness.App());

  Expect(outcome.status == 1 && outcome.lines.empty());
  Expect(SentOf<app::CreateWindow>(harness.Platform()).size() == 1);
}

// Covers: system-settings R17: closing the window leaves System Settings
// running, and `reopen` shows the window again.
void TestReopenAfterTheWindowClosedShowsItAgain() {
  Harness harness;
  harness.Script({Messages(app::Close{1}), Messages(app::Reopen{})});

  const RunOutcome outcome = RunTheSettings(harness.App());

  Expect(outcome.status == 1 && outcome.lines.empty());
  const auto creates = SentOf<app::CreateWindow>(harness.Platform());
  Expect(creates.size() == 2);
  Expect(creates.at(1).title == "System Settings");
}

// Covers: system-settings R17, Messages: when the display refuses the window
// on `reopen` nothing opens, nothing is said, and System Settings carries on.
void TestAWindowRefusedOnReopenChangesNothingAndItCarriesOn() {
  Harness harness;
  const Size small{.width = 64, .height = 64};
  int environments = 0;
  std::size_t filled = 0;
  // The second `environment` comes after the window has closed: the display
  // is then full of other windows.
  harness.App().OnEnvironment([&](const solibre::toolkit::Environment &) {
    if (++environments == 2) {
      while (harness.App().CreateWindow("w", small, {.minimum = small})) {
        ++filled;
      }
    }
  });
  harness.Script({Messages(app::Close{1}), Messages(EnvironmentWithTheme()),
                  Messages(app::Reopen{})});

  const RunOutcome outcome = RunTheSettings(harness.App());

  Expect(outcome.status == 1 && outcome.lines.empty());
  Expect(filled > 0);
  // The window of the start, the ones that filled the display, and none for
  // the `reopen`.
  Expect(SentOf<app::CreateWindow>(harness.Platform()).size() == 1 + filled);
}

}  // namespace

int main() {
  TestItSaysWhenThereIsNoDisplayToConnectTo();
  TestItSaysWhenItCannotMakeTheWindow();
  TestItSaysWhyTheConnectionFailed();
  TestItShowsTheSettingsWindowAndSaysNothingWhenTheConnectionEnds();
  TestReopenWithTheWindowOpenMakesNoSecondWindow();
  TestReopenAfterTheWindowClosedShowsItAgain();
  TestAWindowRefusedOnReopenChangesNothingAndItCarriesOn();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
