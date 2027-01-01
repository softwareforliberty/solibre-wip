// Covers: toolkit-demo R52, R53, R54, R55, R57, system-settings R15,
// toolkit-parts R44, R47, R50, R52
//
// The toolkit's loop as a driver over fake ports: the handshake and the held
// first transaction, one `commit` for a turn's changes and none when nothing
// changed, a `pong` in its place after the callbacks before its `ping`, the
// replay for a new session, posts from another thread, timers, and the three
// ways `Run` ends.
#include "core/toolkit_core.h"

#include <unistd.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "../support.h"
#include "core/area_copy.h"
#include "core/edits.h"
#include "core/events.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "core/rows.h"
#include "core/typing_steps.h"
#include "core/window_model.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "scene/limits.h"
#include "scene/rules.h"
#include "solibre/toolkit/types.h"

// The numbers are ids, serials and milliseconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace scene = solibre::display::scene;
using scene::Kind;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::toolkit::AboutValues;
using solibre::toolkit::Environment;
using solibre::toolkit::Size;
using solibre::toolkit::Variant;
using solibre::toolkit::detail::AppEvents;
using solibre::toolkit::detail::FieldKey;
using solibre::toolkit::detail::Message;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::detail::Outbound;
namespace edit = solibre::toolkit::detail::edit;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::StackEvents;
using solibre::toolkit::detail::ToolkitCore;
using solibre::toolkit::detail::WindowKind;
using solibre::toolkit::detail::WindowModel;
using solibre::toolkit::detail::WindowSpec;
using solibre::toolkit::testing::EnvironmentWithTheme;
using solibre::toolkit::testing::FakeNodeEvents;
using solibre::toolkit::testing::FakePlatform;
using solibre::toolkit::testing::FakeWindowEvents;
using solibre::toolkit::testing::Handshake;
using solibre::toolkit::testing::MakeNode;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::TakePresses;
using solibre::toolkit::testing::TitledSpec;
using solibre::toolkit::testing::WorkerHello;
using std::chrono::milliseconds;

// The messages' names in the order of the variant that holds them.
constexpr std::array<std::string_view, 54> kNames{"hello",
                                                  "join",
                                                  "create-window",
                                                  "destroy-window",
                                                  "node-add",
                                                  "set-box",
                                                  "set-text",
                                                  "set-surface",
                                                  "set-region",
                                                  "node-remove",
                                                  "commit",
                                                  "set-button",
                                                  "set-scroll",
                                                  "set-list",
                                                  "set-field",
                                                  "set-transition",
                                                  "animate",
                                                  "stop-animation",
                                                  "pong",
                                                  "set-app",
                                                  "set-menu",
                                                  "remove-menu",
                                                  "set-title",
                                                  "activate",
                                                  "quit-app",
                                                  "open-settings",
                                                  "pick",
                                                  "raise-window",
                                                  "set-text-area",
                                                  "set-area-text",
                                                  "open-document",
                                                  "set-switch",
                                                  "set-variant",
                                                  "focus-field",
                                                  "clear-focus",
                                                  "scroll-to-row",
                                                  "set-grid",
                                                  "set-cells",
                                                  "select-cell",
                                                  "open-edit",
                                                  "end-edit",
                                                  "open-pop-up",
                                                  "open-about",
                                                  "set-tooltip",
                                                  "set-choice",
                                                  "scroll-to",
                                                  "set-divider",
                                                  "set-field-text",
                                                  "change-area-text",
                                                  "set-caret",
                                                  "grid-draw-pending",
                                                  "grid-draw-commit",
                                                  "menu-items",
                                                  "menu-items-end"};
static_assert(kNames.size() == std::variant_size_v<Message>);

// What was sent, by name, one space between.
std::string Trace(const FakePlatform &platform) {
  std::string trace;
  for (const Message &message : platform.Sent()) {
    trace += (trace.empty() ? "" : " ");
    trace += kNames.at(message.index());
  }
  return trace;
}

// The tests read what the fakes and fixtures keep.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// The application's side of the loop: which windows it was told to destroy,
// and what the worker told it of the app.
class FakeApp final : public AppEvents {
 public:
  void DestroyWindow(std::uint32_t window) override {
    destroyed.push_back(window);
  }
  void OnEnvironment(const Environment &next) override {
    environments.push_back(next);
  }
  [[nodiscard]] bool OnQuit() override {
    ++quits;
    return allow_quit;
  }
  void OnVariant(Variant variant) override { variants.push_back(variant); }
  void OnReopen() override { ++reopens; }
  void OnSettings() override { ++settings; }
  void OnAbout() override { ++abouts; }
  [[nodiscard]] std::vector<Outbound> FlushMenus() override {
    return std::exchange(waiting_menus, {});
  }
  [[nodiscard]] std::vector<Outbound> ReplayMenus() override {
    ++menu_replays;
    return replayed_menus;
  }
  void Picked(std::uint32_t item) override { picked.push_back(item); }
  [[nodiscard]] bool OnOpen(const std::string &path) override {
    opened.push_back(path);
    return takes_opens;
  }
  [[nodiscard]] StackEvents *AppStack() override { return app_stack; }
  [[nodiscard]] StackEvents &OwnStackOf(const FieldKey & /*field*/) override {
    return own_stack;
  }
  void OwnStackGone(const FieldKey & /*field*/) override {}
  void EndTurn() override {
    ends.emplace_back("end");
    if (menu_at_end) {
      waiting_menus.emplace_back(
          app::SetMenu{.menu = 0, .title = "Edit", .count = {}}, nullptr);
    }
  }

  StackEvents *app_stack = nullptr;
  solibre::toolkit::testing::FakeStack own_stack;
  std::vector<std::string> ends;
  bool menu_at_end = false;

  // What the menus have waiting for the next flush, and what they replay.
  std::vector<Outbound> waiting_menus;
  std::vector<Outbound> replayed_menus;
  int menu_replays = 0;
  std::vector<std::uint32_t> picked;
  std::vector<std::string> opened;
  bool takes_opens = false;
  std::vector<std::uint32_t> destroyed;
  std::vector<Environment> environments;
  std::vector<Variant> variants;
  bool allow_quit = true;
  int quits = 0;
  int reopens = 0;
  int settings = 0;
  int abouts = 0;
};

// A loop, and windows made as the application makes them.
struct Loop {
  FakePlatform platform;
  FakeApp app;
  ToolkitCore core{platform, app};

  // Runs a turn that brings the handshake.
  std::optional<int> Connect(std::uint32_t session = 0) {
    return core.Turn(Handshake(session));
  }
};

// A window of the loop, registered, with its events.
struct Win {
  FakeWindowEvents events;
  WindowModel model;

  explicit Win(ToolkitCore &core)
      : model(core.NextWindowId(), TitledSpec(), &events, core.Changes()) {
    core.Register(model);
  }
};

// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

