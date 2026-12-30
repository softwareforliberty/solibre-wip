// Covers: desktop R13, R16, R17, R18, R19, R20, R21, R28, R29, R33, R34
// Covers: text-editor R14, R15, spreadsheet R31
//
// The app lifecycle over fakes of its two ports: activation and starts, ends,
// quit and force quit, the shortcuts' actions, the desktop's start, restart
// and feed, the messages kept for a worker with no channel, and the apps
// record. The output fake never calls back into the sessions, as the model
// doesn't: a call into them while an action runs fails the case.
#include "core/app_sessions.h"
#include "core/document_format.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/desktop_feed.h"
#include "core/focus_rules.h"
#include "core/found_apps.h"
#include "core/input_events.h"
#include "core/windows.h"
#include "scene/kept_messages.h"
#include "scene/menus.h"

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "found_app_fakes.h"

// The pids, times and counts are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AppSessions;
using solibre::display::Connection;
using solibre::display::DesktopDismiss;
using solibre::display::DesktopFoundApp;
using solibre::display::DesktopMessage;
using solibre::display::DocumentFormat;
using solibre::display::FoundApp;
using solibre::display::FoundApps;
using solibre::display::KeyPress;
using solibre::display::KeyRelease;
using solibre::display::SessionOutput;
using solibre::display::WindowKey;
using solibre::display::WindowKind;
using solibre::display::WindowSnapshot;
using solibre::display::WindowView;
using solibre::display::scene::KeptMessage;
using solibre::display::scene::MenuItemSpec;
using solibre::display::scene::MessageKind;
using solibre::display::testing::FoundAppOf;
using solibre::testing::Expect;

// The fakes and the rig are plain records of what the sessions did.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

// Set while one of the output's actions runs. The model calls into the
// sessions only at the end of an event, so a read of the view during an
// action is a call back, which fails the case.
struct ActionScope {
  explicit ActionScope(bool &active) : flag(active) {
    Expect(!active, "an action ran inside another");
    flag = true;
  }
  ~ActionScope() { flag = false; }
  ActionScope(const ActionScope &) = delete;
  ActionScope &operator=(const ActionScope &) = delete;
  ActionScope(ActionScope &&) = delete;
  ActionScope &operator=(ActionScope &&) = delete;
  bool &flag;
};

class FakeView : public WindowView {
 public:
  const bool *action_active = nullptr;
  WindowSnapshot snapshot;
  bool at_limit = false;
  bool desktop_held = false;
  bool desktop_ready = true;

  [[nodiscard]] WindowSnapshot Snapshot() const override {
    Expect(action_active == nullptr || !*action_active,
           "the view was read during an action");
    return snapshot;
  }
  [[nodiscard]] bool AtAppLimit() const override { return at_limit; }
  [[nodiscard]] bool DesktopHeld() const override { return desktop_held; }
  [[nodiscard]] bool DesktopReady() const override { return desktop_ready; }
};

class FakeOutput : public SessionOutput {
 public:
  bool active = false;
  std::vector<std::string> log;
  std::vector<std::string> lines;
  std::vector<std::pair<std::size_t, KeptMessage>> sent;
  std::vector<DesktopMessage> desktop;
  /// The apps asked for their menus, in order.
  std::vector<std::size_t> asked;
  std::vector<std::string> records;
  // Whether the connection takes messages, per app and for the desktop.
  bool apps_take = true;
  bool desktop_takes = true;
  bool record_written = true;

  void StartBundle(std::size_t app, const FoundApp &found) override {
    const ActionScope scope(active);
    log.push_back("start " + std::to_string(app) + " " + found.id);
  }
  void StartDesktop() override {
    const ActionScope scope(active);
    log.emplace_back("start-desktop");
  }
  void Signal(std::int32_t pid, std::int32_t signal) override {
    const ActionScope scope(active);
    log.push_back("signal " + std::to_string(pid) + " " +
                  std::to_string(signal));
  }
  bool SendToApp(std::size_t app, const KeptMessage &message) override {
    const ActionScope scope(active);
    if (apps_take) {
      sent.emplace_back(app, message);
    }
    return apps_take;
  }
  bool SendMenus(std::size_t app) override {
    const ActionScope scope(active);
    if (apps_take) {
      asked.push_back(app);
    }
    return apps_take;
  }
  bool SendToDesktop(const DesktopMessage &message) override {
    const ActionScope scope(active);
    if (desktop_takes) {
      desktop.push_back(message);
    }
    return desktop_takes;
  }
  void RaiseAndFocus(const std::vector<WindowKey> &keys) override {
    const ActionScope scope(active);
    std::string text = "raise";
    for (const WindowKey &key : keys) {
      text += " " + std::to_string(key.id);
    }
    log.push_back(text);
  }
  void FocusWindow(const std::optional<WindowKey> &key) override {
    const ActionScope scope(active);
    log.push_back("focus " + (key ? std::to_string(key->id) : "none"));
  }
  void CloseWindow(const WindowKey &key) override {
    const ActionScope scope(active);
    log.push_back("close " + std::to_string(key.id));
  }
  void EndFoundApp(std::size_t app) override {
    const ActionScope scope(active);
    log.push_back("end-app " + std::to_string(app));
  }
  void ForceEnd(std::size_t app) override {
    const ActionScope scope(active);
    log.push_back("force-end " + std::to_string(app));
  }
  void AppStopped(std::size_t app) override {
    const ActionScope scope(active);
    log.push_back("stopped " + std::to_string(app));
  }
  void EndDesktopConnection() override {
    const ActionScope scope(active);
    log.emplace_back("end-desktop");
  }
  void Print(const std::string &line) override {
    const ActionScope scope(active);
    lines.push_back(line);
  }
  bool WriteAppsRecord(const std::string &text) override {
    const ActionScope scope(active);
    records.push_back(text);
    return record_written;
  }
  [[nodiscard]] std::string Reason(int error) const override {
    return "errno " + std::to_string(error);
  }
};

