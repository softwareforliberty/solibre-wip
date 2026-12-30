// Covers: desktop R9, R13, R14, R17, R19, R20, R21, text-editor R14,
// Covers: spreadsheet R31
//
// What the core keeps of each found app: its one run state, its pid from the
// helper's reply, each `Activate` case, quitting, the snapshot, and the apps
// record's lines.
#include "core/app_model.h"
#include "core/document_format.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/apps_record.h"
#include "core/found_apps.h"
#include "scene/menus.h"

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// The pids and counts are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Activation;
using solibre::display::AppFacts;
using solibre::display::AppModel;
using solibre::display::AppsRecordText;
using solibre::display::DocumentFormat;
using solibre::display::DocumentFormats;
using solibre::display::FoundApp;
using solibre::display::FoundApps;
using solibre::display::QuitAction;
using solibre::display::RunState;
using solibre::testing::Expect;

FoundApps Three() {
  std::vector<FoundApp> apps(3);
  apps[0].id = "org.a.one";
  apps[1].id = "org.a.two";
  apps[2].id = "org.a.three";
  return FoundApps(std::move(apps));
}

// An app that is running with a window shown, pid 40 + index.
void Run(AppModel &model, std::size_t index) {
  model.StartSent(index);
  model.Started(index, 40 + static_cast<int>(index));
  model.WindowShown(index);
}

void TestAStoppedAppIsStartedUnlessTheCoreIsAtItsLimit() {
  const AppModel model(Three());
  Expect(model.Activate(0, 0, false) == Activation::kStart);
  Expect(model.Activate(0, 0, true) == Activation::kAtLimit);
}

void TestAnAppWithItsStartPendingIsLeftAlone() {
  AppModel model(Three());
  model.StartSent(1);
  Expect(model.Activate(1, 0, false) == Activation::kNothing);
  Expect(model.Activate(1, 0, true) == Activation::kNothing);
  Expect(!model.Running(1) && model.Pid(1) == 0);
}

void TestAnAppRunningWithNoWindowShownYetIsLeftAlone() {
  AppModel model(Three());
  model.StartSent(0);
  model.Started(0, 41);
  Expect(model.Running(0) && model.Pid(0) == 41);
  Expect(model.Activate(0, 0, false) == Activation::kNothing);
}

void TestARunningAppWithWindowsIsRaised() {
  AppModel model(Three());
  Run(model, 0);
  Expect(model.Activate(0, 2, false) == Activation::kRaise);
  Expect(model.Activate(0, 2, true) == Activation::kRaise);
}

void TestARunningAppThatShowedAWindowAndHasNoneIsReopened() {
  AppModel model(Three());
  Run(model, 0);
  Expect(model.Activate(0, 0, false) == Activation::kReopen);
}

void TestTheStartsFailureLeavesTheAppStopped() {
  AppModel model(Three());
  model.StartSent(2);
  model.StartFailed(2);
  Expect(!model.Running(2) &&
         model.Activate(2, 0, false) == Activation::kStart);
  model.StartFailed(2);
  Expect(!model.Running(2));
}

void TestTheRepliesPidIsTheApps() {
  AppModel model(Three());
  model.StartSent(1);
  model.Started(1, 77);
  Expect(model.Pid(1) == 77 && model.Pid(0) == 0);
  Expect(model.Pids() == std::vector<std::int32_t>{77});
}

void TestARunsEndStopsItAndAStalePidChangesNothing() {
  AppModel model(Three());
  Run(model, 0);
  Run(model, 1);
  Expect(!model.Ended(99).has_value());
  Expect(model.Ended(41) == 1);
  Expect(!model.Running(1) && model.Running(0));
  Expect(!model.Ended(41).has_value());
  Expect(model.Activate(1, 0, false) == Activation::kStart);
  model.StartSent(1);
  model.Started(1, 51);
  Expect(!model.Ended(41).has_value() && model.Pid(1) == 51);
}

void TestAPendingStartIsNotEndedByAPid() {
  AppModel model(Three());
  model.StartSent(0);
  Expect(!model.Ended(0).has_value());
  Expect(model.Activate(0, 0, false) == Activation::kNothing);
}

