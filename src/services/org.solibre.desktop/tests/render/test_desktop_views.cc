// Covers: desktop R23, R24, R25, R26, R27, R36, R37, R38, R39, R69, R71
//
// The desktop's views over the whole scene worker: the toolkit's sends go to
// a `Worker` over the real Unicode edge and the shipped fonts, and the
// core's messages about the apps are given to the worker as the core gives
// them. A press, the pointer moving onto a title and a new screen size do
// what the spec says, and the bar, the menus, the dock and the About
// windows, drawn as the worker draws them, match their references.
#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/file-operations/ports.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../applications/org.solibre.files/tests/render/window_fakes.h"
#include "../../../../libraries/org.solibre.file-chooser/tests/support/fakes.h"
#include "../../../../libraries/org.solibre.file-operations/tests/support/fakes.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../org.solibre.display/tests/display-worker/core/fake_output.h"
#include "../../../org.solibre.display/tests/render/reference.h"
#include "core/about_content.h"
#include "core/frame.h"
#include "core/layout.h"
#include "core/scene_draw.h"
#include "core/scene_tree.h"
#include "core/system_ports.h"
#include "core/tokens.h"
#include "desktop_views.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "files_window.h"
#include "protocol/worker.h"
#include "solibre/toolkit/desktop.h"

// The numbers are ids, sizes and the spec's boxes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace worker_if = solibre::display::protocol::worker;
using solibre::desktop::DesktopViews;
using solibre::desktop::SystemInfo;
using solibre::display::ControlStates;
using solibre::display::DeviceBounds;
using solibre::display::Layout;
using solibre::display::NodeId;
using solibre::display::SizeD;
using solibre::display::StatesOf;
using solibre::display::Variant;
using solibre::display::testing::BoxFileLine;
// jscpd:ignore-start (each test names the headers and symbols it uses)
using solibre::display::testing::FakeWorkerOutput;
using solibre::display::testing::FolderToWrite;
using solibre::display::testing::Image;
using solibre::display::testing::MatchesReference;
using solibre::fileoperations::Entry;
using solibre::files::FilesWindow;
using solibre::testing::Expect;
// jscpd:ignore-end
using solibre::toolkit::Desktop;
// jscpd:ignore-start (each test names the headers and symbols it uses)
using solibre::toolkit::testing::At;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::Click;
using solibre::toolkit::testing::Joined;
using solibre::toolkit::testing::Loopback;
// jscpd:ignore-end
using solibre::toolkit::testing::Stage;
using solibre::toolkit::testing::StageOptions;
using solibre::toolkit::testing::TextNode;

constexpr double kScaleTwo = 2;
constexpr int kScreenWidth = 1280;
constexpr int kScreenHeight = 720;
constexpr std::uint32_t kEscape = 0xff1b;
// The desktop's own bundle folder and the folders of the found apps, in dock
// order: Files, then Demo.
const std::string kOwnBundle = "/system/current/services/org.solibre.desktop";
const std::string kFilesBundle = "/system/current/applications/files.app";
const std::string kDemoBundle = "/system/current/applications/demo.app";
const std::string kSystemSettingsBundle =
    "/system/current/applications/system-settings.app";
const std::string kTextEditorBundle =
    "/system/current/applications/text-editor.app";
const std::string kSpreadsheetBundle =
    "/system/current/applications/spreadsheet.app";
// What the cases are drawn over.
constexpr std::uint32_t kBackground = 0x00A0A8B0;

// A window as the worker announced it to the core.
struct Announced {
  std::uint32_t id = 0;
  std::string title;
  std::string kind;
  int width = 0;
  int height = 0;
  int x = 0;
  int y = 0;
};

int Number(std::string_view text) {
  int value = 0;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  std::from_chars(text.data(), text.data() + text.size(), value);
  return value;
}

// The windows the worker announced, from its log: `core window <id> "<title>"
// <width>x<height>`, then `<kind> at <x>,<y>` for a desktop window.
std::vector<Announced> Windows(const FakeWorkerOutput &output) {
  constexpr std::string_view kStart = "core window ";
  std::vector<Announced> found;
  for (const std::string &line : output.Log()) {
    if (!line.starts_with(kStart)) {
      continue;
    }
    Announced one;
    const std::size_t quote = line.find('"');
    const std::size_t closing = line.find("\" ", quote);
    one.id = static_cast<std::uint32_t>(
        Number(line.substr(kStart.size(), quote - kStart.size())));
    one.title = line.substr(quote + 1, closing - quote - 1);
    const std::string rest = line.substr(closing + 2);
    one.width = Number(rest.substr(0, rest.find('x')));
    one.height = Number(rest.substr(rest.find('x') + 1));
    for (const char *kind : {"bar", "dock", "menu"}) {
      const std::string marker = std::string(" ") + kind + " at ";
      if (const std::size_t at = rest.find(marker); at != std::string::npos) {
        one.kind = kind;
        const std::string place = rest.substr(at + marker.size());
        one.x = Number(place.substr(0, place.find(',')));
        one.y = Number(place.substr(place.find(',') + 1));
      }
    }
    found.push_back(one);
  }
  return found;
}

// Whether the worker has told the core that the window has gone.
bool Gone(const FakeWorkerOutput &output, std::uint32_t window) {
  return output.Count("core window-gone " + std::to_string(window)) > 0;
}

// The last window of a kind or of a title that the worker announced.
std::optional<Announced> LastOf(const FakeWorkerOutput &output,
                                const std::string &kind_or_title) {
  std::optional<Announced> last;
  for (const Announced &window : Windows(output)) {
    if (window.kind == kind_or_title || window.title == kind_or_title) {
      last = window;
    }
  }
  return last;
}