// Three found apps, and the windows of the apps' current runs.
struct Rig {
  FakeView view;
  FakeOutput output;
  AppSessions sessions{view, output};

  Rig() {
    view.action_active = &output.active;
    std::vector<FoundApp> apps{FoundAppOf("one", "One"),
                               FoundAppOf("two", "Two"),
                               FoundAppOf("three", "Three")};
    static_cast<void>(apps[1].opens.Add(DocumentFormat::kText));
    static_cast<void>(apps[2].opens.Add(DocumentFormat::kCsv));
    sessions.SetApps(FoundApps(std::move(apps)));
    view.snapshot.apps.resize(3);
    for (auto &app : view.snapshot.apps) {
      app.connected = true;
    }
  }

  void Window(std::uint32_t id, Connection connection, std::size_t app,
              WindowKind kind = WindowKind::kNormal) {
    view.snapshot.stack.push_back({.key = WindowKey{.app = 1, .id = id},
                                   .kind = kind,
                                   .connection = connection,
                                   .app = app});
  }

  // Window 1, of app 0, which then has the keyboard focus.
  void FocusedWindowOfAppZero() {
    Window(1, Connection::kFoundApp, 0);
    sessions.OnFocused(WindowKey{.app = 1, .id = 1});
  }

  // Starts the app and answers with the pid.
  void Run(std::size_t app, std::int32_t pid) {
    static_cast<void>(sessions.Activate(app, 0));
    sessions.OnBundleReply(app, pid, 0);
  }

  // The app's menu set passes the core: one list of `items`, and the flag.
  void Menus(std::size_t app, bool settings,
             const std::vector<MenuItemSpec> &items) {
    sessions.OnMenusBegin(app);
    sessions.OnMenuItems(app, items);
    static_cast<void>(sessions.OnMenusEnd(app, settings));
  }

  void Clear() {
    output.log.clear();
    output.lines.clear();
    output.sent.clear();
    output.desktop.clear();
    output.asked.clear();
  }
};

// What the output recorded at `index`, or a blank where nothing was, so that a
// missing one fails its check rather than the program.
KeptMessage SentAt(const Rig &rig, std::size_t index) {
  const bool there = index < rig.output.sent.size();
  return there ? rig.output.sent[index].second
               : KeptMessage{MessageKind::kPicked, 0xdead};
}

std::string LineAt(const Rig &rig, std::size_t index) {
  return index < rig.output.lines.size() ? rig.output.lines[index]
                                         : std::string("(none)");
}

std::string RecordAt(const Rig &rig, std::size_t index) {
  return index < rig.output.records.size() ? rig.output.records[index]
                                           : std::string("(none)");
}

bool IsDismiss(const Rig &rig, std::size_t index) {
  return index < rig.output.desktop.size() &&
         std::holds_alternative<DesktopDismiss>(rig.output.desktop[index]);
}

// NOLINTEND(misc-non-private-member-variables-in-classes)

std::string LogOf(const Rig &rig) {
  std::string text;
  for (const std::string &line : rig.output.log) {
    text += line + "\n";
  }
  return text;
}

KeyPress Press(std::uint32_t keysym, std::uint32_t code,
               std::uint32_t level1 = 0, std::uint32_t level2 = 0) {
  KeyPress press;
  press.keysym = keysym;
  press.keycode = code;
  press.level1 = level1;
  press.level2 = level2;
  return press;
}

constexpr std::uint32_t kSuper = 0xffeb;

void HoldSuper(Rig &rig) { Expect(!rig.sessions.OnKey(Press(kSuper, 125), 0)); }

void TestActivatingAStoppedAppStartsItOnce() {
  Rig rig;
  Expect(!rig.sessions.Activate(1, 0).has_value());
  Expect(LogOf(rig) == "start 1 org.a.two\n");
  // With its start pending, activating again does nothing.
  rig.Clear();
  Expect(!rig.sessions.Activate(1, 5).has_value());
  Expect(LogOf(rig).empty());
}

void TestAtTheAppLimitNothingStartsAndTheLineSaysWhy() {
  Rig rig;
  rig.view.at_limit = true;
  Expect(!rig.sessions.Activate(0, 0).has_value());
  Expect(LogOf(rig).empty());
  Expect(rig.output.lines.size() == 1);
  Expect(LineAt(rig, 0) == "display-core: cannot start org.a.one: errno " +
                               std::to_string(EMFILE));
}

void TestTheRepliesPidIsTheAppsAndAFailureEndsItsConnection() {
  Rig rig;
  static_cast<void>(rig.sessions.Activate(0, 0));
  rig.sessions.OnBundleReply(0, 77, 10);
  Expect(rig.output.records.empty());
  rig.sessions.OnTime(10);
  Expect(rig.output.records.size() == 1);
  Expect(RecordAt(rig, 0) == "org.a.one 77 starting 0 0\n");
  rig.Clear();
  static_cast<void>(rig.sessions.Activate(2, 20));
  rig.sessions.OnBundleReply(2, std::unexpected(ENOENT), 20);
  Expect(LogOf(rig) == "start 2 org.a.three\nend-app 2\n");
  Expect(rig.output.lines.size() == 1 &&
         LineAt(rig, 0) == "display-core: cannot start org.a.three: errno " +
                               std::to_string(ENOENT));
  // The failed app can start again.
  rig.Clear();
  static_cast<void>(rig.sessions.Activate(2, 30));
  Expect(LogOf(rig) == "start 2 org.a.three\n");
}