void TestQuitSendsWhenResponsiveAndForceQuitsWhenNot() {
  AppModel model(Three());
  Expect(model.Quit(0, true) == QuitAction::kNothing);
  Run(model, 0);
  Expect(model.Quit(0, true) == QuitAction::kQuit);
  Expect(model.Quit(0, false) == QuitAction::kForceQuit);
  model.StartSent(1);
  Expect(model.Quit(1, true) == QuitAction::kNothing);
}

void TestTheFocusedAppIsKeptUntilItIsChanged() {
  AppModel model(Three());
  Expect(!model.Focused().has_value());
  model.Focused(2);
  Expect(model.Focused() == 2);
  model.Focused(std::nullopt);
  Expect(!model.Focused().has_value());
}

void TestARunsSettingsFlagGoesWithItsEnd() {
  AppModel model(Three());
  Run(model, 0);
  model.SetSettings(0, true);
  Expect(model.Settings(0) && !model.Settings(1));
  static_cast<void>(model.Ended(40));
  Expect(!model.Settings(0));
}

// R42: the shortcuts of the enabled items go with the run.
void TestARunsMenuShortcutsAreKeptWithItsRun() {
  AppModel model(Three());
  Run(model, 0);
  model.Shortcuts(0).Begin();
  model.Shortcuts(0).Add(
      {{.item = 7, .title = "Copy", .enabled = true, .shortcut = "Super+C"}});
  model.Shortcuts(0).End();
  const solibre::display::scene::Shortcut copy{.key = 'C', .shift = false};
  Expect(model.Shortcuts(0).Match(copy) == std::optional<std::uint32_t>(7));
  Expect(!model.Shortcuts(1).Match(copy).has_value());
  static_cast<void>(model.Ended(40));
  Expect(!model.Shortcuts(0).Match(copy).has_value());
}

void TestTheSnapshotGivesEachAppsStateWindowsAndPid() {
  AppModel model(Three());
  Run(model, 0);
  model.StartSent(1);
  model.StartSent(2);
  model.Started(2, 52);
  model.Focused(0);
  const std::vector<AppFacts> facts{{.windows = 3, .not_responding = true},
                                    {.windows = 0, .not_responding = false},
                                    {.windows = 0, .not_responding = false}};
  const auto view = model.Snapshot(facts);
  Expect(view.apps.size() == 3);
  Expect(view.apps[0].state == RunState::kNotResponding);
  Expect(view.apps[0].windows == 3 && view.apps[0].pid == 40 &&
         view.apps[0].focused);
  Expect(view.apps[1].state == RunState::kPending && view.apps[1].pid == 0);
  Expect(view.apps[2].state == RunState::kStarting && view.apps[2].pid == 52 &&
         !view.apps[2].focused);
  Expect(view.focused.app == 0);
}

void TestARunningAppThatRespondsIsRunningAndAStoppedOneStopped() {
  AppModel model(Three());
  Run(model, 1);
  const std::vector<AppFacts> facts(3);
  const auto view = model.Snapshot(facts);
  Expect(view.apps[1].state == RunState::kRunning);
  Expect(view.apps[0].state == RunState::kStopped);
  Expect(!view.focused.app.has_value());
}

void TestTheSnapshotCarriesTheFocusedAppsSettingsFlag() {
  AppModel model(Three());
  Run(model, 2);
  model.SetSettings(2, true);
  model.Focused(2);
  const std::vector<AppFacts> facts(3);
  Expect(model.Snapshot(facts).focused.settings);
  model.Focused(1);
  Expect(!model.Snapshot(facts).focused.settings);
}

void TestTheRecordHasALinePerRunningAppInDockOrder() {
  AppModel model(Three());
  Run(model, 2);
  model.StartSent(1);
  model.Started(1, 41);
  model.Focused(2);
  const std::vector<AppFacts> facts{{.windows = 0, .not_responding = false},
                                    {.windows = 0, .not_responding = false},
                                    {.windows = 2, .not_responding = true}};
  Expect(AppsRecordText(model.Apps(), model.Snapshot(facts)) ==
         "org.a.two 41 starting 0 0\n"
         "org.a.three 42 not-responding 1 2\n");
}