// The desktop over a worker, with the icons of the apps it will be told of as
// fixed rasters.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig {
  explicit Rig(double scale = 1, int width = kScreenWidth,
               int height = kScreenHeight)
      : joined(StageOptions{.scale = scale,
                            .desktop = true,
                            .bundle = kOwnBundle,
                            .screen_width = width,
                            .screen_height = height}),
        desktop(joined.application),
        views(joined.application, desktop,
              SystemInfo{.edition = "desktop",
                         .release = "6.12.1",
                         .machine = "x86_64"}) {
    auto &icons = joined.loop->IconFiles();
    icons.AddIcon(icons.generic, "app", 48, 0xFF808080);
    icons.AddIcon(kFilesBundle, "files", 48, 0xFF3080E0);
    icons.AddIcon(kDemoBundle, "demo", 48, 0xFFE08030);
    icons.AddIcon(kTextEditorBundle, "text-editor", 48, 0xFF50B050);
    icons.AddIcon(kSpreadsheetBundle, "spreadsheet", 48, 0xFFD0A030);
    icons.AddIcon(kSystemSettingsBundle, "system-settings", 48, 0xFF8060C0);
    Expect(views.Start());
  }

  [[nodiscard]] Stage &Worker() { return joined.stage; }
  [[nodiscard]] const FakeWorkerOutput &Output() { return Worker().Output(); }
  [[nodiscard]] Loopback &Loop() const { return *joined.loop; }
  [[nodiscard]] int Run() { return joined.Run(); }

  // The window's size, in units.
  [[nodiscard]] static SizeD Size(const Announced &window) {
    return SizeD{.width = static_cast<double>(window.width),
                 .height = static_cast<double>(window.height)};
  }

  // The window as the worker announced it, and its layout.
  [[nodiscard]] Layout LaidOut(const Announced &window) {
    return Worker().Laid(Loop().Mirror().Committed(window.id)->tree,
                         Size(window));
  }

  // The window drawn whole, with the control `hover` hovered.
  [[nodiscard]] Image Drawn(const Announced &window, Variant variant,
                            NodeId hover = 0) {
    const StatesOf states = [hover](NodeId node) {
      ControlStates state;
      state.hover = hover != 0 && node == hover;
      return state;
    };
    return Worker().Drawn(Loop().Mirror().Committed(window.id)->tree,
                          Size(window), variant, &states);
  }

  Joined joined;
  Desktop desktop;
  DesktopViews views;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// What the core tells the desktop of the apps: one found, then the other.
void TellApp(Stage &stage, std::uint32_t app) {
  const bool files = app == 0;
  Expect(stage.Core()
             .OnCore(worker_if::FoundApp{
                 .app = app,
                 .count = 2,
                 .id = files ? "org.solibre.files" : "org.solibre.demo",
                 .name = files ? "Files" : "Demo",
                 .bundle = files ? kFilesBundle : kDemoBundle,
                 .icon = files ? "files" : "demo"})
             .has_value());
}

void TellApps(Stage &stage) {
  TellApp(stage, 0);
  TellApp(stage, 1);
}

// The five apps of the edition in dock order, Files first and then by name:
// Files, Spreadsheet, System Settings, Text Editor and the demo (the `desktop
// scale 2` case's).
void TellFiveApps(Stage &stage) {
  constexpr std::uint32_t kCount = 5;
  const auto found = [&stage](std::uint32_t place, const char *id,
                              const char *name, const std::string &bundle,
                              const char *icon) {
    Expect(stage.Core()
               .OnCore(worker_if::FoundApp{.app = place,
                                           .count = kCount,
                                           .id = id,
                                           .name = name,
                                           .bundle = bundle,
                                           .icon = icon})
               .has_value());
  };
  found(0, "org.solibre.files", "Files", kFilesBundle, "files");
  found(1, "org.solibre.spreadsheet", "Spreadsheet", kSpreadsheetBundle,
        "spreadsheet");
  found(2, "org.solibre.system-settings", "System Settings",
        kSystemSettingsBundle, "system-settings");
  found(3, "org.solibre.text-editor", "Text Editor", kTextEditorBundle,
        "text-editor");
  found(4, "org.solibre.demo", "Toolkit Demo", kDemoBundle, "demo");
}

void TellState(Stage &stage, std::uint32_t app, worker_if::RunState state) {
  Expect(
      stage.Core()
          .OnCore(worker_if::AppState{.app = app, .state = state, .windows = 1})
          .has_value());
}

// The focused set's menu `index` titled `title`, whose one batch holds `items`.
void TellMenu(Stage &stage, std::uint32_t index, const std::string &title,
              std::vector<worker_if::MenuItem> items) {
  const auto count = static_cast<std::uint32_t>(items.size());
  Expect(stage.Core()
             .OnCore(worker_if::FocusedMenu{
                 .menu = index, .title = title, .count = count})
             .has_value());
  Expect(stage.Core()
             .OnCore(worker_if::FocusedMenuItems{.target = index,
                                                 .list = 0,
                                                 .count = count,
                                                 .items = std::move(items)})
             .has_value());
  Expect(stage.Core()
             .OnCore(worker_if::FocusedMenuItemsEnd{.target = index, .list = 0})
             .has_value());
}

// The focused app, whether it handles Settings, and a `File` menu of `file`.
void TellFocus(Stage &stage, int app, bool settings,
               std::vector<worker_if::MenuItem> file = {}) {
  Expect(stage.Core()
             .OnCore(worker_if::FocusedApp{.app = app, .settings = settings})
             .has_value());
  if (!file.empty()) {
    TellMenu(stage, 0, "File", std::move(file));
  }
  Expect(stage.Core().OnCore(worker_if::FocusedMenusEnd{}).has_value());
}

// Focuses `app` with further menus of these titles, in order, each with one
// item: the bar's titles are all the smoke test's boxes need of them.
void TellMenus(Stage &stage, int app, const std::vector<std::string> &titles) {
  Expect(stage.Core()
             .OnCore(worker_if::FocusedApp{.app = app, .settings = false})
             .has_value());
  std::uint32_t index = 0;
  for (const std::string &title : titles) {
    TellMenu(stage, index++, title,
             {{.item = 1,
               .title = "Item",
               .enabled = true,
               .shortcut = "",
               .checkable = false,
               .checked = false}});
  }
  Expect(stage.Core().OnCore(worker_if::FocusedMenusEnd{}).has_value());
}

std::vector<worker_if::MenuItem> FilesMenu() {
  return {
      {.item = 1,
       .title = "New Window",
       .enabled = true,
       .shortcut = "Super+N"},
      {.item = 2, .title = "Close Window", .enabled = false, .shortcut = ""}};
}

// An enabled item `item` with no shortcut and a check mark, shown when
// `checked`.
worker_if::MenuItem CheckableItem(std::uint32_t item, const std::string &title,
                                  bool checked) {
  return {.item = item,
          .title = title,
          .enabled = true,
          .shortcut = "",
          .checkable = true,
          .checked = checked};
}