void TestARunningAppWithWindowsIsRaisedAndTheOneWithNoneReopened() {
  Rig rig;
  rig.Run(0, 40);
  rig.sessions.OnWindowShown(0);
  rig.Window(1, Connection::kFoundApp, 0);
  rig.Window(2, Connection::kFoundApp, 1);
  rig.Window(3, Connection::kFoundApp, 0);
  rig.Clear();
  static_cast<void>(rig.sessions.Activate(0, 100));
  Expect(LogOf(rig) == "raise 1 3\n");
  Expect(rig.sessions.FocusedApp() == 0);
  rig.view.snapshot.stack.clear();
  rig.Clear();
  static_cast<void>(rig.sessions.Activate(0, 200));
  Expect(LogOf(rig) == "focus none\n");
  Expect(rig.output.sent.size() == 1 &&
         SentAt(rig, 0).kind == MessageKind::kReopen);
}

void TestARunningAppThatShowedNoWindowYetIsLeftAlone() {
  Rig rig;
  rig.Run(0, 40);
  rig.Clear();
  static_cast<void>(rig.sessions.Activate(0, 100));
  Expect(LogOf(rig).empty() && rig.output.sent.empty());
}

// Covers: desktop R21
void TestThePidsAreTheRunningAppsInDockOrderAndTheDesktopsWhileItRuns() {
  Rig rig;
  Expect(rig.sessions.Pids().empty());
  Expect(rig.sessions.DesktopPid() == 0);
  rig.Run(2, 30);
  rig.Run(0, 10);
  Expect(rig.sessions.Pids() == (std::vector<std::int32_t>{10, 30}));
  rig.sessions.StartDesktop(0);
  Expect(rig.sessions.DesktopPid() == 0);
  rig.sessions.OnDesktopReply(55, 0);
  Expect(rig.sessions.DesktopPid() == 55);
  rig.sessions.OnEnded(55, 100);
  Expect(rig.sessions.DesktopPid() == 0);
  rig.sessions.OnEnded(30, 100);
  Expect(rig.sessions.Pids() == (std::vector<std::int32_t>{10}));
  Expect(rig.sessions.Apps().Size() == 3);
}

void TestACallThatNamesAnAppPastTheFoundAppsGivesR34sProblem() {
  Rig rig;
  const char *problem = "app past the found apps";
  Expect(rig.sessions.Activate(3, 0) == problem);
  Expect(rig.sessions.Quit(3) == problem);
  Expect(rig.sessions.OpenSettings(3) == problem);
  Expect(rig.sessions.OpenAbout(3) == problem);
  Expect(rig.sessions.Pick(3, 1) == problem);
  Expect(LogOf(rig).empty());
}

void TestAnAppIndexJustPastTheFoundAppsIsIgnoredByTheRepliesAndEvents() {
  Rig rig;
  const std::size_t past = rig.sessions.Apps().Size();
  rig.sessions.OnBundleReply(past, 77, 10);
  rig.sessions.OnWindowShown(past);
  rig.sessions.OnMenusBegin(past);
  rig.sessions.OnMenuItems(past, {});
  Expect(!rig.sessions.OnMenusEnd(past, true));
  Expect(LogOf(rig).empty());
  Expect(rig.output.lines.empty());
  Expect(rig.sessions.Pids().empty());
}

void TestQuitSendsQuitToAResponsiveAppAndForceQuitsTheOtherKinds() {
  Rig rig;
  rig.Run(0, 40);
  rig.Run(1, 41);
  rig.Clear();
  Expect(!rig.sessions.Quit(0).has_value());
  Expect(rig.output.sent.size() == 1 &&
         SentAt(rig, 0).kind == MessageKind::kQuit);
  rig.output.sent.clear();
  // Not responding: the helper kills it and its windows go.
  rig.view.snapshot.apps[1].not_responding = true;
  Expect(!rig.sessions.Quit(1).has_value());
  Expect(LogOf(rig) == "signal 41 9\nforce-end 1\n");
  Expect(rig.output.sent.empty());
  // Its connection ended: the same.
  rig.Clear();
  rig.view.snapshot.apps[0].connected = false;
  static_cast<void>(rig.sessions.Quit(0));
  Expect(LogOf(rig) == "signal 40 9\nforce-end 0\n");
  // An app that isn't running: nothing.
  rig.Clear();
  static_cast<void>(rig.sessions.Quit(2));
  Expect(LogOf(rig).empty() && rig.output.sent.empty());
}

void TestAnAppEndingIsStoppedAndAStalePidChangesNothing() {
  Rig rig;
  rig.Run(0, 40);
  rig.Clear();
  rig.sessions.OnEnded(99, 100);
  Expect(LogOf(rig).empty());
  rig.sessions.OnEnded(40, 100);
  Expect(LogOf(rig) == "stopped 0\n");
  rig.sessions.OnEnded(40, 101);
  Expect(LogOf(rig) == "stopped 0\n");
}

void TestARelaunchBesideAStoppedAppsConnectionStartsAFreshRun() {
  Rig rig;
  rig.Run(0, 40);
  rig.sessions.OnWindowShown(0);
  // The stopped run's window stays, a leftover with no app (R14, R20).
  rig.Window(1, Connection::kStoppedApp, 0);
  rig.sessions.OnEnded(40, 100);
  rig.Clear();
  Expect(!rig.sessions.Activate(0, 200).has_value());
  Expect(LogOf(rig) == "start 0 org.a.one\n");
  rig.sessions.OnBundleReply(0, 55, 200);
  rig.sessions.OnTime(200);
  // The record counts only the new run's windows: none.
  Expect(RecordAt(rig, rig.output.records.size() - 1) ==
         "org.a.one 55 starting 0 0\n");
}

void TestTheFocusedAppStoppingFocusesTheTopWindowOfAnAppThatRuns() {
  Rig rig;
  rig.Run(0, 40);
  rig.Run(1, 41);
  rig.Window(1, Connection::kFoundApp, 0);
  rig.Window(2, Connection::kFoundApp, 1);
  rig.sessions.OnFocused(WindowKey{.app = 1, .id = 1});
  Expect(rig.sessions.FocusedApp() == 0);
  // App 0 stops: its window is now a leftover, and app 1's is the one left.
  rig.view.snapshot.stack[0].connection = Connection::kStoppedApp;
  rig.Clear();
  rig.sessions.OnEnded(40, 300);
  Expect(LogOf(rig) == "stopped 0\nfocus 2\n");
  Expect(rig.sessions.FocusedApp() == 1);
}