void TestWindowsAreCountedByKindAndTheirPixelsAreSummed() {
  Loop loop;
  const Win first(loop.core);
  const Win second(loop.core);
  WindowSpec bar_spec = TitledSpec();
  bar_spec.kind = WindowKind::kBar;
  FakeWindowEvents bar_events;
  WindowModel bar(loop.core.NextWindowId(), bar_spec, &bar_events,
                  loop.core.Changes());
  loop.core.Register(bar);

  Expect(loop.core.WindowCountOf(WindowKind::kNormal) == 2);
  Expect(loop.core.WindowCountOf(WindowKind::kBar) == 1);
  Expect(loop.core.WindowCountOf(WindowKind::kDock) == 0);
  const std::int64_t one = first.model.DevicePixels(1.0);
  Expect(one > 0);
  Expect(loop.core.WindowPixels(1.0) == 3 * one);
}

void TestTheFirstSessionIsAnsweredWithHelloAndJoin() {
  Loop loop;
  const auto status = loop.Connect(0);

  Expect(!status.has_value());
  Expect(Trace(loop.platform) == "hello join");
  const auto &hello = std::get<app::Hello>(loop.platform.Sent().at(0));
  Expect(hello.min_version == app::kMinVersion);
  Expect(hello.max_version == app::kMaxVersion);
  Expect(std::get<app::Join>(loop.platform.Sent().at(1)).session == 0);
}

void TestAVariantReachesTheAppInOrderWithTheEnvironments() {
  Loop loop;
  const auto status = loop.core.Turn(Messages(
      WorkerHello(), app::Session{0}, app::Variant{app::ThemeVariant::kDark},
      EnvironmentWithTheme(), app::Variant{app::ThemeVariant::kLight}));

  Expect(!status.has_value());
  Expect(loop.app.variants ==
         (std::vector<Variant>{Variant::kDark, Variant::kLight}));
  Expect(loop.app.environments.size() == 1);
  Expect(loop.app.environments.at(0).theme);
}

// Covers: file-tracking R44: the layout is made from the worker's theme, its
// fonts and the environment's scale.
void TestTheWorkersThemeAndFontsMakeTheLayoutAtTheEnvironmentsScale() {
  Loop loop;
  const auto status = loop.core.Turn(
      Messages(WorkerHello(), app::Session{0},
               app::Environment{.scale = 512,
                                .width = 1280,
                                .height = 720,
                                .desktop = false,
                                .bundle = ""},
               app::TextTheme{.text = loop.platform.text.Provide("the theme"),
                              .variant = app::ThemeVariant::kDark,
                              .fonts = 2},
               app::TextFont{UniqueFd(::dup(1))}));

  Expect(!status.has_value());
  Expect(loop.platform.fonts_maker.made == 0);
  Expect(!loop.core.Layouts().Ready());
  Expect(
      !loop.core.Turn(Messages(app::TextFont{UniqueFd(::dup(1))})).has_value());
  Expect(loop.platform.fonts_maker.made == 1);
  Expect(loop.platform.fonts_maker.text == "the theme");
  Expect(loop.platform.fonts_maker.font_count == 2);
  Expect(loop.platform.fonts_maker.scale == 2.0);
  Expect(loop.core.Layouts().Ready());
}

void TestAHelloNoVersionAgreesWithEndsTheLoop() {
  Loop loop;
  const auto status = loop.core.Turn(
      Messages(app::Hello{.min_version = 15, .max_version = 15}));

  Expect(status == 1);
  Expect(loop.core.Failure() ==
         "the display's version is not one the toolkit speaks");
  Expect(loop.platform.Sent().empty());
}

void TestTheFirstTransactionIsHeldUntilTheSession() {
  Loop loop;
  const Win win(loop.core);
  Expect(!loop.core.Turn(Messages()).has_value());
  Expect(loop.platform.Sent().empty());
  Expect(!win.model.Created());

  Expect(!loop.Connect().has_value());
  Expect(Trace(loop.platform) == "hello join create-window set-box commit");
  Expect(win.model.Created());
}

void TestChangesAfterTheSessionAreOneTransactionWithOneCommit() {
  Loop loop;
  Win win(loop.core);
  Win other(loop.core);
  (void)loop.Connect();
  loop.platform.ClearSent();
  const auto first = MakeNode(Kind::kBox);
  const auto second = MakeNode(Kind::kText);
  Expect(win.model.Root().Adopt(*first).has_value());
  Expect(other.model.Root().Adopt(*second).has_value());

  Expect(!loop.core.Turn(Messages()).has_value());
  Expect(Trace(loop.platform) == "node-add set-box node-add set-text commit");
  Expect(loop.platform.Count<app::Commit>() == 1);
}

void TestATurnWithNothingChangedSendsNothing() {
  Loop loop;
  const Win win(loop.core);
  (void)loop.Connect();
  loop.platform.ClearSent();

  Expect(!loop.core.Turn(Messages()).has_value());
  Expect(loop.platform.Sent().empty());
}

void TestTheChangeCountStartsAgainOnceATransactionIsSent() {
  Loop loop;
  Win win(loop.core);
  const auto box = MakeNode(Kind::kBox);
  Expect(win.model.Root().Adopt(*box).has_value());
  Expect(loop.core.Changes().Count() == 4);
  Expect(!loop.core.Turn(Messages()).has_value());
  Expect(loop.core.Changes().Count() == 4);
  (void)loop.Connect();

  Expect(loop.core.Changes().Count() == 0);
}

void TestAClosedWindowIsDestroyedInTheTurnsOneTransaction() {
  Loop loop;
  const Win first(loop.core);
  Win second(loop.core);
  (void)loop.Connect();
  loop.platform.ClearSent();
  const auto box = MakeNode(Kind::kBox);
  Expect(second.model.Root().Adopt(*box).has_value());
  loop.core.CloseWindow(first.model.Id());

  Expect(!loop.core.Turn(Messages()).has_value());
  Expect(Trace(loop.platform) == "node-add set-box destroy-window commit");
  Expect(loop.app.destroyed == std::vector<std::uint32_t>{first.model.Id()});
  Expect(loop.core.WindowCount() == 1);
}

void TestAWindowClosedBeforeTheWorkerHeardOfItSendsNothing() {
  Loop loop;
  const Win win(loop.core);
  loop.core.CloseWindow(win.model.Id());

  const auto status = loop.Connect();
  Expect(!status.has_value());
  Expect(Trace(loop.platform) == "hello join");
  Expect(loop.app.destroyed.size() == 1);
}