// The enabled item `item`, `Zoom In`, which cannot be checked.
worker_if::MenuItem ZoomIn(std::uint32_t item) {
  return {.item = item,
          .title = "Zoom In",
          .enabled = true,
          .shortcut = "",
          .checkable = false,
          .checked = false};
}

// A menu with a checked item, an unchecked one and one that cannot be
// checked.
std::vector<worker_if::MenuItem> CheckableMenu() {
  return {CheckableItem(1, "Show Bars", true),
          CheckableItem(2, "Show Tabs", false), ZoomIn(3)};
}

Announced Need(const FakeWorkerOutput &output, const std::string &what) {
  const auto found = LastOf(output, what);
  Expect(found.has_value());
  return found.value_or(Announced{});
}

// The node of `window`'s text `text` in the scene the worker holds, whoever
// built it (the toolkit's widgets for the bar, the worker for a menu from its
// items); 0 when it has none.
std::uint32_t TextIn(const Rig &rig, const Announced &window,
                     const std::string &text) {
  const auto *held = rig.Loop().Mirror().Committed(window.id);
  Expect(held != nullptr);
  std::uint32_t found = 0;
  for (const NodeId id : held->tree.Ids()) {
    const auto *props =
        std::get_if<solibre::display::TextProps>(&held->tree.Find(id)->props);
    if (props != nullptr && props->text == text) {
      found = id;
    }
  }
  return found;
}

// The node `levels` above the text, in `window`: the button that holds a
// title is one above its label, and an item two.
std::uint32_t AboveText(const Rig &rig, const Announced &window,
                        const std::string &text, int levels) {
  std::uint32_t node = TextIn(rig, window, text);
  for (int level = 0; level < levels; ++level) {
    node = rig.Loop().Mirror().Committed(window.id)->tree.Find(node)->parent;
  }
  Expect(node != 0);
  return node;
}

// A press and a release on a title of the bar, or an item of a menu.
void ClickTitle(Rig &rig, const std::string &text) {
  const Announced bar = Need(rig.Output(), "bar");
  Click(rig.Worker(), BoxOf(rig.LaidOut(bar), AboveText(rig, bar, text, 1)),
        bar.id);
}

void ClickItem(Rig &rig, const std::string &text) {
  const Announced menu = Need(rig.Output(), "menu");
  Click(rig.Worker(), BoxOf(rig.LaidOut(menu), AboveText(rig, menu, text, 2)),
        menu.id);
}

// The pointer onto a title of the bar.
void MoveOntoTitle(Rig &rig, const std::string &text) {
  const Announced bar = Need(rig.Output(), "bar");
  Expect(rig.Worker()
             .Core()
             .OnCore(At(worker_if::PointerKind::kMotion,
                        BoxOf(rig.LaidOut(bar), AboveText(rig, bar, text, 1)),
                        bar.id))
             .has_value());
}

// A press on a tile of the dock, by the spec's boxes: padding 4, tiles 56
// square with a gap of 4.
void ClickTile(Rig &rig, int tile) {
  const Announced dock = Need(rig.Output(), "dock");
  const solibre::display::RectF box{.x = static_cast<double>(4 + (60 * tile)),
                                    .y = 4,
                                    .width = 56,
                                    .height = 56};
  Click(rig.Worker(), box, dock.id);
}

// The apps of the cases: Files running, Demo focused with a File-less menu.
void FocusDemo(Rig &rig, bool settings = true) {
  TellApps(rig.Worker());
  TellState(rig.Worker(), 1, worker_if::RunState::kRunning);
  TellFocus(rig.Worker(), 1, settings);
}

// Focuses the demo app in one turn, and presses the bar's title in the next.
void FocusDemoThenClickTitle(Rig &rig, const std::string &title) {
  rig.Loop().Then([&rig] { FocusDemo(rig); });
  rig.Loop().Then([&rig, title] { ClickTitle(rig, title); });
}

// Covers: desktop R36: the bar is a window at the screen's top, as wide as
// the screen and 28 high, and the dock, centred 4 above the bottom, waits for
// every found app.
void TestTheBarIsMadeAtOnceAndTheDockOnceEveryAppIsKnown() {
  Rig rig;
  rig.Loop().Then([&rig] {
    const Announced bar = Need(rig.Output(), "bar");
    Expect(bar.width == 1280 && bar.height == 28 && bar.x == 0 && bar.y == 0);
    TellApp(rig.Worker(), 0);
  });
  rig.Loop().Then([&rig] {
    Expect(!LastOf(rig.Output(), "dock"));
    TellApp(rig.Worker(), 1);
  });
  rig.Loop().Then([&rig] {
    const Announced dock = Need(rig.Output(), "dock");
    Expect(dock.width == 124 && dock.height == 64);
    Expect(dock.x == 578 && dock.y == 652);
  });
  Expect(rig.Run() == 1);
  Expect(rig.Loop().Rejected().empty());
}

// Covers: desktop R23: the bar's titles are the System menu's and, with a
// focused app, its name and its further menus'.
void TestTheTitlesAreTheSystemsThenTheFocusedAppsAndItsMenus() {
  Rig rig;
  rig.Loop().Then([&rig] {
    Expect(TextNode(rig.Loop(), "Solibre", 1) != 0);
    Expect(TextNode(rig.Loop(), "Files", 1) == 0);
    TellApps(rig.Worker());
    TellFocus(rig.Worker(), 0, false, FilesMenu());
  });
  Expect(rig.Run() == 1);
  Expect(TextNode(rig.Loop(), "Files", 1) != 0);
  Expect(TextNode(rig.Loop(), "File", 1) != 0);
}

// Covers: desktop R26: a press on a title opens its menu below it, and a
// press on the open menu's title closes it.
void TestAPressOnATitleOpensItsMenuBelowItAndAnotherPressClosesIt() {
  Rig rig;
  FocusDemoThenClickTitle(rig, "Demo");
  rig.Loop().Then([&rig] {
    const Announced menu = Need(rig.Output(), "menu");
    Expect(menu.y == 28);
    Expect(menu.x > 8);
    Expect(menu.width >= 160);
    Expect(TextIn(rig, menu, "About Demo") != 0);
    Expect(TextIn(rig, menu, "Quit Demo") != 0);
    Expect(TextIn(rig, menu, "Super+Q") != 0);
    ClickTitle(rig, "Demo");
  });
  Expect(rig.Run() == 1);
  const Announced menu = Need(rig.Output(), "menu");
  Expect(Gone(rig.Output(), menu.id));
}