void TestTheFocusedAppStoppingWithNoAppRunningMakesTheFocusedAppNone() {
  Rig rig;
  rig.Run(0, 40);
  rig.FocusedWindowOfAppZero();
  rig.view.snapshot.stack[0].connection = Connection::kStoppedApp;
  rig.Clear();
  rig.sessions.OnEnded(40, 300);
  Expect(LogOf(rig) == "stopped 0\n");
  Expect(!rig.sessions.FocusedApp().has_value());
}

void TestTheFocusedAppFollowsTheWindowThatHasKeyboardFocus() {
  Rig rig;
  rig.Window(1, Connection::kFoundApp, 2);
  rig.Window(2, Connection::kDesktop, 0);
  rig.Window(3, Connection::kUnidentified, 0);
  rig.sessions.OnFocused(WindowKey{.app = 1, .id = 1});
  Expect(rig.sessions.FocusedApp() == 2);
  rig.sessions.OnFocused(WindowKey{.app = 1, .id = 2});
  Expect(rig.sessions.FocusedApp() == 2);
  rig.sessions.OnFocused(std::nullopt);
  Expect(rig.sessions.FocusedApp() == 2);
  rig.sessions.OnFocused(WindowKey{.app = 1, .id = 3});
  Expect(!rig.sessions.FocusedApp().has_value());
  Expect(rig.output.log.empty());
}

void TestSettingsAndPickReachOnlyWhatTheyShould() {
  Rig rig;
  rig.Run(0, 40);
  rig.FocusedWindowOfAppZero();
  rig.Menus(0, true,
            {{.item = 4, .title = "Go", .enabled = true, .shortcut = ""},
             {.item = 5, .title = "No", .enabled = false, .shortcut = ""}});
  rig.Clear();
  static_cast<void>(rig.sessions.OpenSettings(0));
  Expect(rig.output.sent.size() == 1 &&
         SentAt(rig, 0).kind == MessageKind::kSettings);
  rig.output.sent.clear();
  static_cast<void>(rig.sessions.Pick(0, 4));
  Expect(rig.output.sent.size() == 1 &&
         SentAt(rig, 0).kind == MessageKind::kPicked &&
         SentAt(rig, 0).item == 4);
  rig.output.sent.clear();
  // The core holds no menu: a pick of the focused app goes on whatever the
  // item, and the app's worker drops one that isn't enabled (file-tracking
  // R29). An app that isn't the focused one gets none.
  static_cast<void>(rig.sessions.Pick(0, 5));
  static_cast<void>(rig.sessions.Pick(0, 9));
  Expect(rig.output.sent.size() == 2 && SentAt(rig, 0).item == 5 &&
         SentAt(rig, 1).item == 9);
  rig.output.sent.clear();
  static_cast<void>(rig.sessions.Pick(1, 4));
  // An app that doesn't handle Settings, or doesn't run, gets none.
  static_cast<void>(rig.sessions.OpenSettings(1));
  Expect(rig.output.sent.empty());
}

// Covers: toolkit-parts R32: `about` goes to an app that runs, whatever its
// menus say, and none to an app that doesn't.
void TestOpenAboutSendsAboutToARunningAppOnly() {
  Rig rig;
  rig.Run(0, 40);
  rig.Clear();
  static_cast<void>(rig.sessions.OpenAbout(0));
  Expect(rig.output.sent.size() == 1 &&
         SentAt(rig, 0).kind == MessageKind::kAbout);
  rig.output.sent.clear();
  static_cast<void>(rig.sessions.OpenAbout(1));
  Expect(rig.output.sent.empty());
}

void TestSuperQQuitsTheFocusedAppAndTheKeyGoesNoFurther() {
  Rig rig;
  rig.Run(0, 40);
  rig.FocusedWindowOfAppZero();
  rig.view.snapshot.focused = WindowKey{.app = 1, .id = 1};
  rig.Clear();
  HoldSuper(rig);
  Expect(rig.sessions.OnKey(Press('q', 16, 'q', 'Q'), 10));
  Expect(rig.output.sent.size() == 1 &&
         SentAt(rig, 0).kind == MessageKind::kQuit);
  // Its repeat and release are taken and do nothing.
  Expect(rig.sessions.OnKey(Press('q', 16, 'q', 'Q'), 20));
  Expect(rig.sessions.OnKey(KeyRelease{.keysym = 'q', .keycode = 16}, 30));
  Expect(rig.output.sent.size() == 1);
}

void TestSuperQWithNoFocusedAppGoesOnAndSuperWClosesTheFocusedWindow() {
  Rig rig;
  HoldSuper(rig);
  Expect(!rig.sessions.OnKey(Press('q', 16, 'q', 'Q'), 10));
  rig.Window(7, Connection::kUnidentified, 0);
  rig.view.snapshot.focused = WindowKey{.app = 1, .id = 7};
  Expect(rig.sessions.OnKey(Press('w', 17, 'w', 'W'), 20));
  Expect(LogOf(rig) == "close 7\n");
}

// Covers: toolkit-parts R10
void TestSuperWDoesNothingForAWindowWithoutTheCloseButton() {
  Rig rig;
  rig.Window(7, Connection::kUnidentified, 0);
  rig.view.snapshot.stack.back().closable = false;
  rig.view.snapshot.focused = WindowKey{.app = 1, .id = 7};
  HoldSuper(rig);
  Expect(rig.sessions.OnKey(Press('w', 17, 'w', 'W'), 20));
  Expect(LogOf(rig).empty());
}