void TestTheWorkersCloseDestroysTheWindowOnlyWhenTheAppAllows() {
  Loop loop;
  Win kept(loop.core);
  const Win gone(loop.core);
  kept.events.allow_close = false;
  (void)loop.Connect();
  loop.platform.ClearSent();

  const auto refused = loop.core.Turn(Messages(app::Close{kept.model.Id()}));
  Expect(!refused.has_value());
  Expect(loop.platform.Sent().empty());
  Expect(loop.app.destroyed.empty());

  const auto allowed = loop.core.Turn(Messages(app::Close{gone.model.Id()}));
  Expect(!allowed.has_value());
  Expect(Trace(loop.platform) == "destroy-window commit");
  Expect(loop.app.destroyed == std::vector<std::uint32_t>{gone.model.Id()});
  Expect(kept.events.closes == 1 && gone.events.closes == 1);
}

// Covers: desktop R46: the app stays open with no window.
void TestTheLastWindowGoingDoesNotEndTheLoop() {
  Loop loop;
  const Win win(loop.core);
  (void)loop.Connect();
  loop.core.CloseWindow(win.model.Id());

  Expect(!loop.core.Turn(Messages()).has_value());
  Expect(loop.app.destroyed.size() == 1);
  Expect(loop.core.WindowCount() == 0);
}

void TestNoWindowEverMadeDoesNotEndTheLoop() {
  Loop loop;
  Expect(!loop.Connect().has_value());
  Expect(!loop.core.Turn(Messages()).has_value());
}

// A box in the window, which the loop is connected to, and what was sent
// forgotten.
std::unique_ptr<solibre::toolkit::detail::NodeState> ConnectedWithABox(
    Loop &loop, Win &win) {
  auto box = MakeNode(Kind::kBox);
  Expect(win.model.Root().Adopt(*box).has_value());
  (void)loop.Connect();
  loop.platform.ClearSent();
  return box;
}

// What a wait gives when the worker closed the connection in order.
solibre::toolkit::detail::Received EndedInOrder() {
  solibre::toolkit::detail::Received ended;
  ended.ended = true;
  return ended;
}

void TestQuitEndsTheLoopWithItsCodeAndTheFirstCodeWins() {
  Loop loop;
  (void)loop.Connect();
  loop.core.Quit(5);
  loop.core.Quit(7);

  Expect(loop.core.Turn(Messages()) == 5);
}

void TestAnEndedConnectionEndsTheLoopWithOne() {
  Loop loop;
  auto ended = EndedInOrder();

  Expect(loop.core.Turn(ended) == 1);
  Expect(loop.core.Failure().empty());
}

// Covers: toolkit-demo R57: a connection that ends in order has no failure,
// even when a callback of the turn changed a window: nothing is sent to the
// ended connection, so no send fails and gives the end a cause.
void TestAnOrderlyEndSendsNothingMoreAndLeavesNoFailure() {
  Loop loop;
  Win win(loop.core);
  const auto box = ConnectedWithABox(loop, win);
  loop.platform.FailSends();
  loop.core.Post([&] {
    Expect(box->Edit([](Properties &p) { p.gap = "4"; }).has_value());
  });
  auto ended = EndedInOrder();

  Expect(loop.core.Turn(ended) == 1);
  Expect(loop.core.Failure().empty());
}

// Covers: toolkit-demo R57: the cause of an end is a value for the app to
// say, never a line the library prints.
void TestTheCauseOfAConnectionThatFailedIsKeptForTheApp() {
  Loop loop;
  solibre::toolkit::detail::Received ended;
  ended.ended = true;
  ended.failure = "bad message: x";

  Expect(loop.core.Turn(ended) == 1);
  Expect(loop.core.Failure() == "bad message: x");
}

void TestTheCauseOfASendThatFailedIsKept() {
  Loop loop;
  const Win win(loop.core);
  loop.platform.FailSends();

  Expect(loop.Connect() == 1);
  Expect(loop.core.Failure() == "cannot send: fake");
}

void TestASendThatFailsEndsTheLoopWithOne() {
  Loop loop;
  const Win win(loop.core);
  loop.platform.FailSends();

  Expect(loop.Connect() == 1);
}

// A node's events that take no edit, no submit and no rows: a case overrides
// the region events it watches.
class QuietEvents : public solibre::toolkit::detail::NodeEvents {
 public:
  std::optional<std::string> Edited(const std::string & /*text*/) override {
    return std::nullopt;
  }
  void Submitted() override {}
  void RowsWanted(
      const solibre::toolkit::detail::RowsChange & /*change*/) override {}
  void Hovered(bool /*inside*/) override {}
  void Flipped(bool /*on*/) override {}
  void FocusChanged(bool /*focused*/) override {}
  void AreaEdited(
      const solibre::toolkit::detail::AppliedEdit & /*edit*/) override {}
  void AreaRefused(solibre::toolkit::AreaRefusal /*reason*/) override {}
};

// A node's events that note how many pongs had been sent when each message
// reached them: what a freeze would show.
class PongWatcher final : public QuietEvents {
 public:
  explicit PongWatcher(const FakePlatform &platform) : platform_(&platform) {}
  void Region(app::RegionKind /*event*/,
              solibre::toolkit::Click /*click*/) override {
    pongs_before.push_back(platform_->Count<app::Pong>());
  }
  // NOLINTNEXTLINE(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
  std::vector<std::size_t> pongs_before;

 private:
  const FakePlatform *platform_;
};

// Covers: text-editor R14: an `open` goes to the app when it takes opens; until
// it does the core keeps up to 8 and drops a ninth.
void TestAnOpenTheAppTakesIsNotKept() {
  Loop loop;
  loop.app.takes_opens = true;

  Expect(
      !loop.core.Turn(Messages(app::Open{"/a"}, app::Open{"/b"})).has_value());

  Expect(loop.app.opened.size() == 2);
  Expect(loop.core.TakeOpens().empty());
}

void TestOpensTheAppDoesNotTakeAreKeptUpToEightInOrder() {
  Loop loop;

  Expect(
      !loop.core.Turn(solibre::toolkit::testing::NumberedOpens(9)).has_value());

  const std::vector<std::string> kept = loop.core.TakeOpens();
  Expect(kept.size() == 8);
  Expect(kept.size() == 8 && kept.front() == "/0" && kept.back() == "/7");
  Expect(loop.core.TakeOpens().empty());
}

void TestAPongIsSentInItsPlaceAfterTheCallbacksBeforeItsPing() {
  Loop loop;
  Win win(loop.core);
  PongWatcher watcher(loop.platform);
  const auto region = MakeNode(Kind::kRegion, &watcher);
  Expect(win.model.Root().Adopt(*region).has_value());
  (void)loop.Connect();
  loop.platform.ClearSent();
  const std::uint32_t window = win.model.Id();
  const std::uint32_t node = region->Id();

  // pressed, ping, released, ping, clicked, ping: each callback sees only the
  // pongs of the pings before it, so the last pong waits for the last
  // callback to return.
  const auto status =
      loop.core.Turn(Messages(app::Region{.window = window,
                                          .region = node,
                                          .kind = app::RegionKind::kPressed,
                                          .count = 0},
                              app::Ping{1},
                              app::Region{.window = window,
                                          .region = node,
                                          .kind = app::RegionKind::kReleased,
                                          .count = 0},
                              app::Ping{2},
                              app::Region{.window = window,
                                          .region = node,
                                          .kind = app::RegionKind::kClicked,
                                          .count = 1},
                              app::Ping{3}));

  Expect(!status.has_value());
  Expect((watcher.pongs_before == std::vector<std::size_t>{0, 1, 2}));
  Expect(Trace(loop.platform) == "pong pong pong");
  for (std::size_t at = 0; at < 3; ++at) {
    Expect(std::get<app::Pong>(loop.platform.Sent().at(at)).serial == at + 1);
  }
}