void TestTheRecordHasNoLineForAPendingStartOrAStoppedApp() {
  AppModel model(Three());
  model.StartSent(0);
  const std::vector<AppFacts> facts(3);
  Expect(AppsRecordText(model.Apps(), model.Snapshot(facts)).empty());
  Run(model, 1);
  Expect(AppsRecordText(model.Apps(), model.Snapshot(facts)) ==
         "org.a.two 41 running 0 0\n");
}

// The formats an app opens.
DocumentFormats Opens(std::initializer_list<DocumentFormat> formats) {
  DocumentFormats opens;
  for (const DocumentFormat format : formats) {
    static_cast<void>(opens.Add(format));
  }
  return opens;
}

// jscpd:ignore-start (a test names what it sets up)
void TestTheOpenerIsTheFirstAppInDockOrderThatOpensText() {
  std::vector<FoundApp> apps(3);
  apps[0].id = "org.a.one";
  apps[1].id = "org.a.two";
  apps[1].opens = Opens({DocumentFormat::kText});
  apps[2].id = "org.a.three";
  apps[2].opens = Opens({DocumentFormat::kText});
  const AppModel model{FoundApps(std::move(apps))};
  Expect(model.Opener(DocumentFormat::kText) == std::optional<std::size_t>(1));
}
// jscpd:ignore-end

void TestThereIsNoOpenerWhenNoAppOpensTheFormat() {
  const AppModel model(Three());
  Expect(!model.Opener(DocumentFormat::kText).has_value());
  Expect(!model.Opener(DocumentFormat::kCsv).has_value());
  Expect(!AppModel(FoundApps{}).Opener(DocumentFormat::kText).has_value());
}

void TestTheCsvOpenerIsTheFirstAppThatOpensCsvWhateverElseItOpens() {
  std::vector<FoundApp> apps(3);
  apps[0].opens = Opens({DocumentFormat::kText});
  apps[1].opens = Opens({DocumentFormat::kText, DocumentFormat::kCsv});
  apps[2].opens = Opens({DocumentFormat::kCsv});
  const AppModel model{FoundApps(std::move(apps))};
  Expect(model.Opener(DocumentFormat::kCsv) == std::optional<std::size_t>(1));
  Expect(model.Opener(DocumentFormat::kText) == std::optional<std::size_t>(0));
}

// An app that opens only csv is no text opener.
// jscpd:ignore-start (a test names what it sets up)
void TestAnAppThatOpensOnlyCsvIsNoTextOpener() {
  std::vector<FoundApp> apps(2);
  apps[0].opens = Opens({DocumentFormat::kCsv});
  apps[1].opens = Opens({DocumentFormat::kText});
  const AppModel model{FoundApps(std::move(apps))};
  Expect(model.Opener(DocumentFormat::kText) == std::optional<std::size_t>(1));
}
// jscpd:ignore-end

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheOpenerIsTheFirstAppInDockOrderThatOpensText();
  TestThereIsNoOpenerWhenNoAppOpensTheFormat();
  TestTheCsvOpenerIsTheFirstAppThatOpensCsvWhateverElseItOpens();
  TestAnAppThatOpensOnlyCsvIsNoTextOpener();
  TestAStoppedAppIsStartedUnlessTheCoreIsAtItsLimit();
  TestAnAppWithItsStartPendingIsLeftAlone();
  TestAnAppRunningWithNoWindowShownYetIsLeftAlone();
  TestARunningAppWithWindowsIsRaised();
  TestARunningAppThatShowedAWindowAndHasNoneIsReopened();
  TestTheStartsFailureLeavesTheAppStopped();
  TestTheRepliesPidIsTheApps();
  TestARunsEndStopsItAndAStalePidChangesNothing();
  TestAPendingStartIsNotEndedByAPid();
  TestQuitSendsWhenResponsiveAndForceQuitsWhenNot();
  TestTheFocusedAppIsKeptUntilItIsChanged();
  TestARunsSettingsFlagGoesWithItsEnd();
  TestARunsMenuShortcutsAreKeptWithItsRun();
  TestTheSnapshotGivesEachAppsStateWindowsAndPid();
  TestARunningAppThatRespondsIsRunningAndAStoppedOneStopped();
  TestTheSnapshotCarriesTheFocusedAppsSettingsFlag();
  TestTheRecordHasALinePerRunningAppInDockOrder();
  TestTheRecordHasNoLineForAPendingStartOrAStoppedApp();
  return check_status();
}