void TestATakenPressWithAMenuShownDismissesItFirstThenActsOnTheReturnWindow() {
  Rig rig;
  rig.Window(7, Connection::kUnidentified, 0);
  rig.Window(8, Connection::kDesktop, 0, WindowKind::kMenu);
  rig.view.snapshot.menu_shown = true;
  rig.view.snapshot.menu_return = WindowKey{.app = 1, .id = 7};
  rig.view.snapshot.focused = WindowKey{.app = 1, .id = 8};
  HoldSuper(rig);
  Expect(rig.sessions.OnKey(Press('w', 17, 'w', 'W'), 10));
  Expect(IsDismiss(rig, 0));
  Expect(LogOf(rig) == "close 7\n");
}

// Covers: file-tracking R42: a focus change to an app asks its worker for its
// menus, once the desktop's worker has taken what it was proposed.
void TestAFocusChangeAsksTheAppForItsMenusOnceTheDesktopTookTheFeed() {
  Rig rig;
  rig.Run(0, 40);
  rig.Window(1, Connection::kFoundApp, 0);
  rig.view.desktop_ready = false;
  rig.sessions.OnFocused(WindowKey{.app = 1, .id = 1});
  rig.sessions.Pump(10);
  Expect(rig.output.asked.empty());
  rig.view.desktop_ready = true;
  rig.sessions.Pump(20);
  Expect(rig.output.asked == std::vector<std::size_t>{0});
  rig.sessions.Pump(30);
  Expect(rig.output.asked.size() == 1);
}

// Covers: file-tracking R42: a worker with no channel is asked again later.
void TestTheAskIsKeptWhileTheAppsWorkerHasNoChannel() {
  Rig rig;
  rig.Run(0, 40);
  rig.Window(1, Connection::kFoundApp, 0);
  rig.output.apps_take = false;
  rig.sessions.OnFocused(WindowKey{.app = 1, .id = 1});
  rig.sessions.Pump(10);
  Expect(rig.output.asked.empty());
  rig.output.apps_take = true;
  rig.sessions.OnTime(26);
  Expect(rig.output.asked == std::vector<std::size_t>{0});
}

// Covers: file-tracking R42: a set that the desktop's worker refused, or a
// new desktop, is asked for again, for the focused app alone.
void TestAnAskAgainReachesOnlyTheFocusedApp() {
  Rig rig;
  rig.Run(0, 40);
  rig.Run(1, 41);
  rig.FocusedWindowOfAppZero();
  rig.sessions.Pump(10);
  rig.Clear();
  rig.sessions.AskAgain(1);
  rig.sessions.Pump(20);
  Expect(rig.output.asked.empty());
  rig.sessions.AskAgain(0);
  rig.sessions.Pump(30);
  Expect(rig.output.asked == std::vector<std::size_t>{0});
  // Another app's ask doesn't replace the focused app's, still waiting.
  rig.Clear();
  rig.sessions.AskAgain(0);
  rig.sessions.AskAgain(1);
  rig.sessions.Pump(35);
  Expect(rig.output.asked == std::vector<std::size_t>{0});
  rig.Clear();
  rig.sessions.OnDesktopConnectionEnded();
  rig.sessions.Pump(40);
  Expect(rig.output.asked == std::vector<std::size_t>{0});
}

// Covers: file-tracking R42: a set that changes whether the app handles
// Settings is asked for again, since the desktop was told the old flag.
void TestASetThatChangesTheSettingsFlagIsAskedForAgain() {
  Rig rig;
  rig.Run(0, 40);
  rig.FocusedWindowOfAppZero();
  rig.sessions.Pump(10);
  rig.Clear();
  rig.sessions.OnMenusBegin(0);
  Expect(rig.sessions.OnMenusEnd(0, true));
  Expect(rig.sessions.Settings(0));
  rig.sessions.Pump(20);
  Expect(rig.output.asked == std::vector<std::size_t>{0});
  rig.Clear();
  rig.sessions.OnMenusBegin(0);
  Expect(!rig.sessions.OnMenusEnd(0, true));
  rig.sessions.Pump(30);
  Expect(rig.output.asked.empty());
}

void TestAnItemsShortcutPicksItForTheFocusedApp() {
  Rig rig;
  rig.Run(1, 41);
  rig.Window(1, Connection::kFoundApp, 1);
  rig.sessions.OnFocused(WindowKey{.app = 1, .id = 1});
  rig.Menus(
      1, false,
      {{.item = 6, .title = "Copy", .enabled = true, .shortcut = "Super+C"}});
  rig.view.snapshot.focused = WindowKey{.app = 1, .id = 1};
  rig.Clear();
  HoldSuper(rig);
  Expect(rig.sessions.OnKey(Press('c', 46, 'c', 'C'), 10));
  Expect(rig.output.sent.size() == 1 &&
         (rig.output.sent.empty() ? 9 : rig.output.sent[0].first) == 1 &&
         SentAt(rig, 0).item == 6);
}

void TestMessagesAreKeptWhileTheWorkerHasNoChannelThenSentInOrder() {
  Rig rig;
  rig.Run(0, 40);
  rig.output.apps_take = false;
  static_cast<void>(rig.sessions.Quit(0));
  static_cast<void>(rig.sessions.Quit(0));
  rig.view.snapshot.apps[0].not_responding = false;
  rig.Menus(0, true, {});
  static_cast<void>(rig.sessions.OpenSettings(0));
  rig.sessions.OnTime(1000);
  // Still no channel: tried again 16 ms later.
  Expect(rig.sessions.NextDeadline() == 1016);
  rig.output.apps_take = true;
  rig.sessions.OnTime(1016);
  Expect(rig.output.sent.size() == 2);
  Expect(SentAt(rig, 0).kind == MessageKind::kQuit);
  Expect(SentAt(rig, 1).kind == MessageKind::kSettings);
  // Sent once: another round sends nothing more.
  rig.sessions.OnTime(1032);
  Expect(rig.output.sent.size() == 2);
}

void TestWhatWasKeptForAnAppIsDroppedWhenItStops() {
  Rig rig;
  rig.Run(0, 40);
  rig.output.apps_take = false;
  static_cast<void>(rig.sessions.Quit(0));
  rig.sessions.OnEnded(40, 100);
  rig.output.apps_take = true;
  rig.sessions.Pump(200);
  Expect(rig.output.sent.empty());
}