void TestAPongDoesNotWaitForTheTurnsTransaction() {
  Loop loop;
  Win win(loop.core);
  const auto box = ConnectedWithABox(loop, win);
  Expect(box->Edit([](Properties &p) { p.gap = "4"; }).has_value());

  Expect(!loop.core.Turn(Messages(app::Ping{9})).has_value());
  Expect(Trace(loop.platform) == "pong set-box commit");
}

// A node's events that log a click among the other things a turn runs.
class LogEvents final : public QuietEvents {
 public:
  explicit LogEvents(std::vector<std::string> &log) : log_(&log) {}
  void Region(app::RegionKind /*event*/,
              solibre::toolkit::Click /*click*/) override {
    log_->emplace_back("message");
  }

 private:
  std::vector<std::string> *log_;
};

void TestAMessageThenAPostThenATimerThenTheFlush() {
  Loop loop;
  Win win(loop.core);
  std::vector<std::string> log;
  LogEvents events(log);
  const auto region = MakeNode(Kind::kRegion, &events);
  const auto box = MakeNode(Kind::kBox);
  Expect(win.model.Root().Adopt(*region).has_value());
  Expect(win.model.Root().Adopt(*box).has_value());
  (void)loop.Connect();
  loop.platform.ClearSent();
  loop.core.After(milliseconds{10}, [&] {
    log.emplace_back("timer");
    Expect(box->Edit([](Properties &p) { p.gap = "2"; }).has_value());
  });
  loop.core.Post([&] {
    log.emplace_back("post");
    Expect(box->Edit([](Properties &p) { p.gap = "1"; }).has_value());
  });
  loop.platform.Advance(milliseconds{10});

  Expect(!loop.core
              .Turn(Messages(app::Region{.window = win.model.Id(),
                                         .region = region->Id(),
                                         .kind = app::RegionKind::kClicked}))
              .has_value());
  Expect((log == std::vector<std::string>{"message", "post", "timer"}));
  // Both edits are one set, with what the later one made.
  Expect(Trace(loop.platform) == "set-box commit");
  Expect(std::get<app::SetBox>(loop.platform.Sent().at(0)).gap == "2");
}

// Covers: spreadsheet R33, R49
void TestAGroupTheToolkitCannotBuildIsToldToTheAppOnceInTheNextTurn() {
  Loop loop;
  Win win(loop.core);
  FakeNodeEvents events;
  solibre::toolkit::testing::SwitchedMemory memory;
  const auto grid = MakeNode(Kind::kGrid, &events);
  grid->UseGridMemory(memory);
  Expect(win.model.Root().Adopt(*grid).has_value());
  Expect(grid->Grid()
             ->Set({.row = 0, .column = 0}, "a",
                   solibre::toolkit::CellKind::kStart)
             .has_value());
  grid->GridQueued();
  memory.Fail(true);

  (void)loop.Connect();
  Expect(!Trace(loop.platform).contains("set-cells"));
  Expect(events.grid_answers.empty());
  (void)loop.core.Turn(Messages());
  Expect(events.grid_answers == std::vector<bool>{true});

  // The cells go with the next set the app makes, and are not told again.
  memory.Fail(false);
  loop.platform.ClearSent();
  grid->GridQueued();
  (void)loop.core.Turn(Messages());
  Expect(Trace(loop.platform).contains("set-cells"));
  (void)loop.core.Turn(Messages());
  Expect(events.grid_answers == std::vector<bool>{true});
}

void TestATimerRunsOnceItsDelayHasPassedAndNotBefore() {
  Loop loop;
  (void)loop.Connect();
  int ran = 0;
  loop.core.After(milliseconds{100}, [&] { ++ran; });
  Expect(loop.core.NextDeadline() == loop.platform.Now() + milliseconds{100});

  loop.platform.Advance(milliseconds{99});
  Expect(!loop.core.Turn(Messages()).has_value());
  Expect(ran == 0);
  loop.platform.Advance(milliseconds{1});
  Expect(!loop.core.Turn(Messages()).has_value());
  Expect(ran == 1);
  Expect(!loop.core.NextDeadline().has_value());
}

// The worker's handshake again, with session 1: the old worker is lost and a
// new one takes the windows.
void ReconnectAsSession1(Loop &loop) {
  Expect(!loop.core.Turn(Messages(WorkerHello(), app::Session{1})).has_value());
}

// What was sent went in at least two transactions, each of at most the limit
// of changes (the handshake's two messages apart) and the last one ended.
void ExpectSentInTransactionsWithinTheLimit(const Loop &loop) {
  Expect(loop.platform.Count<app::Commit>() >= 2);
  std::size_t changes = 0;
  for (const Message &message : loop.platform.Sent()) {
    if (std::holds_alternative<app::Commit>(message)) {
      changes = 0;
    } else if (!std::holds_alternative<app::Hello>(message) &&
               !std::holds_alternative<app::Join>(message)) {
      ++changes;
      Expect(changes <= scene::kMaxChanges);
    }
  }
  Expect(std::holds_alternative<app::Commit>(loop.platform.Sent().back()));
}

void TestANewSessionReplaysEveryWindowInOneTransaction() {
  Loop loop;
  Win first(loop.core);
  const Win second(loop.core);
  const auto field = MakeNode(Kind::kField);
  Expect(first.model.Root().Adopt(*field).has_value());
  (void)loop.Connect();
  Expect(field->Edit([](Properties &p) { p.text = "typed"; }).has_value());
  (void)first.model.Flush();
  Expect(!loop.core
              .Turn(Messages(app::Resized{
                  .window = first.model.Id(), .width = 640, .height = 480}))
              .has_value());
  loop.platform.ClearSent();

  ReconnectAsSession1(loop);
  Expect(Trace(loop.platform) ==
         "hello join create-window set-box node-add set-field create-window "
         "set-box commit");
  Expect(std::get<app::Join>(loop.platform.Sent().at(1)).session == 1);
  const auto &create = std::get<app::CreateWindow>(loop.platform.Sent().at(2));
  Expect(create.width == 640 && create.height == 480);
  const auto &set = std::get<app::SetField>(loop.platform.Sent().at(5));
  Expect(set.text == "typed");
  Expect(loop.platform.Count<app::Commit>() == 1);
  // What the old worker held is not sent again after the replay.
  loop.platform.ClearSent();
  Expect(!loop.core.Turn(Messages()).has_value());
  Expect(loop.platform.Sent().empty());
}