// Covers: desktop R26, and the design's hovered menu switching: with a menu
// open, the pointer moving onto another title opens that title's menu and
// closes the first.
void TestThePointerOntoAnotherTitleSwitchesTheMenu() {
  Rig rig;
  FocusDemoThenClickTitle(rig, "Demo");
  rig.Loop().Then([&rig] { MoveOntoTitle(rig, "Solibre"); });
  Expect(rig.Run() == 1);
  const Announced second = Need(rig.Output(), "menu");
  Expect(second.x == 8);
  Expect(TextIn(rig, second, "About Solibre") != 0);
  const std::vector<Announced> all = Windows(rig.Output());
  std::size_t menus = 0;
  for (const Announced &window : all) {
    menus += window.kind == "menu" ? 1 : 0;
    Expect(window.kind != "menu" || window.id == second.id ||
           Gone(rig.Output(), window.id));
  }
  Expect(menus == 2);
}

// Covers: desktop R26: with no menu open, the pointer onto a title opens
// nothing.
void TestThePointerOntoATitleWithNoMenuOpenOpensNothing() {
  Rig rig;
  rig.Loop().Then([&rig] { FocusDemo(rig); });
  rig.Loop().Then([&rig] { MoveOntoTitle(rig, "Solibre"); });
  Expect(rig.Run() == 1);
  Expect(!LastOf(rig.Output(), "menu"));
}

// Covers: desktop R26: a press on the bar outside a title only closes the open
// menu, and Escape closes it too.
void TestAPressOnTheBarOutsideATitleAndEscapeCloseTheMenu() {
  Rig rig;
  FocusDemoThenClickTitle(rig, "Demo");
  rig.Loop().Then([&rig] {
    Click(
        rig.Worker(),
        solibre::display::RectF{.x = 1000, .y = 0, .width = 100, .height = 27},
        1);
  });
  rig.Loop().Then([&rig] {
    const Announced first = Need(rig.Output(), "menu");
    Expect(Gone(rig.Output(), first.id));
    ClickTitle(rig, "Solibre");
  });
  rig.Loop().Then([&rig] {
    const Announced second = Need(rig.Output(), "menu");
    Expect(rig.Worker()
               .Core()
               .OnCore(worker_if::Key{.window = second.id,
                                      .keysym = kEscape,
                                      .text = "",
                                      .pressed = true})
               .has_value());
  });
  Expect(rig.Run() == 1);
  const std::vector<Announced> all = Windows(rig.Output());
  Expect(all.size() >= 4);
  for (const Announced &window : all) {
    Expect(window.kind != "menu" || Gone(rig.Output(), window.id));
  }
  Expect(rig.Output().Count("core activate") == 0);
}

// Covers: toolkit-polish R46: a further menu's checked item shows its mark,
// and its unchecked one does not.
void TestAFurtherMenusCheckedItemShowsItsMark() {
  Rig rig;
  rig.Loop().Then([&rig] {
    TellApps(rig.Worker());
    TellFocus(rig.Worker(), 0, false, CheckableMenu());
  });
  rig.Loop().Then([&rig] { ClickTitle(rig, "File"); });
  rig.Loop().Then([&rig] {
    const Announced menu = Need(rig.Output(), "menu");
    Expect(TextIn(rig, menu, "Show Bars") != 0);
    Expect(TextIn(rig, menu, "\xE2\x9C\x93") != 0);
  });
  Expect(rig.Run() == 1);
}

// Covers: desktop R27: an enabled item closes its menu and picks it: Settings
// opens the app's, Quit quits it, and an item of a further menu is picked; a
// disabled item does nothing.
void TestAnEnabledItemPicksAndADisabledOneDoesNothing() {
  Rig rig;
  rig.Loop().Then([&rig] {
    TellApps(rig.Worker());
    TellFocus(rig.Worker(), 0, true, FilesMenu());
  });
  rig.Loop().Then([&rig] { ClickTitle(rig, "Files"); });
  rig.Loop().Then([&rig] { ClickItem(rig, "Settings\xE2\x80\xA6"); });
  rig.Loop().Then([&rig] { ClickTitle(rig, "Files"); });
  rig.Loop().Then([&rig] { ClickItem(rig, "Quit Files"); });
  rig.Loop().Then([&rig] { ClickTitle(rig, "File"); });
  rig.Loop().Then([&rig] { ClickItem(rig, "New Window"); });
  rig.Loop().Then([&rig] { ClickTitle(rig, "File"); });
  rig.Loop().Then([&rig] { ClickItem(rig, "Close Window"); });
  Expect(rig.Run() == 1);
  const FakeWorkerOutput &output = rig.Output();
  Expect(output.Count("core open-settings 0") == 1);
  Expect(output.Count("core quit-app 0") == 1);
  Expect(output.Count("core pick 0 1") == 1);
  Expect(output.Count("core pick 0 2") == 0);
  Expect(rig.Loop().Rejected().empty());
}