// The `open` messages that were sent, as their paths.
std::vector<std::string> OpenPaths(const Rig &rig) {
  std::vector<std::string> paths;
  for (const auto &[app, message] : rig.output.sent) {
    if (message.kind == MessageKind::kOpen) {
      paths.push_back(std::to_string(app) + " " + message.path);
    }
  }
  return paths;
}

void TestAnOpenIsSentToARunningOpener() {
  Rig rig;
  rig.Run(1, 41);
  rig.Clear();
  rig.sessions.OpenDocument("/users/u/a.txt", 0);
  Expect(OpenPaths(rig) == std::vector<std::string>{"1 /users/u/a.txt"});
  Expect(rig.output.log.empty());
}

void TestACsvPathGoesToTheAppThatOpensCsvAndAnyOtherToTheTextOne() {
  Rig rig;
  rig.Run(1, 41);
  rig.Run(2, 42);
  rig.Clear();
  rig.sessions.OpenDocument("/users/u/sums.csv", 0);
  rig.sessions.OpenDocument("/users/u/SUMS.CSV", 0);
  rig.sessions.OpenDocument("/users/u/a.txt", 0);
  rig.sessions.OpenDocument("/users/u/old.csv/a.txt", 0);
  const std::vector<std::string> expected{
      "2 /users/u/sums.csv", "2 /users/u/SUMS.CSV", "1 /users/u/a.txt",
      "1 /users/u/old.csv/a.txt"};
  Expect(OpenPaths(rig) == expected);
}

void TestAnOpenOfACsvPathStartsTheStoppedCsvOpener() {
  Rig rig;
  rig.output.apps_take = false;
  rig.sessions.OpenDocument("/users/u/sums.csv", 0);
  Expect(LogOf(rig) == "start 2 org.a.three\n");
  Expect(rig.sessions.Opening(2) && !rig.sessions.Opening(1));
}

void TestACsvPathWithNoCsvOpenerPrintsItsLine() {
  Rig rig;
  std::vector<FoundApp> apps(2);
  static_cast<void>(apps[1].opens.Add(DocumentFormat::kText));
  rig.sessions.SetApps(FoundApps(std::move(apps)));
  rig.sessions.OpenDocument("/users/u/sums.csv", 0);
  Expect(rig.output.lines.size() == 1);
  Expect(LineAt(rig, 0) == "display-core: no app opens /users/u/sums.csv");
  Expect(rig.output.log.empty() && rig.output.sent.empty());
}

void TestAnOpenForAStoppedOpenerStartsItWithoutActivatingIt() {
  Rig rig;
  rig.output.apps_take = false;
  rig.sessions.OpenDocument("/users/u/a.txt", 0);
  Expect(LogOf(rig) == "start 1 org.a.two\n");
  Expect(rig.sessions.Opening(1));
  Expect(!rig.sessions.Opening(0));
  rig.sessions.OnBundleReply(1, 41, 0);
  rig.output.apps_take = true;
  rig.sessions.OnTime(16);
  Expect(OpenPaths(rig) == std::vector<std::string>{"1 /users/u/a.txt"});
  // Nothing was raised or focused, and the app is not the focused one.
  Expect(LogOf(rig) == "start 1 org.a.two\n");
  Expect(!rig.sessions.FocusedApp().has_value());
}

void TestAnOpenWhileTheStartIsPendingWaitsForTheStart() {
  Rig rig;
  rig.output.apps_take = false;
  static_cast<void>(rig.sessions.Activate(1, 0));
  Expect(!rig.sessions.Opening(1));
  rig.sessions.OpenDocument("/users/u/a.txt", 0);
  Expect(LogOf(rig) == "start 1 org.a.two\n");
  Expect(rig.sessions.Opening(1));
  rig.output.apps_take = true;
  rig.sessions.OnBundleReply(1, 41, 0);
  Expect(OpenPaths(rig) == std::vector<std::string>{"1 /users/u/a.txt"});
  Expect(!rig.sessions.Opening(1));
}

void TestAtMostEightOpensAreKeptInOrderAndANinthIsDropped() {
  Rig rig;
  rig.output.apps_take = false;
  for (int index = 1; index <= 9; ++index) {
    rig.sessions.OpenDocument("/f" + std::to_string(index), 0);
  }
  // One start only.
  Expect(LogOf(rig) == "start 1 org.a.two\n");
  rig.sessions.OnBundleReply(1, 41, 0);
  rig.output.apps_take = true;
  rig.sessions.OnTime(16);
  const std::vector<std::string> expected{"1 /f1", "1 /f2", "1 /f3", "1 /f4",
                                          "1 /f5", "1 /f6", "1 /f7", "1 /f8"};
  Expect(OpenPaths(rig) == expected);
}

void TestAStartThatFailsDropsItsKeptOpensSoALaterStartIsNotOpening() {
  Rig rig;
  rig.output.apps_take = false;
  rig.sessions.OpenDocument("/f1", 0);
  Expect(rig.sessions.Opening(1));
  rig.sessions.OnBundleReply(1, std::unexpected(EMFILE), 0);
  Expect(!rig.sessions.Opening(1));
  static_cast<void>(rig.sessions.Activate(1, 0));
  Expect(!rig.sessions.Opening(1));
  rig.sessions.OnBundleReply(1, 41, 0);
  rig.output.apps_take = true;
  rig.sessions.OnTime(16);
  Expect(OpenPaths(rig).empty());
}

void TestAnOpenAtTheAppLimitKeepsNothingSoALaterStartIsNotOpening() {
  Rig rig;
  rig.view.at_limit = true;
  rig.sessions.OpenDocument("/f1", 0);
  Expect(LineAt(rig, 0) == "display-core: cannot start org.a.two: errno 24");
  Expect(!rig.sessions.Opening(1));
  rig.view.at_limit = false;
  static_cast<void>(rig.sessions.Activate(1, 0));
  Expect(!rig.sessions.Opening(1));
}