// Windows each of a number of boxes, which the loop holds and sends again in a
// replay.
class BoxWindows {
 public:
  void Add(Loop &loop, int boxes) {
    windows_.push_back(std::make_unique<Win>(loop.core));
    for (int index = 0; index < boxes; ++index) {
      nodes_.push_back(MakeNode(Kind::kBox));
      Expect(windows_.back()->model.Root().Adopt(*nodes_.back()).has_value());
    }
    Expect(!loop.core.Turn(Messages()).has_value());
  }

 private:
  std::vector<std::unique_ptr<Win>> windows_;
  std::vector<std::unique_ptr<solibre::toolkit::detail::NodeState>> nodes_;
};

// Covers: toolkit-demo R54, R56: a replay of more than a transaction may hold
// is sent as several, each ending in a `commit` and none over the limit.
void TestAReplayOfMoreThanOneTransactionHoldsIsSentInSeveral() {
  Loop loop;
  BoxWindows held;
  (void)loop.Connect();
  for (int window = 0; window < 3; ++window) {
    held.Add(loop, 1000);
  }
  loop.platform.ClearSent();

  ReconnectAsSession1(loop);
  ExpectSentInTransactionsWithinTheLimit(loop);
}

// Covers: toolkit-demo R52, R56: removals can't be refused, so a turn whose
// accepted changes and removals together pass a transaction's limit is sent as
// several, each ending in a `commit` and none over the limit.
void TestATurnOfMoreChangesThanATransactionHoldsIsSentInSeveral() {
  Loop loop;
  Win window(loop.core);
  std::vector<std::unique_ptr<solibre::toolkit::detail::NodeState>> old_nodes;
  std::vector<std::unique_ptr<solibre::toolkit::detail::NodeState>> new_nodes;
  (void)loop.Connect();
  for (int index = 0; index < 1500; ++index) {
    old_nodes.push_back(MakeNode(Kind::kBox));
    Expect(window.model.Root().Adopt(*old_nodes.back()).has_value());
  }
  Expect(!loop.core.Turn(Messages()).has_value());
  loop.platform.ClearSent();
  for (int index = 0; index < 1900; ++index) {
    new_nodes.push_back(MakeNode(Kind::kBox));
    Expect(window.model.Root().Adopt(*new_nodes.back()).has_value());
  }
  old_nodes.resize(900);

  Expect(!loop.core.Turn(Messages()).has_value());

  ExpectSentInTransactionsWithinTheLimit(loop);
}

void TestAReplayLeavesOutAWindowBeingClosed() {
  Loop loop;
  const Win first(loop.core);
  const Win second(loop.core);
  (void)loop.Connect();
  loop.core.CloseWindow(first.model.Id());
  loop.platform.ClearSent();

  Expect(!loop.core.Turn(Messages(WorkerHello(), app::Session{2})).has_value());
  Expect(Trace(loop.platform) == "hello join create-window set-box commit");
  Expect(loop.app.destroyed.size() == 1);
}

void TestPostsFromAnotherThreadRunInOrderOnTheLoopsThreadAndWakeIt() {
  Loop loop;
  (void)loop.Connect();
  std::vector<int> order;
  const std::thread::id loop_thread = std::this_thread::get_id();
  bool on_loop_thread = true;
  std::thread poster([&] {
    for (int index = 0; index < 50; ++index) {
      loop.core.Post([&, index] {
        order.push_back(index);
        on_loop_thread =
            on_loop_thread && std::this_thread::get_id() == loop_thread;
      });
    }
  });
  poster.join();
  Expect(loop.platform.Wakes() == 50);

  Expect(!loop.core.Turn(Messages()).has_value());
  Expect(order.size() == 50);
  for (int index = 0; index < 50; ++index) {
    Expect(order.at(static_cast<std::size_t>(index)) == index);
  }
  Expect(on_loop_thread);
}

void TestARunEndsWithQuitsCodeAndWaitsUpToTheNextTimer() {
  Loop loop;
  loop.core.After(milliseconds{250}, [] {});
  const auto deadline = loop.core.NextDeadline();
  loop.platform.script.emplace_back(Handshake());
  loop.platform.script.emplace_back(Messages());
  loop.core.Post([&] { loop.core.Quit(3); });

  // The post runs in the first turn.
  Expect(loop.core.Run() == 3);
  Expect(loop.platform.deadlines.size() == 1);
  Expect(loop.platform.deadlines.at(0) == deadline);
}

// Covers: desktop R46: the last window going ends nothing; the connection does.
void TestARunGoesOnOnceTheLastWindowHasGone() {
  Loop loop;
  const Win win(loop.core);
  loop.platform.script.emplace_back(Handshake());
  loop.platform.script.emplace_back(Messages(app::Close{win.model.Id()}));
  loop.platform.script.emplace_back(Messages());

  Expect(loop.core.Run() == 1);
  // The handshake, the close and the idle turn, then the end.
  Expect(loop.platform.deadlines.size() == 4);
  Expect(loop.app.destroyed.size() == 1);
}

// Covers: desktop R46, R51: what the app made after `Connect` and before `Run`
// is sent before the first wait, which nothing may come to end.
void TestARunFlushesOnceBeforeItWaits() {
  Loop loop;
  Expect(!loop.Connect().has_value());
  const Win win(loop.core);
  loop.platform.ClearSent();

  Expect(loop.core.Run() == 1);

  Expect(Trace(loop.platform) == "create-window set-box commit");
  Expect(loop.platform.deadlines.size() == 1);
}

// Covers: desktop R51: `Connect` waits for the first `environment`.
void TestAwaitingTheEnvironmentTakesTurnsUntilItComes() {
  Loop loop;
  loop.platform.script.emplace_back(Messages(WorkerHello(), app::Session{0}));
  loop.platform.script.emplace_back(Messages());
  loop.platform.script.emplace_back(
      Messages(solibre::toolkit::testing::FirstEnvironment()));

  Expect(loop.core.AwaitEnvironment());

  Expect(loop.platform.deadlines.size() == 3);
  Expect(loop.app.environments.size() == 1);
  Expect(Trace(loop.platform) == "hello join");
}

void TestAwaitingTheEnvironmentFailsWhenTheConnectionEndsFirst() {
  Loop loop;
  loop.platform.script.emplace_back(Messages(WorkerHello(), app::Session{0}));

  Expect(!loop.core.AwaitEnvironment());
  Expect(loop.app.environments.empty());
}