// Covers: file-tracking R36: an item of a submenu, opened by a press on its
// item in the menu, is picked as the menu's items are, and the press that
// opened it picks nothing.
void TestAnItemOfASubmenuPicksIt() {
  Rig rig;
  rig.Loop().Then([&rig] {
    TellApps(rig.Worker());
    Expect(rig.Worker()
               .Core()
               .OnCore(worker_if::FocusedApp{.app = 0, .settings = false})
               .has_value());
    TellMenu(
        rig.Worker(), 0, "File",
        {{.item = 1, .title = "New Window", .enabled = true, .shortcut = ""},
         {.item = 5,
          .title = "Open Recent",
          .enabled = true,
          .shortcut = "",
          .checkable = false,
          .checked = false,
          .submenu = true}});
    Expect(rig.Worker()
               .Core()
               .OnCore(
                   worker_if::FocusedMenuItems{.target = 0,
                                               .list = 5,
                                               .count = 2,
                                               .items = {{.item = 6,
                                                          .title = "First File",
                                                          .enabled = true,
                                                          .shortcut = ""},
                                                         {.item = 7,
                                                          .title = "Second",
                                                          .enabled = true,
                                                          .shortcut = ""}}})
               .has_value());
    Expect(rig.Worker()
               .Core()
               .OnCore(worker_if::FocusedMenuItemsEnd{.target = 0, .list = 5})
               .has_value());
    Expect(
        rig.Worker().Core().OnCore(worker_if::FocusedMenusEnd{}).has_value());
  });
  rig.Loop().Then([&rig] { ClickTitle(rig, "File"); });
  rig.Loop().Then([&rig] { ClickItem(rig, "Open Recent"); });
  // The worker builds the submenu, so the app's mirror holds none of it: its
  // second row, below the first at 5 to 29, is pressed by its place.
  rig.Loop().Then([&rig] {
    const Announced submenu = Need(rig.Output(), "menu");
    Click(rig.Worker(),
          solibre::display::RectF{.x = 10, .y = 35, .width = 60, .height = 10},
          submenu.id);
  });
  Expect(rig.Run() == 1);
  const FakeWorkerOutput &output = rig.Output();
  Expect(output.Count("core pick 0 5") == 0);
  Expect(output.Count("core pick 0 7") == 1);
}

// Covers: desktop R38, R26: a press on a tile activates its app, and with a
// menu open only closes the menu.
void TestAPressOnATileActivatesItsAppUnlessAMenuIsOpen() {
  Rig rig;
  rig.Loop().Then([&rig] { FocusDemo(rig); });
  rig.Loop().Then([&rig] { ClickTile(rig, 1); });
  rig.Loop().Then([&rig] { ClickTitle(rig, "Demo"); });
  rig.Loop().Then([&rig] { ClickTile(rig, 0); });
  Expect(rig.Run() == 1);
  Expect(rig.Output().Count("core activate 1") == 1);
  Expect(rig.Output().Count("core activate 0") == 0);
  const Announced menu = Need(rig.Output(), "menu");
  Expect(Gone(rig.Output(), menu.id));
}

// Covers: desktop R39: About Solibre opens a window with its title, the
// edition and the kernel; picking it again raises it; its close button closes
// it, and picking it again opens it again.
void TestAboutSolibreIsOneWindowAndItsCloseButtonClosesIt() {
  Rig rig;
  FocusDemoThenClickTitle(rig, "Solibre");
  rig.Loop().Then([&rig] { ClickItem(rig, "About Solibre"); });
  rig.Loop().Then([&rig] {
    const Announced about = Need(rig.Output(), "About Solibre");
    Expect(about.width == 320 && about.height == 220);
    Expect(TextNode(rig.Loop(), "Solibre", about.id) != 0);
    Expect(TextNode(rig.Loop(), "Edition desktop", about.id) != 0);
    Expect(TextNode(rig.Loop(), "Linux 6.12.1 x86_64", about.id) != 0);
    ClickTitle(rig, "Solibre");
  });
  rig.Loop().Then([&rig] { ClickItem(rig, "About Solibre"); });
  rig.Loop().Then([&rig] {
    const Announced about = Need(rig.Output(), "About Solibre");
    Expect(rig.Output().Count("core raise-window " +
                              std::to_string(about.id)) == 1);
    Expect(rig.Worker().Core().OnCore(worker_if::Close{about.id}).has_value());
  });
  rig.Loop().Then([&rig] {
    Expect(Gone(rig.Output(), Need(rig.Output(), "About Solibre").id));
    ClickTitle(rig, "Solibre");
  });
  rig.Loop().Then([&rig] { ClickItem(rig, "About Solibre"); });
  Expect(rig.Run() == 1);
  std::size_t shown = 0;
  for (const Announced &window : Windows(rig.Output())) {
    shown += window.title == "About Solibre" ? 1 : 0;
  }
  Expect(shown == 2);
}

// Covers: toolkit-parts R32, desktop R39: an app's `About <name>` asks the
// core to open that app's About, which the app shows itself: the desktop opens
// no window, and the item is disabled while the app is gone.
void TestAnAppsAboutIsAskedOfTheAppAndOpensNoDesktopWindow() {
  Rig rig;
  FocusDemoThenClickTitle(rig, "Demo");
  rig.Loop().Then([&rig] { ClickItem(rig, "About Demo"); });
  rig.Loop().Then([&rig] {
    TellState(rig.Worker(), 1, worker_if::RunState::kStopped);
    ClickTitle(rig, "Demo");
  });
  rig.Loop().Then([&rig] { ClickItem(rig, "About Demo"); });
  Expect(rig.Run() == 1);
  Expect(rig.Output().Count("core open-about 1") == 1);
  Expect(!LastOf(rig.Output(), "About Demo"));
  Expect(rig.Loop().Rejected().empty());
}

// Covers: desktop R36: a new screen size closes the bar and the dock and makes
// them again for it.
void TestANewScreenSizeMakesTheBarAndTheDockAgain() {
  Rig rig;
  rig.Loop().Then([&rig] { FocusDemo(rig); });
  rig.Loop().Then([&rig] {
    Expect(rig.Worker()
               .Core()
               .OnCore(worker_if::Screen{.width = 1000, .height = 600})
               .has_value());
  });
  Expect(rig.Run() == 1);
  const Announced bar = Need(rig.Output(), "bar");
  const Announced dock = Need(rig.Output(), "dock");
  Expect(bar.id > 2 && bar.width == 1000 && bar.height == 28);
  Expect(dock.id > 2 && dock.width == 124);
  Expect(dock.x == 438 && dock.y == 532);
  Expect(Gone(rig.Output(), 1) && Gone(rig.Output(), 2));
  Expect(TextNode(rig.Loop(), "Demo", bar.id) != 0);
  Expect(rig.Loop().Rejected().empty());
}

// Covers: desktop R25: the open app menu follows its app's state: `Quit`
// reads `Force Quit` once the app is not responding.
void TestTheOpenAppMenuFollowsItsAppsState() {
  Rig rig;
  FocusDemoThenClickTitle(rig, "Demo");
  rig.Loop().Then([&rig] {
    TellState(rig.Worker(), 1, worker_if::RunState::kNotResponding);
  });
  Expect(rig.Run() == 1);
  const Announced menu = Need(rig.Output(), "menu");
  Expect(TextIn(rig, menu, "Force Quit Demo") != 0);
  Expect(rig.Loop().Rejected().empty());
}