void TestAnOpenWithNoOpenerPrintsItsLineWithTheEscapedPath() {
  Rig rig;
  rig.sessions.SetApps(FoundApps(std::vector<FoundApp>(2)));
  rig.sessions.OpenDocument("/users/u/a\nb", 0);
  Expect(rig.output.lines.size() == 1);
  Expect(LineAt(rig, 0) == "display-core: no app opens /users/u/a\\x0ab");
  Expect(rig.output.log.empty() && rig.output.sent.empty());
}

void TestTheDesktopIsStartedOnceAndRestartedOneSecondAfterAnEnd() {
  Rig rig;
  rig.sessions.StartDesktop(0);
  rig.sessions.StartDesktop(0);
  Expect(LogOf(rig) == "start-desktop\n");
  rig.sessions.OnDesktopReply(300, 5);
  rig.Clear();
  rig.sessions.OnEnded(300, 1000);
  Expect(LogOf(rig) == "end-desktop\n");
  rig.sessions.OnTime(1000);
  Expect(rig.sessions.NextDeadline() == 2000);
  rig.Clear();
  rig.sessions.OnTime(1999);
  Expect(LogOf(rig).empty());
  rig.sessions.OnTime(2000);
  Expect(LogOf(rig) == "start-desktop\n");
}

void TestAFailedDesktopStartIsPrintedAndTriedAgain() {
  Rig rig;
  rig.sessions.StartDesktop(0);
  rig.sessions.OnDesktopReply(std::unexpected(ENOENT), 10);
  rig.sessions.OnTime(10);
  Expect(rig.output.lines.size() == 1 &&
         LineAt(rig, 0) == "display-core: cannot start the desktop: errno " +
                               std::to_string(ENOENT));
  Expect(rig.sessions.NextDeadline() == 1010);
}

void TestTheFourthEndInAMinuteSaysTheDesktopKeepsFailingOnceAndStopsStarting() {
  Rig rig;
  for (int round = 0; round < 3; ++round) {
    const std::int64_t at = static_cast<std::int64_t>(round) * 2000;
    rig.sessions.OnTime(at);
    rig.sessions.StartDesktop(at);
    rig.sessions.OnDesktopReply(300 + round, at);
    rig.sessions.OnEnded(300 + round, at + 500);
  }
  rig.sessions.OnTime(6000);
  rig.sessions.StartDesktop(6000);
  rig.sessions.OnDesktopReply(309, 6000);
  rig.Clear();
  rig.sessions.OnEnded(309, 6500);
  Expect(rig.output.lines.size() == 1 &&
         LineAt(rig, 0) == "display-core: the desktop keeps failing");
  Expect(rig.sessions.NextDeadline().value_or(0) < 7000);
  rig.Clear();
  rig.sessions.OnTime(100000);
  rig.sessions.StartDesktop(100000);
  Expect(LogOf(rig).empty());
}

void TestADesktopConnectionThatEndsWhileItsProcessRunsIsKilled() {
  Rig rig;
  rig.sessions.StartDesktop(0);
  rig.sessions.OnDesktopReply(300, 0);
  rig.Clear();
  rig.sessions.OnDesktopConnectionEnded();
  Expect(LogOf(rig) == "end-desktop\nsignal 300 9\n");
}

void TestADesktopStartWaitsForAHeldConnectionToEnd() {
  Rig rig;
  rig.view.desktop_held = true;
  rig.sessions.StartDesktop(0);
  Expect(LogOf(rig).empty());
}

void TestTheFeedSendsEachChangeOnceAndAgainForANewDesktop() {
  Rig rig;
  rig.sessions.Pump(0);
  // 3 found apps, 3 states, then the focused set of 2.
  Expect(rig.output.desktop.size() == 8);
  Expect(!rig.output.desktop.empty() &&
         std::holds_alternative<DesktopFoundApp>(rig.output.desktop[0]));
  rig.output.desktop.clear();
  rig.sessions.Pump(10);
  Expect(rig.output.desktop.empty());
  rig.Run(0, 40);
  Expect(rig.output.desktop.size() == 1);
  rig.output.desktop.clear();
  rig.sessions.StartDesktop(20);
  rig.sessions.OnDesktopReply(300, 20);
  Expect(rig.output.desktop.size() == 8);
}

void TestARefusedFeedMessageIsTriedAgainSixteenMillisecondsLater() {
  Rig rig;
  rig.output.desktop_takes = false;
  rig.sessions.OnTime(100);
  Expect(rig.output.desktop.empty());
  Expect(rig.sessions.NextDeadline() == 116);
  rig.output.desktop_takes = true;
  rig.sessions.OnTime(116);
  Expect(rig.output.desktop.size() == 8);
  Expect(rig.sessions.NextDeadline() != 132);
}

void TestNothingIsSentWhileTheDesktopsWorkerIsNotReady() {
  Rig rig;
  rig.view.desktop_ready = false;
  rig.sessions.Pump(0);
  Expect(rig.output.desktop.empty());
  Expect(rig.sessions.NextDeadline().value_or(0) == 0);
}

void TestTheRecordIsWrittenWhenItChangesAndAtMostOnceASecond() {
  Rig rig;
  rig.sessions.Pump(0);
  Expect(rig.sessions.NextDeadline() == 0);
  rig.sessions.OnTime(0);
  // The first change writes the empty record at once.
  Expect(rig.output.records.size() == 1 && RecordAt(rig, 0).empty());
  rig.Run(0, 40);
  Expect(rig.sessions.NextDeadline() == 1000);
  rig.sessions.OnTime(500);
  Expect(rig.output.records.size() == 1);
  rig.sessions.OnTime(1000);
  Expect(rig.output.records.size() == 2);
  Expect(RecordAt(rig, 1) == "org.a.one 40 starting 0 0\n");
  Expect(!rig.sessions.NextDeadline().has_value());
}