// Covers: desktop R47: with no handler, or a yes, every window closes and
// `Run` gives 0; a no changes nothing.
void TestAQuitClosesEveryWindowAndEndsTheLoopWithZeroWhenTheAppAllowsIt() {
  Loop loop;
  const Win first(loop.core);
  const Win second(loop.core);
  (void)loop.Connect();

  Expect(loop.core.Turn(Messages(app::Quit{})) == 0);

  Expect(loop.app.quits == 1);
  Expect(loop.app.destroyed.size() == 2);
  Expect(loop.platform.Count<app::DestroyWindow>() == 2);
}

void TestAQuitTheAppRefusesChangesNothing() {
  Loop loop;
  const Win win(loop.core);
  (void)loop.Connect();
  loop.app.allow_quit = false;
  loop.platform.ClearSent();

  Expect(!loop.core.Turn(Messages(app::Quit{})).has_value());

  Expect(loop.app.quits == 1);
  Expect(loop.app.destroyed.empty());
  Expect(loop.platform.Sent().empty());
}

// Covers: desktop R48, R51: each is the app's to hear.
void TestReopenSettingsAndEnvironmentAreGivenToTheApp() {
  Loop loop;
  (void)loop.Connect();
  const app::Environment next{.scale = 512,
                              .width = 800,
                              .height = 600,
                              .desktop = true,
                              .bundle = "/b"};

  Expect(!loop.core
              .Turn(Messages(app::Reopen{}, app::Settings{}, next,
                             app::Settings{}))
              .has_value());

  Expect(loop.app.reopens == 1);
  Expect(loop.app.settings == 2);
  // The first came with the handshake.
  Expect(loop.app.environments.size() == 2);
  const Environment &second = loop.app.environments.at(1);
  Expect(second.scale == 2.0 && second.desktop);
  Expect(second.screen == (Size{.width = 800, .height = 600}));
  Expect(second.bundle == "/b");
  Expect(!loop.app.environments.at(0).bundle.has_value());
}

// Covers: toolkit-parts R31, R32: an `about` is the app's to hear, and the
// About values of an `environment` reach it, an empty one as none.
void TestAnAboutAndTheAboutValuesAreGivenToTheApp() {
  Loop loop;
  (void)loop.Connect();
  app::Environment next{.scale = 256,
                        .width = 800,
                        .height = 600,
                        .desktop = false,
                        .bundle = "/b"};
  next.about.name = "Demo";
  next.about.id = "org.solibre.demo";
  next.about.version = "1.2";
  next.about.website = "https://solibre.example/";

  Expect(
      !loop.core.Turn(Messages(app::About{}, next, app::About{})).has_value());

  Expect(loop.app.abouts == 2);
  const AboutValues &about = loop.app.environments.back().about;
  Expect(about.name == "Demo" && about.id == "org.solibre.demo");
  Expect(about.version == std::optional<std::string>("1.2"));
  Expect(about.website ==
         std::optional<std::string>("https://solibre.example/"));
  Expect(!about.icon && !about.build && !about.developer && !about.summary);
  Expect(!about.copyright && !about.support && !about.issues);
  Expect(!about.license && !about.credits);
}

// Covers: desktop R48, R49: what the menus have waiting joins the turn's
// transaction after the windows' changes, and is not sent again.
void TestTheMenusFlushJoinsTheTurnsTransactionAfterTheWindows() {
  Loop loop;
  Win win(loop.core);
  const auto field = MakeNode(Kind::kField);
  (void)loop.Connect();
  loop.platform.ClearSent();
  Expect(win.model.Root().Adopt(*field).has_value());
  loop.app.waiting_menus.push_back(
      {.message = app::SetMenu{.menu = 0, .title = "File", .count = {}},
       .pixels = nullptr});
  loop.app.waiting_menus.push_back(
      {.message = app::SetApp{true}, .pixels = nullptr});

  Expect(!loop.core.Turn(Messages()).has_value());

  Expect(Trace(loop.platform) == "node-add set-field set-menu set-app commit");
  loop.platform.ClearSent();
  Expect(!loop.core.Turn(Messages()).has_value());
  Expect(loop.platform.Sent().empty());
}

// Covers: desktop R51: the desktop's six messages reach what hears them, one
// call for a whole focused set, and what came before a handler is given to it.
void TestTheDesktopsMessagesReachItsEvents() {
  Loop loop;
  std::vector<std::string> heard;
  (void)loop.Connect();
  (void)loop.core.Turn(Messages(
      app::FoundApp{.app = 1,
                    .count = 2,
                    .id = "org.b",
                    .name = "b",
                    .bundle = "/b",
                    .icon = ""},
      app::AppState{.app = 1, .state = app::RunState::kRunning, .windows = 2},
      app::Dismiss{}));
  loop.core.Desktop().OnFoundApp(
      [&heard](const solibre::toolkit::FoundAppInfo &found) {
        heard.push_back("found " + found.name);
      });
  loop.core.Desktop().OnAppState(
      [&heard](const solibre::toolkit::AppStateInfo &state) {
        heard.push_back("state " + std::to_string(state.windows));
      });
  loop.core.Desktop().OnFocusedApp(
      [&heard](const solibre::toolkit::FocusedAppInfo &focused) {
        heard.push_back("focused " + std::to_string(focused.menus.size()));
      });
  loop.core.Desktop().OnDismiss([&heard] { heard.emplace_back("dismiss"); });
  Expect(heard == (std::vector<std::string>{"found b", "state 2"}));

  (void)loop.core.Turn(
      Messages(app::FocusedApp{.app = 0, .settings = true},
               app::FocusedMenu{.menu = 0, .title = "File", .count = {}},
               app::FocusedMenu{.menu = 1, .title = "Edit", .count = {}},
               app::FocusedMenusEnd{}, app::Dismiss{}));

  Expect(heard == (std::vector<std::string>{"found b", "state 2", "focused 2",
                                            "dismiss"}));
}

// Covers: desktop R51: the desktop's requests join the turn's
// transaction after the windows' changes and the menus, and are not sent
// again.
void TestTheDesktopsRequestsJoinTheTurnsTransactionAfterTheMenus() {
  Loop loop;
  (void)loop.Connect();
  loop.platform.ClearSent();
  loop.app.waiting_menus.push_back(
      {.message = app::SetMenu{.menu = 0, .title = "File", .count = {}},
       .pixels = nullptr});
  Expect(loop.core.DesktopRequests().Activate(1).has_value());
  Expect(loop.core.DesktopRequests().Pick(1, 9).has_value());

  Expect(!loop.core.Turn(Messages()).has_value());

  Expect(Trace(loop.platform) == "set-menu activate pick commit");
  loop.platform.ClearSent();
  Expect(!loop.core.Turn(Messages()).has_value());
  Expect(loop.platform.Sent().empty());
}

// Covers: desktop R51: a request made before the session is held with the
// first transaction.
void TestARequestBeforeTheSessionIsHeldUntilIt() {
  Loop loop;
  Expect(loop.core.DesktopRequests().QuitApp(2).has_value());
  Expect(!loop.core.Turn(Messages()).has_value());
  Expect(loop.platform.Sent().empty());

  Expect(!loop.Connect().has_value());

  Expect(Trace(loop.platform) == "hello join quit-app commit");
}