// Covers: desktop R24, toolkit-parts R27: a menu is at most 480 units wide, a
// title longer than that cut to fit; the item still picks.
void TestAMenuWithAVeryLongTitleIsCutAt480Units() {
  Rig rig;
  const std::string name(50, 'W');
  rig.Loop().Then([&rig, &name] {
    Expect(rig.Worker()
               .Core()
               .OnCore(worker_if::FoundApp{.app = 0,
                                           .count = 1,
                                           .id = "org.example.long",
                                           .name = name,
                                           .bundle = kDemoBundle,
                                           .icon = "demo"})
               .has_value());
    TellFocus(rig.Worker(), 0, true);
  });
  rig.Loop().Then([&rig, &name] { ClickTitle(rig, name); });
  Expect(rig.Run() == 1);
  const Announced menu = Need(rig.Output(), "menu");
  Expect(menu.width == 480);
  Expect(rig.Loop().Rejected().empty());
}

// A length in units, in pixels at `scale`.
int Pixels(int units, double scale) { return static_cast<int>(units * scale); }

// A canvas of the background, to draw windows on at their places.
Image Canvas(int width, int height) { return {width, height, kBackground}; }

void Place(Image &canvas, const Image &window, int x, int y) {
  for (int row = 0; row < window.height; ++row) {
    for (int column = 0; column < window.width; ++column) {
      const int to_x = x + column;
      const int to_y = y + row;
      if (to_x >= 0 && to_x < canvas.width && to_y >= 0 &&
          to_y < canvas.height) {
        const auto at = (static_cast<std::size_t>(to_y) *
                         static_cast<std::size_t>(canvas.width)) +
                        static_cast<std::size_t>(to_x);
        canvas.pixels.at(at) = window.At(column, row);
      }
    }
  }
}

// Presses the bar's `File` title in the next turn, and in the one after
// draws its menu into `canvas` at `y`, in `variant`, with the item titled
// `hovered`, when it names one, hovered.
void PlaceFileMenu(Rig &rig, Image &canvas, int y,
                   Variant variant = Variant::kLight,
                   const std::string &hovered = "") {
  rig.Loop().Then([&rig] { ClickTitle(rig, "File"); });
  rig.Loop().Then([&rig, &canvas, y, variant, hovered] {
    const Announced menu = Need(rig.Output(), "menu");
    const NodeId item = hovered.empty() ? 0 : AboveText(rig, menu, hovered, 2);
    Place(canvas, rig.Drawn(menu, variant, item), 0, y);
  });
}

// Draws the bar and the open menu of the focused app on a 1280 by 200 canvas.
Image BarAndMenu(Rig &rig, Variant variant, double scale) {
  const Announced bar = Need(rig.Output(), "bar");
  const Announced menu = Need(rig.Output(), "menu");
  Image canvas = Canvas(Pixels(1280, scale), Pixels(200, scale));
  Place(canvas, rig.Drawn(bar, variant), 0, 0);
  Place(canvas, rig.Drawn(menu, variant), Pixels(menu.x, scale),
        Pixels(menu.y, scale));
  return canvas;
}

// Covers: desktop R36, R69, Reference cases: the bar with the demo focused and
// its app menu open, in both variants.
void TestTheMenuBarCaseMatchesItsReference() {
  Rig rig;
  FocusDemoThenClickTitle(rig, "Demo");
  std::optional<Image> light;
  std::optional<Image> dark;
  rig.Loop().Then([&rig, &light, &dark] {
    light = BarAndMenu(rig, Variant::kLight, 1);
    dark = BarAndMenu(rig, Variant::kDark, 1);
  });
  Expect(rig.Run() == 1);
  Expect(light && dark);
  if (light && dark) {
    Expect(MatchesReference("menu-bar", *light));
    Expect(MatchesReference("menu-bar-dark", *dark));
  }
}

// Covers: desktop R25, R27, R69, Reference cases: an app menu with Settings
// disabled, an item hovered and `Force Quit`, and, below it, a further menu,
// `File`.
void TestTheMenusCaseMatchesItsReference() {
  Rig rig;
  Image canvas = Canvas(320, 240);
  rig.Loop().Then([&rig] {
    TellApps(rig.Worker());
    TellState(rig.Worker(), 1, worker_if::RunState::kNotResponding);
    TellFocus(rig.Worker(), 1, false);
  });
  rig.Loop().Then([&rig] { ClickTitle(rig, "Demo"); });
  rig.Loop().Then([&rig, &canvas] {
    const Announced menu = Need(rig.Output(), "menu");
    Expect(TextIn(rig, menu, "Force Quit Demo") != 0);
    const NodeId hovered = AboveText(rig, menu, "About Demo", 2);
    Place(canvas, rig.Drawn(menu, Variant::kLight, hovered), 0, 0);
    TellFocus(rig.Worker(), 0, false, FilesMenu());
  });
  PlaceFileMenu(rig, canvas, 120);
  Expect(rig.Run() == 1);
  Expect(MatchesReference("menus", canvas));
}

// Covers: toolkit-polish R46, R48, R49, Q1, Reference cases: a menu bar menu
// with the check gutter, in both variants: a checked item, an unchecked one,
// a checked one hovered, a checked one disabled and one that cannot be
// checked. The mark is in each state's title color.
void TestTheCheckGutterCaseMatchesItsReferences() {
  const std::array<std::pair<Variant, const char *>, 2> cases{
      {{Variant::kLight, "menu-check-gutter"},
       {Variant::kDark, "menu-check-gutter-dark"}}};
  for (const auto &[variant, name] : cases) {
    Rig rig;
    Image canvas = Canvas(320, 160);
    rig.Loop().Then([&rig] {
      TellApps(rig.Worker());
      TellFocus(rig.Worker(), 0, false,
                {CheckableItem(1, "Show Bars", true),
                 CheckableItem(2, "Show Tabs", false),
                 CheckableItem(3, "Hovered Mark", true),
                 {.item = 4,
                  .title = "Disabled Mark",
                  .enabled = false,
                  .shortcut = "",
                  .checkable = true,
                  .checked = true},
                 ZoomIn(5)});
    });
    PlaceFileMenu(rig, canvas, 0, variant, "Hovered Mark");
    Expect(rig.Run() == 1);
    Expect(MatchesReference(name, canvas));
  }
}