void TestTheRecordShowsTheSecondAppsOwnWindowsAndWhetherItAnswers() {
  Rig rig;
  rig.Run(1, 41);
  rig.sessions.OnWindowShown(1);
  rig.Window(1, Connection::kFoundApp, 1);
  rig.view.snapshot.apps[1].not_responding = true;
  rig.sessions.Pump(0);
  rig.sessions.OnTime(0);
  Expect(rig.output.records.size() == 1);
  Expect(RecordAt(rig, 0) == "org.a.two 41 not-responding 0 1\n");
}

void TestAMessageKeptForTheSecondAppIsSentWhenItsWorkerTakesIt() {
  Rig rig;
  rig.Run(1, 41);
  rig.output.apps_take = false;
  static_cast<void>(rig.sessions.Quit(1));
  rig.sessions.OnTime(1000);
  Expect(rig.sessions.NextDeadline() == 1016);
  rig.output.apps_take = true;
  rig.sessions.OnTime(1016);
  Expect(rig.output.sent.size() == 1);
  Expect(!rig.output.sent.empty() && rig.output.sent[0].first == 1);
  Expect(SentAt(rig, 0).kind == MessageKind::kQuit);
}

void TestAFailedRecordWriteIsTriedAgainAfterASecond() {
  Rig rig;
  rig.output.record_written = false;
  rig.sessions.Pump(0);
  rig.sessions.OnTime(0);
  Expect(rig.sessions.NextDeadline() == 1000);
  rig.output.record_written = true;
  rig.sessions.OnTime(1000);
  Expect(rig.output.records.size() == 2);
  Expect(!rig.sessions.NextDeadline().has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnOpenIsSentToARunningOpener();
  TestACsvPathGoesToTheAppThatOpensCsvAndAnyOtherToTheTextOne();
  TestAnOpenOfACsvPathStartsTheStoppedCsvOpener();
  TestACsvPathWithNoCsvOpenerPrintsItsLine();
  TestAnOpenForAStoppedOpenerStartsItWithoutActivatingIt();
  TestAnOpenWhileTheStartIsPendingWaitsForTheStart();
  TestAtMostEightOpensAreKeptInOrderAndANinthIsDropped();
  TestAStartThatFailsDropsItsKeptOpensSoALaterStartIsNotOpening();
  TestAnOpenAtTheAppLimitKeepsNothingSoALaterStartIsNotOpening();
  TestAnOpenWithNoOpenerPrintsItsLineWithTheEscapedPath();
  TestActivatingAStoppedAppStartsItOnce();
  TestAtTheAppLimitNothingStartsAndTheLineSaysWhy();
  TestTheRepliesPidIsTheAppsAndAFailureEndsItsConnection();
  TestARunningAppWithWindowsIsRaisedAndTheOneWithNoneReopened();
  TestARunningAppThatShowedNoWindowYetIsLeftAlone();
  TestThePidsAreTheRunningAppsInDockOrderAndTheDesktopsWhileItRuns();
  TestACallThatNamesAnAppPastTheFoundAppsGivesR34sProblem();
  TestAnAppIndexJustPastTheFoundAppsIsIgnoredByTheRepliesAndEvents();
  TestQuitSendsQuitToAResponsiveAppAndForceQuitsTheOtherKinds();
  TestAnAppEndingIsStoppedAndAStalePidChangesNothing();
  TestARelaunchBesideAStoppedAppsConnectionStartsAFreshRun();
  TestTheFocusedAppStoppingFocusesTheTopWindowOfAnAppThatRuns();
  TestTheFocusedAppStoppingWithNoAppRunningMakesTheFocusedAppNone();
  TestTheFocusedAppFollowsTheWindowThatHasKeyboardFocus();
  TestSettingsAndPickReachOnlyWhatTheyShould();
  TestAFocusChangeAsksTheAppForItsMenusOnceTheDesktopTookTheFeed();
  TestTheAskIsKeptWhileTheAppsWorkerHasNoChannel();
  TestAnAskAgainReachesOnlyTheFocusedApp();
  TestASetThatChangesTheSettingsFlagIsAskedForAgain();
  TestOpenAboutSendsAboutToARunningAppOnly();
  TestSuperQQuitsTheFocusedAppAndTheKeyGoesNoFurther();
  TestSuperQWithNoFocusedAppGoesOnAndSuperWClosesTheFocusedWindow();
  TestSuperWDoesNothingForAWindowWithoutTheCloseButton();
  TestATakenPressWithAMenuShownDismissesItFirstThenActsOnTheReturnWindow();
  TestAnItemsShortcutPicksItForTheFocusedApp();
  TestMessagesAreKeptWhileTheWorkerHasNoChannelThenSentInOrder();
  TestWhatWasKeptForAnAppIsDroppedWhenItStops();
  TestTheDesktopIsStartedOnceAndRestartedOneSecondAfterAnEnd();
  TestAFailedDesktopStartIsPrintedAndTriedAgain();
  TestTheFourthEndInAMinuteSaysTheDesktopKeepsFailingOnceAndStopsStarting();
  TestADesktopConnectionThatEndsWhileItsProcessRunsIsKilled();
  TestADesktopStartWaitsForAHeldConnectionToEnd();
  TestTheFeedSendsEachChangeOnceAndAgainForANewDesktop();
  TestARefusedFeedMessageIsTriedAgainSixteenMillisecondsLater();
  TestNothingIsSentWhileTheDesktopsWorkerIsNotReady();
  TestTheRecordIsWrittenWhenItChangesAndAtMostOnceASecond();
  TestTheRecordShowsTheSecondAppsOwnWindowsAndWhetherItAnswers();
  TestAMessageKeptForTheSecondAppIsSentWhenItsWorkerTakesIt();
  TestAFailedRecordWriteIsTriedAgainAfterASecond();
  return check_status();
}