// Covers: desktop R49: a turn with only a menu change is one transaction.
void TestAMenuChangeAloneIsOneTransaction() {
  Loop loop;
  (void)loop.Connect();
  loop.platform.ClearSent();
  loop.app.waiting_menus.push_back(
      {.message = app::RemoveMenu{1}, .pixels = nullptr});

  Expect(!loop.core.Turn(Messages()).has_value());

  Expect(Trace(loop.platform) == "remove-menu commit");
}

// Covers: desktop R50, toolkit-demo R54: a new session is sent the menus after
// the windows, in the replay's transactions.
void TestANewSessionIsSentTheMenusInTheReplay() {
  Loop loop;
  const Win win(loop.core);
  (void)loop.Connect();
  loop.app.replayed_menus.push_back(
      {.message = app::SetMenu{.menu = 0, .title = "File", .count = {}},
       .pixels = nullptr});
  loop.app.replayed_menus.push_back(
      {.message = app::SetApp{true}, .pixels = nullptr});
  loop.platform.ClearSent();

  ReconnectAsSession1(loop);

  Expect(Trace(loop.platform) ==
         "hello join create-window set-box set-menu set-app commit");
  // The first session's answer asked for them too.
  Expect(loop.app.menu_replays == 2);
}

// Covers: desktop R50, toolkit-demo R54: the menus of a replay join the
// windows' messages before they are split, so no transaction passes the limit.
void TestAReplayOfWindowsAndMenusIsSplitWithinTheLimit() {
  Loop loop;
  BoxWindows held;
  (void)loop.Connect();
  for (const int boxes : {1500, 600}) {
    held.Add(loop, boxes);
  }
  for (std::uint32_t menu = 0; menu < 8; ++menu) {
    loop.app.replayed_menus.push_back(
        {.message = app::SetMenu{.menu = menu, .title = "Menu", .count = {}},
         .pixels = nullptr});
  }
  loop.app.replayed_menus.push_back(
      {.message = app::SetApp{true}, .pixels = nullptr});
  loop.platform.ClearSent();

  ReconnectAsSession1(loop);

  ExpectSentInTransactionsWithinTheLimit(loop);
  Expect(loop.platform.Count<app::SetMenu>() == 8);
  Expect(loop.platform.Count<app::SetApp>() == 1);
}

// Covers: desktop R49: `picked` is the app's to hear.
void TestAPickedItemIsGivenToTheApp() {
  Loop loop;
  (void)loop.Connect();

  Expect(!loop.core.Turn(Messages(app::Picked{4}, app::Picked{9})).has_value());

  Expect((loop.app.picked == std::vector<std::uint32_t>{4, 9}));
}

void TestARunEndsWithOneWhenTheConnectionEnds() {
  Loop loop;
  const Win win(loop.core);
  loop.platform.script.emplace_back(Handshake());

  Expect(loop.core.Run() == 1);
}

void TestWindowIdsCountFromOneAndAreNeverReused() {
  Loop loop;
  Expect(loop.core.NextWindowId() == 1);
  Expect(loop.core.NextWindowId() == 2);
  const Win win(loop.core);
  Expect(win.model.Id() == 3);
  Expect(loop.core.WindowCount() == 1);
  loop.core.Unregister(3);
  Expect(loop.core.WindowCount() == 0);
  Expect(loop.core.NextWindowId() == 4);
}

// Covers: toolkit-parts R44, R47: the turn's end is told to the app after the
// posts and the timers, and before the flush, so what it changes goes in the
// turn's transaction.
void TestTheAppIsToldTheTurnEndsAfterThePostsAndBeforeTheFlush() {
  Loop loop;
  (void)loop.Connect();
  loop.platform.ClearSent();
  loop.app.ends.clear();
  loop.app.menu_at_end = true;
  loop.core.Post([&loop] { loop.app.ends.emplace_back("post"); });

  Expect(!loop.core.Turn(Messages()).has_value());

  Expect((loop.app.ends == std::vector<std::string>{"post", "end"}));
  Expect(Trace(loop.platform) == "set-menu commit");
}