// Covers: desktop R36, R37, R69, Reference cases: two tiles, one running and
// one active, at scales 1 and 2.
void TestTheDockCaseMatchesItsReferenceAtBothScales() {
  for (const double scale : {1.0, 2.0}) {
    Rig rig(scale);
    Image canvas = Canvas(Pixels(200, scale), Pixels(72, scale));
    rig.Loop().Then([&rig] {
      TellApps(rig.Worker());
      TellState(rig.Worker(), 0, worker_if::RunState::kRunning);
      TellState(rig.Worker(), 1, worker_if::RunState::kRunning);
      TellFocus(rig.Worker(), 1, true);
    });
    rig.Loop().Then([&rig, &canvas, scale] {
      const Announced dock = Need(rig.Output(), "dock");
      Place(canvas, rig.Drawn(dock, Variant::kLight), Pixels(38, scale),
            Pixels(4, scale));
    });
    Expect(rig.Run() == 1);
    Expect(MatchesReference(scale == 1.0 ? "dock" : "dock-scale-2", canvas));
  }
}

// Covers: desktop R39, R69, Reference cases: About Solibre.
void TestTheAboutCaseMatchesItsReference() {
  Rig rig;
  Image canvas = Canvas(320, 220);
  FocusDemoThenClickTitle(rig, "Solibre");
  rig.Loop().Then([&rig] { ClickItem(rig, "About Solibre"); });
  rig.Loop().Then([&rig, &canvas] {
    Place(canvas,
          rig.Drawn(Need(rig.Output(), "About Solibre"), Variant::kLight), 0,
          0);
  });
  Expect(rig.Run() == 1);
  Expect(MatchesReference("about", canvas));
}

// One line of the boxes file: `<name> <x> <y> <width> <height>`, in the pixels
// of the screen at scale 2, for a box of a window placed at (`x`, `y`) units.
std::string BoxLine(const std::string &name, const solibre::display::RectF &box,
                    int x, int y) {
  const auto placed = DeviceBounds({.x = box.x + x,
                                    .y = box.y + y,
                                    .width = box.width,
                                    .height = box.height},
                                   kScaleTwo);
  Expect(placed.width > 0 && placed.height > 0);
  return BoxFileLine(name, placed.x, placed.y, placed.width, placed.height);
}

// The box of the node `levels` above the text, in the window, as a line.
std::string TextBox(Rig &rig, const Announced &window, const std::string &text,
                    int levels, const std::string &name) {
  const auto box =
      BoxOf(rig.LaidOut(window), AboveText(rig, window, text, levels));
  return BoxLine(name, box, window.x, window.y);
}

// Files' window at scale 2, once its first transaction is done, drawn in its
// 800 by 480 units.
Image FilesWindowAtScaleTwo() {
  const std::string bundle = "/system/current/applications/files.app";
  solibre::toolkit::testing::Joined joined(
      StageOptions{.scale = kScaleTwo,
                   .desktop = false,
                   .bundle = bundle,
                   .screen_width = kScreenWidth,
                   .screen_height = kScreenHeight});
  solibre::filechooser::testing::AddKindIcon(joined.loop->IconFiles(),
                                             "folder");
  solibre::filechooser::testing::AddKindIcon(joined.loop->IconFiles(),
                                             "document");
  joined.loop->WhenIdle([&joined] { return joined.stage.Settle(); });
  solibre::filechooser::testing::FakeFolders folders;
  solibre::fileoperations::fakes::Clock clock;
  // Files' tests start the steady time a second in, as the Files window's
  // first click expects.
  clock.steady = 1000;
  std::vector<Entry> entries;
  for (const char *name : {"desktop", "documents", "music", "pictures"}) {
    entries.push_back(solibre::filechooser::testing::Folder(name));
  }
  entries.push_back(solibre::filechooser::testing::Document("notes.txt", 1500));
  folders.Set(solibre::filechooser::testing::kHome, std::move(entries));
  const solibre::files::testing::WindowKit kit(folders, clock);
  solibre::files::testing::KeepingOwner owner;
  FilesWindow window(joined.application, kit.services, owner, 1,
                     solibre::files::WindowRecord{
                         .folder = solibre::filechooser::testing::kHome});
  Expect(window.Open());
  Expect(joined.Run() == 1);
  return joined.stage.Drawn(joined.loop->Mirror().Committed(1)->tree,
                            SizeD{.width = 800, .height = 480},
                            Variant::kLight);
}