// A window with a box that takes presses of the left button, pressed.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct PressedBox {
  Loop loop;
  // Owned apart, so that a test can destroy the window.
  std::unique_ptr<Win> owned = std::make_unique<Win>(loop.core);
  Win &window = *owned;
  // Owned apart too, as a destroyed box takes its events with it.
  std::unique_ptr<FakeNodeEvents> heard = std::make_unique<FakeNodeEvents>();
  FakeNodeEvents &events = *heard;
  std::unique_ptr<NodeState> box = MakeNode(Kind::kBox, &events);

  PressedBox() {
    window.events.box_left = [this](std::uint32_t node) {
      loop.core.BoxLeft(window.model.Id(), node);
    };
    Expect(window.model.Root().Adopt(*box).has_value());
    Expect(TakePresses(*box).has_value());
    (void)loop.Connect();
    (void)loop.core.Turn(
        Messages(app::BoxPointer{.window = window.model.Id(),
                                 .node = box->Id(),
                                 .kind = app::BoxPointerKind::kPress}));
    Expect(events.pointers.size() == 1);
  }

  // Runs a turn in which the app does `change`.
  void In(std::function<void()> change) {
    loop.core.Post(std::move(change));
    (void)loop.core.Turn(Messages());
  }

  // Whether the press ended once, with a cancel.
  [[nodiscard]] bool Cancelled() const {
    return events.pointers.size() == 2 &&
           events.pointers.back().kind == app::BoxPointerKind::kCancel;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Covers: canvas-slider R9, R18: a press on a box that the turn's callbacks
// removed, disabled or hid ends before the app is told the turn ends.
void TestALostPressEndsBeforeTheTurnsEnd() {
  PressedBox removed;
  removed.loop.app.ends.clear();
  removed.events.during_pointer = [&removed] {
    removed.loop.app.ends.emplace_back("cancel");
  };
  removed.In([&removed] { removed.window.model.Root().Release(*removed.box); });
  Expect(removed.Cancelled());
  Expect((removed.loop.app.ends == std::vector<std::string>{"cancel", "end"}));
  PressedBox disabled;
  disabled.In([&disabled] {
    Expect(edit::SetEnabled(*disabled.box, false).has_value());
  });
  Expect(disabled.Cancelled());
  PressedBox hidden;
  hidden.In(
      [&hidden] { Expect(edit::SetHidden(*hidden.box, true).has_value()); });
  Expect(hidden.Cancelled());
}

// The box keeps no id of its own, so it is lost though it joins again.
void TestAPressOnABoxRemovedAndAddedAgainEnds() {
  PressedBox pressed;
  const std::uint32_t id = pressed.box->Id();
  pressed.In([&pressed] {
    pressed.window.model.Root().Release(*pressed.box);
    // Once the removal is sent, the box may get its old id back.
    (void)pressed.window.model.Flush();
    Expect(pressed.window.model.Root().Adopt(*pressed.box).has_value());
  });
  Expect(pressed.box->Id() == id);
  Expect(pressed.Cancelled());
}

void TestAPressOnADestroyedBoxEndsUnheard() {
  PressedBox pressed;
  pressed.In([&pressed] {
    pressed.box.reset();
    pressed.events.life.reset();
  });
  Expect(pressed.events.pointers.size() == 1);
}

// Covers: canvas-slider R9: the window closed, or destroyed by the app.
void TestAPressInAWindowThatClosesEnds() {
  PressedBox closed;
  closed.In(
      [&closed] { closed.loop.core.CloseWindow(closed.window.model.Id()); });
  Expect(closed.Cancelled());
  PressedBox destroyed;
  destroyed.In([&destroyed] {
    destroyed.loop.core.Unregister(destroyed.window.model.Id());
  });
  Expect(destroyed.Cancelled());
}

// Covers: canvas-slider R9: the cancel's handler may destroy the box and its
// window.
void TestACancelsHandlerMayDestroyTheBoxAndItsWindow() {
  PressedBox pressed;
  std::vector<app::BoxPointerKind> kinds;
  pressed.events.during_pointer = [&pressed, &kinds] {
    // Read into locals, as the last line destroys this very function.
    PressedBox &owner = pressed;
    kinds.push_back(owner.events.pointers.back().kind);
    owner.loop.core.Unregister(owner.window.model.Id());
    owner.owned.reset();
    owner.box.reset();
    owner.heard.reset();
  };
  pressed.In([&pressed] {
    Expect(edit::SetEnabled(*pressed.box, false).has_value());
  });
  Expect(kinds == std::vector{app::BoxPointerKind::kCancel});
  Expect(pressed.loop.core.WindowCount() == 0);
}

// Covers: canvas-slider R9: the worker replaced. What the handler changes goes
// in the replay the new worker is sent.
void TestAPressEndsWhenTheWorkerIsReplaced() {
  PressedBox pressed;
  pressed.events.during_pointer = [&pressed] {
    Expect(edit::SetHidden(*pressed.box, true).has_value());
  };
  pressed.loop.platform.ClearSent();
  ReconnectAsSession1(pressed.loop);
  Expect(pressed.Cancelled());
  Expect(pressed.loop.platform.Count<app::Commit>() == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestALostPressEndsBeforeTheTurnsEnd();
  TestAPressOnABoxRemovedAndAddedAgainEnds();
  TestAPressOnADestroyedBoxEndsUnheard();
  TestAPressInAWindowThatClosesEnds();
  TestAPressEndsWhenTheWorkerIsReplaced();
  TestACancelsHandlerMayDestroyTheBoxAndItsWindow();
  TestWindowsAreCountedByKindAndTheirPixelsAreSummed();
  TestTheFirstSessionIsAnsweredWithHelloAndJoin();
  TestAVariantReachesTheAppInOrderWithTheEnvironments();
  TestTheWorkersThemeAndFontsMakeTheLayoutAtTheEnvironmentsScale();
  TestAHelloNoVersionAgreesWithEndsTheLoop();
  TestAnOpenTheAppTakesIsNotKept();
  TestOpensTheAppDoesNotTakeAreKeptUpToEightInOrder();
  TestTheFirstTransactionIsHeldUntilTheSession();
  TestChangesAfterTheSessionAreOneTransactionWithOneCommit();
  TestATurnWithNothingChangedSendsNothing();
  TestTheChangeCountStartsAgainOnceATransactionIsSent();
  TestAClosedWindowIsDestroyedInTheTurnsOneTransaction();
  TestAWindowClosedBeforeTheWorkerHeardOfItSendsNothing();
  TestTheWorkersCloseDestroysTheWindowOnlyWhenTheAppAllows();
  TestTheLastWindowGoingDoesNotEndTheLoop();
  TestNoWindowEverMadeDoesNotEndTheLoop();
  TestQuitEndsTheLoopWithItsCodeAndTheFirstCodeWins();
  TestAnEndedConnectionEndsTheLoopWithOne();
  TestAnOrderlyEndSendsNothingMoreAndLeavesNoFailure();
  TestTheCauseOfAConnectionThatFailedIsKeptForTheApp();
  TestTheCauseOfASendThatFailedIsKept();
  TestASendThatFailsEndsTheLoopWithOne();
  TestAPongIsSentInItsPlaceAfterTheCallbacksBeforeItsPing();
  TestAPongDoesNotWaitForTheTurnsTransaction();
  TestAMessageThenAPostThenATimerThenTheFlush();
  TestAGroupTheToolkitCannotBuildIsToldToTheAppOnceInTheNextTurn();
  TestATimerRunsOnceItsDelayHasPassedAndNotBefore();
  TestANewSessionReplaysEveryWindowInOneTransaction();
  TestAReplayOfMoreThanOneTransactionHoldsIsSentInSeveral();
  TestATurnOfMoreChangesThanATransactionHoldsIsSentInSeveral();
  TestAReplayLeavesOutAWindowBeingClosed();
  TestPostsFromAnotherThreadRunInOrderOnTheLoopsThreadAndWakeIt();
  TestARunEndsWithQuitsCodeAndWaitsUpToTheNextTimer();
  TestARunGoesOnOnceTheLastWindowHasGone();
  TestARunFlushesOnceBeforeItWaits();
  TestAwaitingTheEnvironmentTakesTurnsUntilItComes();
  TestAwaitingTheEnvironmentFailsWhenTheConnectionEndsFirst();
  TestAQuitClosesEveryWindowAndEndsTheLoopWithZeroWhenTheAppAllowsIt();
  TestAQuitTheAppRefusesChangesNothing();
  TestReopenSettingsAndEnvironmentAreGivenToTheApp();
  TestAnAboutAndTheAboutValuesAreGivenToTheApp();
  TestTheMenusFlushJoinsTheTurnsTransactionAfterTheWindows();
  TestAMenuChangeAloneIsOneTransaction();
  TestTheDesktopsMessagesReachItsEvents();
  TestTheDesktopsRequestsJoinTheTurnsTransactionAfterTheMenus();
  TestARequestBeforeTheSessionIsHeldUntilIt();
  TestANewSessionIsSentTheMenusInTheReplay();
  TestAReplayOfWindowsAndMenusIsSplitWithinTheLimit();
  TestAPickedItemIsGivenToTheApp();
  TestARunEndsWithOneWhenTheConnectionEnds();
  TestWindowIdsCountFromOneAndAreNeverReused();
  TestTheAppIsToldTheTurnEndsAfterThePostsAndBeforeTheFlush();
  return check_status();
}