// Covers: desktop R69, R71, Reference cases, Smoke test (desktop-boxes.txt):
// the bar, the dock and Files' window at scale 2 match their reference, and
// each tile, bar title and menu item has its box, by name, in screen pixels
// at scale 2, as the smoke test clicks them.
void TestTheDesktopAtScaleTwoMatchesItsReferenceAndWritesItsBoxes() {
  // The screen of the smoke test's second boot, whose clicks the boxes give.
  constexpr int kWidth = 1280;
  constexpr int kHeight = 800;
  Rig rig(kScaleTwo, kWidth, kHeight);
  std::string boxes;
  std::optional<Image> bar_image;
  std::optional<Image> dock_image;
  rig.Loop().Then([&rig] {
    TellFiveApps(rig.Worker());
    TellState(rig.Worker(), 0, worker_if::RunState::kRunning);
    TellFocus(rig.Worker(), 0, true, FilesMenu());
  });
  rig.Loop().Then([&] {
    const Announced bar = Need(rig.Output(), "bar");
    const Announced dock = Need(rig.Output(), "dock");
    bar_image = rig.Drawn(bar, Variant::kLight);
    dock_image = rig.Drawn(dock, Variant::kLight);
    // The tiles are the spec's boxes: padding 4, 56 square, a gap of 4.
    boxes += BoxLine("tile-files", {.x = 4, .y = 4, .width = 56, .height = 56},
                     dock.x, dock.y);
    boxes +=
        BoxLine("tile-spreadsheet",
                {.x = 64, .y = 4, .width = 56, .height = 56}, dock.x, dock.y);
    boxes +=
        BoxLine("tile-system-settings",
                {.x = 124, .y = 4, .width = 56, .height = 56}, dock.x, dock.y);
    boxes +=
        BoxLine("tile-text-editor",
                {.x = 184, .y = 4, .width = 56, .height = 56}, dock.x, dock.y);
    boxes += BoxLine("tile-demo", {.x = 244, .y = 4, .width = 56, .height = 56},
                     dock.x, dock.y);
    boxes += TextBox(rig, bar, "Solibre", 1, "title-solibre");
    boxes += TextBox(rig, bar, "Files", 1, "title-files");
    boxes += TextBox(rig, bar, "File", 1, "title-file");
    ClickTitle(rig, "Solibre");
  });
  rig.Loop().Then([&] {
    boxes += TextBox(rig, Need(rig.Output(), "menu"), "About Solibre", 2,
                     "item-about-solibre");
    MoveOntoTitle(rig, "Files");
  });
  rig.Loop().Then([&] {
    const Announced menu = Need(rig.Output(), "menu");
    boxes += TextBox(rig, menu, "About Files", 2, "item-about-files");
    boxes += TextBox(rig, menu, "Settings\xE2\x80\xA6", 2, "item-settings");
    boxes += TextBox(rig, menu, "Quit Files", 2, "item-quit-files");
    MoveOntoTitle(rig, "File");
  });
  rig.Loop().Then([&] {
    const Announced menu = Need(rig.Output(), "menu");
    boxes += TextBox(rig, menu, "New Window", 2, "item-new-window");
    boxes += TextBox(rig, menu, "Close Window", 2, "item-close-window");
    // The demo's View title, which the apps' own titles put right of Edit.
    TellMenus(rig.Worker(), 4, {"Edit", "View"});
  });
  rig.Loop().Then([&] {
    boxes +=
        TextBox(rig, Need(rig.Output(), "bar"), "View", 1, "title-view-demo");
    // Text Editor's View title, after its File and Edit.
    TellMenus(rig.Worker(), 3, {"File", "Edit", "View"});
  });
  rig.Loop().Then([&] {
    boxes +=
        TextBox(rig, Need(rig.Output(), "bar"), "View", 1, "title-view-editor");
  });
  Expect(rig.Run() == 1);
  Expect(bar_image && dock_image);
  if (!bar_image || !dock_image) {
    return;
  }
  const Announced dock = Need(rig.Output(), "dock");
  Image canvas = Canvas(kWidth * 2, kHeight * 2);
  Place(canvas, *bar_image, 0, 0);
  Place(canvas, FilesWindowAtScaleTwo(), 2 * 40, 2 * 60);
  Place(canvas, *dock_image, 2 * dock.x, 2 * dock.y);
  Expect(MatchesReference("desktop-scale-2", canvas));

  if (const std::optional<std::string> folder = FolderToWrite()) {
    std::ofstream(*folder + "/desktop-boxes.txt") << boxes;
    return;
  }
  std::ifstream file("tests/smoke/references/desktop-boxes.txt");
  const std::string held((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
  Expect(held == boxes);
}

// Covers: desktop R37: a tile whose app names no icon, or whose icon's rasters
// can't be read, shows the toolkit's generic app icon (toolkit-parts R29).
void TestATileWithNoIconOrAnUnreadableOneShowsTheGenericIcon() {
  Rig rig;
  auto &icons = rig.Loop().IconFiles();
  icons.files.erase(kDemoBundle + "/icons/demo-1x.pam");
  icons.files.erase(kDemoBundle + "/icons/demo-2x.pam");
  icons.reads.clear();
  rig.Loop().Then([&rig] {
    Expect(rig.Worker()
               .Core()
               .OnCore(worker_if::FoundApp{.app = 0,
                                           .count = 2,
                                           .id = "org.solibre.files",
                                           .name = "Files",
                                           .bundle = kFilesBundle,
                                           .icon = ""})
               .has_value());
    TellApp(rig.Worker(), 1);
  });
  rig.Loop().Then([&rig] {
    const auto &reads = rig.Loop().IconFiles().reads;
    const std::string own =
        rig.Loop().IconFiles().generic + "/icons/app-1x.pam";
    // The icons are kept by path, so the second tile reads nothing more.
    Expect(std::ranges::count(reads, own) >= 1);
    Expect(std::ranges::count(reads, kDemoBundle + "/icons/demo-1x.pam") == 1);
    Expect(std::ranges::count(reads, kFilesBundle + "/icons/files-1x.pam") ==
           0);
  });
  Expect(rig.Run() == 1);
  Expect(rig.Loop().Rejected().empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestATileWithNoIconOrAnUnreadableOneShowsTheGenericIcon();
  TestTheBarIsMadeAtOnceAndTheDockOnceEveryAppIsKnown();
  TestTheTitlesAreTheSystemsThenTheFocusedAppsAndItsMenus();
  TestAPressOnATitleOpensItsMenuBelowItAndAnotherPressClosesIt();
  TestThePointerOntoAnotherTitleSwitchesTheMenu();
  TestThePointerOntoATitleWithNoMenuOpenOpensNothing();
  TestAPressOnTheBarOutsideATitleAndEscapeCloseTheMenu();
  TestAFurtherMenusCheckedItemShowsItsMark();
  TestAnEnabledItemPicksAndADisabledOneDoesNothing();
  TestAnItemOfASubmenuPicksIt();
  TestAPressOnATileActivatesItsAppUnlessAMenuIsOpen();
  TestAboutSolibreIsOneWindowAndItsCloseButtonClosesIt();
  TestAnAppsAboutIsAskedOfTheAppAndOpensNoDesktopWindow();
  TestANewScreenSizeMakesTheBarAndTheDockAgain();
  TestTheOpenAppMenuFollowsItsAppsState();
  TestAMenuWithAVeryLongTitleIsCutAt480Units();
  TestTheMenuBarCaseMatchesItsReference();
  TestTheMenusCaseMatchesItsReference();
  TestTheCheckGutterCaseMatchesItsReferences();
  TestTheDockCaseMatchesItsReferenceAtBothScales();
  TestTheAboutCaseMatchesItsReference();
  TestTheDesktopAtScaleTwoMatchesItsReferenceAndWritesItsBoxes();
  return check_status();
}
