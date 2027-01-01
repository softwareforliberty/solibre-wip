// Covers: scene-workers R24, R32, R60; toolkit-demo R10, R27, R35, R44, R56;
// desktop R22, R49; files-app R39, R42; toolkit-parts R10, R11, R12, R14, R70
//
// The scene trees: the rules of Tree rules and the counts of Limits, the
// pending and committed copies, the version 2 properties parsed once, the
// motion messages counted, and what a commit says changed.
#include "core/app_role.h"
#include "core/scene_tree.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "menu_batches.h"
#include "placed.h"
#include "protocol/app.h"
#include "scene/text_rope.h"
#include "scene/values.h"
#include "tracking_allocator.h"

// The numbers are the spec's limits and the cases' boxes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AppRole;
using solibre::display::AreaAnswer;
using solibre::display::AreaProps;
using solibre::display::BoxCorners;
using solibre::display::BoxEdges;
using solibre::display::BoxProps;
using solibre::display::ChangedWindow;
using solibre::display::CommitResult;
using solibre::display::FieldProps;
using solibre::display::FocusRequest;
using solibre::display::GridAnswer;
using solibre::display::GridCall;
using solibre::display::GridProps;
using solibre::display::GridSet;
using solibre::display::MappedText;
using solibre::display::NewWindow;
using solibre::display::Node;
using solibre::display::NodeChange;
using solibre::display::SceneTrees;
using solibre::display::ScrollRequest;
using solibre::display::SurfacePixels;
using solibre::display::SwitchProps;
using solibre::display::TextProps;
using solibre::display::TooltipText;
using solibre::display::Window;
using solibre::display::protocol::app::FromApp;
using solibre::display::protocol::app::NodeKind;
using solibre::display::scene::DefaultRopeAllocator;
using solibre::display::scene::RopeAllocator;
using solibre::display::scene::TextRope;
using solibre::display::testing::Placed;
using solibre::display::testing::TrackingAllocator;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;

// One of the app's messages, with the fields a case cares about.
FromApp Create(std::uint32_t window, int width = 100, int height = 80,
               std::string title = "t") {
  return app::CreateWindow{.window = window,
                           .title = std::move(title),
                           .width = width,
                           .height = height,
                           .min_width = 64,
                           .min_height = 64,
                           .resizable = true};
}
// A window of the desktop's kinds, at `x`, `y`, anchored to a node of the bar
// when `anchor` isn't -1 (desktop R34, R35).
solibre::display::testing::Listed CreateKind(std::uint32_t window,
                                             app::WindowKind kind, int width,
                                             int height, int x = 0, int y = 0,
                                             int anchor = -1) {
  app::CreateWindow create{.window = window,
                           .title = "t",
                           .width = width,
                           .height = height,
                           .min_width = 64,
                           .min_height = 64,
                           .resizable = false,
                           .kind = kind,
                           .x = x,
                           .y = y,
                           .anchor = anchor};
  // A menu has its items (R27).
  if (kind == app::WindowKind::kMenu) {
    return {.head = create,
            .items = {
                {.item = 1, .title = "Item", .enabled = true, .shortcut = ""}}};
  }
  return {.head = create, .items = {}};
}
FromApp Destroy(std::uint32_t window) { return app::DestroyWindow{window}; }
FromApp Add(std::uint32_t window, std::uint32_t node, std::uint32_t parent,
            NodeKind kind = NodeKind::kBox, std::uint32_t row = 0,
            std::uint32_t before = 0) {
  return app::NodeAdd{.window = window,
                      .node = node,
                      .parent = parent,
                      .kind = kind,
                      .row = row,
                      .before = before};
}
FromApp Remove(std::uint32_t window, std::uint32_t node) {
  return app::NodeRemove{.window = window, .node = node};
}
app::SetBox Box(std::uint32_t window, std::uint32_t node, int x, int y, int w,
                int h, bool clip = false) {
  app::SetBox box;
  box.window = window;
  box.node = node;
  box.item.x = x;
  box.item.y = y;
  box.item.width = w;
  box.item.height = h;
  box.container.clip = clip;
  return box;
}
app::SetRegion Region(std::uint32_t window, std::uint32_t node) {
  app::SetRegion message;
  message.window = window;
  message.node = node;
  return message;
}
app::SetText Text(std::uint32_t window, std::uint32_t node, std::string text) {
  app::SetText message;
  message.window = window;
  message.node = node;
  message.text = std::move(text);
  return message;
}

// The message's problem, or `ok`. A menu's list goes in batches.
std::string Says(SceneTrees &trees,
                 const solibre::display::testing::Listed &listed,
                 const SurfacePixels &pixels = {}) {
  for (const FromApp &one : solibre::display::testing::InBatches(listed)) {
    if (const auto done = trees.Apply(one, pixels); !done) {
      return done.error();
    }
  }
  return "ok";
}

// The window's problem, or `ok`; a menu window's list is empty.
std::string Says(SceneTrees &trees, const app::CreateWindow &message,
                 const SurfacePixels &pixels = {}) {
  return Says(trees,
              solibre::display::testing::Listed{.head = message, .items = {}},
              pixels);
}

// The message's problem, or `ok`.
std::string Says(SceneTrees &trees, const FromApp &message,
                 const SurfacePixels &pixels = {}) {
  const auto done = trees.Apply(message, pixels);
  return done ? "ok" : done.error();
}

// Applies the message, saying whether the trees took it.
bool Takes(SceneTrees &trees, const solibre::display::testing::Listed &listed,
           const SurfacePixels &pixels = {}) {
  return Says(trees, listed, pixels) == "ok";
}

bool Takes(SceneTrees &trees, const FromApp &message,
           const SurfacePixels &pixels = {}) {
  return Says(trees, message, pixels) == "ok";
}

// A rope allocator that has no memory.
class FailingAllocator final : public RopeAllocator {
 public:
  void *Allocate(std::size_t /*bytes*/) override { return nullptr; }
  void Deallocate(void * /*memory*/, std::size_t /*bytes*/) override {}
};

// A rope allocator that gives memory until it is told to fail.
class SwitchedAllocator final : public RopeAllocator {
 public:
  void Fail() { failing_ = true; }
  void *Allocate(std::size_t bytes) override {
    return failing_ ? nullptr : DefaultRopeAllocator().Allocate(bytes);
  }
  void Deallocate(void *memory, std::size_t bytes) override {
    DefaultRopeAllocator().Deallocate(memory, bytes);
  }

 private:
  bool failing_ = false;
};

// A rope allocator that counts what it gives.
class CountingAllocator final : public RopeAllocator {
 public:
  void *Allocate(std::size_t bytes) override {
    ++allocations_;
    return DefaultRopeAllocator().Allocate(bytes);
  }
  void Deallocate(void *memory, std::size_t bytes) override {
    DefaultRopeAllocator().Deallocate(memory, bytes);
  }
  [[nodiscard]] std::size_t Allocations() const { return allocations_; }

 private:
  std::size_t allocations_ = 0;
};

// A trees object with window 1 shown, 100 by 80, and nothing pending.
SceneTrees Shown() {
  SceneTrees trees(1);
  Expect(Takes(trees, Create(1)));
  (void)trees.Commit();
  return trees;
}

const ChangedWindow *ChangeOf(const CommitResult &result, std::uint32_t id) {
  for (const ChangedWindow &window : result.changed) {
    if (window.id == id) {
      return &window;
    }
  }
  return nullptr;
}

// The change of one node in a result, or null.
const NodeChange *NodeOf(const CommitResult &result, std::uint32_t window,
                         std::uint32_t node) {
  const ChangedWindow *changed = ChangeOf(result, window);
  if (changed == nullptr) {
    return nullptr;
  }
  for (const NodeChange &change : changed->nodes) {
    if (change.node == node) {
      return &change;
    }
  }
  return nullptr;
}

std::size_t NodesChanged(const CommitResult &result, std::uint32_t window) {
  const ChangedWindow *changed = ChangeOf(result, window);
  return changed == nullptr ? 0 : changed->nodes.size();
}

// A committed node, or a node of nothing but its starting values when the
// window or the node isn't there (a case says so with `Has`).
const Node &Shown(const SceneTrees &trees, std::uint32_t window,
                  std::uint32_t node) {
  static const Node kNothing;
  const auto *shown = trees.Committed(window);
  const Node *found = shown == nullptr ? nullptr : shown->tree.Find(node);
  return found == nullptr ? kNothing : *found;
}
bool Has(const SceneTrees &trees, std::uint32_t window, std::uint32_t node) {
  const auto *shown = trees.Committed(window);
  return shown != nullptr && shown->tree.Find(node) != nullptr;
}
std::size_t NodeCount(const SceneTrees &trees, std::uint32_t window) {
  const auto *shown = trees.Committed(window);
  return shown == nullptr ? 0 : shown->tree.Size();
}

// The properties of a committed node, as the kind says; the kind's starting
// values when the node isn't there or is of another kind.
template <typename Props>
Props PropsOf(const SceneTrees &trees, std::uint32_t window,
              std::uint32_t node) {
  const Props *props = std::get_if<Props>(&Shown(trees, window, node).props);
  return props == nullptr ? Props{} : *props;
}

// A set-surface message of the given pixel size and stride, which carries
// `bytes` bytes.
FromApp Surface(std::uint32_t node, std::uint32_t pixel_width,
                std::uint32_t pixel_height, std::uint32_t stride,
                std::uint32_t bytes) {
  auto message = Placed<app::SetSurface>(node, 0, 0, 10, 10);
  message.pixels.bytes = bytes;
  message.pixel_width = pixel_width;
  message.pixel_height = pixel_height;
  message.stride = stride;
  return message;
}

SurfacePixels Pixels(std::size_t count, std::uint32_t value = 7) {
  return std::make_shared<const std::vector<std::uint32_t>>(count, value);
}

// Window 1, shown, with a box 5 at (10, 20) of 50 by 40, which is not
// committed.
SceneTrees WithABox() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(Takes(trees, Box(1, 5, 10, 20, 50, 40)));
  return trees;
}

// Window 1 with a box 5 at (10, 20) of 50 by 40, holding a text 6 at (1, 2) of
// 3 by 4, shown.
SceneTrees WithABoxHoldingAText() {
  SceneTrees trees = WithABox();
  Expect(Takes(trees, Add(1, 6, 5, NodeKind::kText)));
  app::SetText text = Text(1, 6, "t");
  text.item.x = 1;
  text.item.y = 2;
  text.item.width = 3;
  text.item.height = 4;
  Expect(Takes(trees, text));
  (void)trees.Commit();
  return trees;
}

void TestAWindowIsSeenOnlyAfterTheCommitThatCreatesIt() {
  SceneTrees trees(1);
  Expect(Takes(trees, Create(7, 120, 90, "Notes")));
  Expect(trees.Committed(7) == nullptr);
  const CommitResult result = trees.Commit();
  Expect(result.destroyed.empty());
  Expect(result.changed.empty());
  Expect(result.created.size() == 1);
  Expect(trees.Committed(7) != nullptr);
}

void TestACreatedWindowIsReportedWithItsTitleAndSizeAndHasItsRoot() {
  SceneTrees trees(1);
  Expect(Takes(trees, Create(7, 120, 90, "Notes")));
  const CommitResult result = trees.Commit();
  const NewWindow &window = result.created.at(0);
  Expect(window.id == 7);
  Expect(window.title == "Notes");
  Expect(window.width == 120);
  Expect(window.height == 90);
  Expect(window.min_width == 64 && window.min_height == 64);
  Expect(window.resizable);
  const Window &shown = *trees.Committed(7);
  Expect(shown.title == "Notes");
  Expect(shown.tree.Width() == 120);
  Expect(shown.tree.Height() == 90);
  // Node 0 is the content box, and the only node.
  Expect(shown.tree.Size() == 1);
  Expect(shown.min_width == 64 && shown.resizable);
}

void TestAChangeIsSeenOnlyAfterTheCommit() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(Takes(trees, Box(1, 5, 1, 2, 30, 40)));
  Expect(!Has(trees, 1, 5));
  (void)trees.Commit();
  Expect(Has(trees, 1, 5));
  Expect(Shown(trees, 1, 5).item.width == 30);
  Expect(Shown(trees, 1, 5).parent == 0);
  Expect(Shown(trees, 1, 0).children.size() == 1);
}

// Covers: desktop R54: a `set-title` shows at the commit, once, and a title
// the window already has is no change.
void TestATitleIsSeenOnlyAfterTheCommitAndOnlyWhenItChanged() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, app::SetTitle{.window = 1, .title = "Documents"}));
  Expect(trees.Committed(1)->title == "t");
  const CommitResult result = trees.Commit();
  using Retitled = std::pair<std::uint32_t, std::string>;
  Expect(result.retitled == std::vector<Retitled>{{1, "Documents"}});
  Expect(trees.Committed(1)->title == "Documents");
  Expect(Takes(trees, app::SetTitle{.window = 1, .title = "Documents"}));
  Expect(trees.Commit().retitled.empty());
  Expect(Takes(trees, app::SetTitle{.window = 1, .title = "Home"}));
  Expect(Takes(trees, app::SetTitle{.window = 1, .title = "t"}));
  Expect(Takes(trees, app::SetTitle{.window = 1, .title = "Documents"}));
  Expect(trees.Commit().retitled.empty());
}

// Covers: desktop R54: a title for a window that is not in use is a problem,
// and one set in the transaction that creates a window is the new window's.
void TestATitleNeedsAWindowInUseAndANewWindowTakesIt() {
  SceneTrees trees(1);
  Expect(Says(trees, app::SetTitle{.window = 3, .title = "x"}) ==
         "window 3 is not in use");
  Expect(Takes(trees, Create(3)));
  Expect(Takes(trees, app::SetTitle{.window = 3, .title = "Home"}));
  const CommitResult result = trees.Commit();
  Expect(result.created.at(0).title == "Home");
  Expect(result.retitled.empty());
}

// Covers: desktop R26, R41: a button keeps its `hover-events` and a surface
// its `alpha`, which `set-button` and `set-surface` replace with the rest.
void TestAButtonKeepsItsHoverEventsAndASurfaceItsAlpha() {
  const SurfacePixels pixels =
      std::make_shared<const std::vector<std::uint32_t>>(4, 0);
  const auto set_both = [&pixels](SceneTrees &trees, bool on) {
    auto button = Placed<app::SetButton>(5, 0, 0, 10, 10);
    button.hover_events = on;
    Expect(Takes(trees, button));
    auto surface = Placed<app::SetSurface>(6, 0, 0, 4, 4);
    surface.pixels.bytes = 16;
    surface.pixel_width = 2;
    surface.pixel_height = 2;
    surface.stride = 8;
    surface.alpha = on;
    Expect(trees.Apply(std::move(surface), pixels).has_value());
  };
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kButton)));
  Expect(Takes(trees, Add(1, 6, 0, NodeKind::kSurface)));
  set_both(trees, true);
  (void)trees.Commit();
  Expect(std::get<solibre::display::ButtonProps>(Shown(trees, 1, 5).props)
             .hover_events);
  Expect(
      std::get<solibre::display::SurfaceProps>(Shown(trees, 1, 6).props).alpha);
  set_both(trees, false);
  const CommitResult result = trees.Commit();
  Expect(!std::get<solibre::display::ButtonProps>(Shown(trees, 1, 5).props)
              .hover_events);
  Expect(!std::get<solibre::display::SurfaceProps>(Shown(trees, 1, 6).props)
              .alpha);
  // Each is a change the window shows, whatever else stayed the same.
  Expect(ChangeOf(result, 1) != nullptr);
  Expect(ChangeOf(result, 1)->nodes.size() == 2);
}

// ----- The desktop's windows (desktop R34, R35).

const AppRole &TheDesktopsRole() {
  static const AppRole kRole(true);
  return kRole;
}

SceneTrees ForTheDesktop() {
  SceneTrees trees(1);
  trees.SetRole(TheDesktopsRole());
  return trees;
}

void TestAnAppThatIsNotTheDesktopMakesNormalWindowsOnly() {
  SceneTrees trees(1);
  for (const app::WindowKind kind :
       {app::WindowKind::kBar, app::WindowKind::kDock,
        app::WindowKind::kMenu}) {
    Expect(Says(trees, CreateKind(1, kind, 100, 28)) ==
           "a desktop window from an app that is not the desktop");
  }
  Expect(Says(trees, CreateKind(1, app::WindowKind::kNormal, 100, 80)) == "ok");
}

void TestTheDesktopsWindowsKeepTheirKindAndPlace() {
  SceneTrees trees = ForTheDesktop();
  Expect(Says(trees, CreateKind(1, app::WindowKind::kBar, 1920, 28, 4, 5)) ==
         "ok");
  Expect(Says(trees, CreateKind(2, app::WindowKind::kDock, 400, 68, 6, 7)) ==
         "ok");
  Expect(Says(trees, CreateKind(3, app::WindowKind::kMenu, 150, 90, 8, 9)) ==
         "ok");
  (void)trees.Commit();
  const Window &bar = *trees.Committed(1);
  Expect(bar.kind == app::WindowKind::kBar && bar.x == 4 && bar.y == 5);
  Expect(bar.tree.Width() == 1920 && bar.tree.Height() == 28);
  Expect(trees.Committed(2)->kind == app::WindowKind::kDock);
  Expect(trees.Committed(3)->kind == app::WindowKind::kMenu);
  Expect(trees.Committed(3)->x == 8 && trees.Committed(3)->y == 9);
}

void TestOnlyOneBarOneDockAndThreeMenusAtATime() {
  SceneTrees trees = ForTheDesktop();
  Expect(Says(trees, CreateKind(1, app::WindowKind::kBar, 100, 28)) == "ok");
  Expect(Says(trees, CreateKind(2, app::WindowKind::kBar, 100, 28)) ==
         "more desktop windows of its kind than the limit");
  Expect(Says(trees, CreateKind(3, app::WindowKind::kDock, 100, 68)) == "ok");
  Expect(Says(trees, CreateKind(4, app::WindowKind::kDock, 100, 68)) ==
         "more desktop windows of its kind than the limit");
  Expect(Says(trees, CreateKind(5, app::WindowKind::kMenu, 100, 68)) == "ok");
  Expect(Says(trees, CreateKind(6, app::WindowKind::kMenu, 100, 68)) == "ok");
  // A menu, its submenu and a menu of the dock's own (R36).
  Expect(Says(trees, CreateKind(7, app::WindowKind::kMenu, 100, 68)) == "ok");
  Expect(Says(trees, CreateKind(8, app::WindowKind::kMenu, 100, 68)) ==
         "more desktop windows of its kind than the limit");
  // A destroyed one makes room.
  Expect(Says(trees, Destroy(6)) == "ok");
  Expect(Says(trees, CreateKind(8, app::WindowKind::kMenu, 100, 68)) == "ok");
}

void TestADesktopWindowOfNoSizeNeedsAnAnchorAndANormalOneNeedsItsMinimum() {
  SceneTrees trees = ForTheDesktop();
  Expect(Says(trees, CreateKind(1, app::WindowKind::kBar, 0, 28)) ==
         "a desktop window of no size and no anchor");
  Expect(Says(trees, CreateKind(1, app::WindowKind::kMenu, 100, 0)) ==
         "a desktop window of no size and no anchor");
  Expect(Says(trees, CreateKind(1, app::WindowKind::kMenu, 0, 0)) ==
         "a desktop window of no size and no anchor");
  // The desktop's windows may be smaller than a normal window's 64.
  Expect(Says(trees, CreateKind(1, app::WindowKind::kDock, 1, 1)) == "ok");
  Expect(Says(trees, CreateKind(2, app::WindowKind::kNormal, 63, 80)) != "ok");
  Expect(Says(trees, CreateKind(2, app::WindowKind::kNormal, 0, 0)) != "ok");
}

// ----- Window options, panels and owners (toolkit-parts R10 to R14).

// A window of `kind` with title-bar `buttons` and an `owner` (-1 for none).
FromApp CreateOwned(std::uint32_t window, app::WindowKind kind,
                    std::uint8_t buttons, int owner) {
  app::CreateWindow message{.window = window,
                            .title = "t",
                            .width = 100,
                            .height = 80,
                            .min_width = 64,
                            .min_height = 64,
                            .resizable = true,
                            .kind = kind};
  message.buttons = buttons;
  message.owner = owner;
  return message;
}

// Covers: toolkit-parts R10, R12
void TestAWindowKeepsItsButtonsAndItsOwner() {
  SceneTrees trees(1);
  Expect(Says(trees, Create(1)) == "ok");
  (void)trees.Commit();
  Expect(Says(trees, CreateOwned(2, app::WindowKind::kNormal, 3, 1)) == "ok");
  (void)trees.Commit();
  Expect(trees.Committed(1)->buttons == 1 && trees.Committed(1)->owner == 0);
  Expect(trees.Committed(2)->buttons == 3 && trees.Committed(2)->owner == 1);
}

// Covers: toolkit-parts R11, R14
void TestAnAppMakesPanelWindowsAndTheDesktopDoesNot() {
  SceneTrees trees(1);
  Expect(Says(trees, CreateOwned(1, app::WindowKind::kPanel, 1, -1)) == "ok");
  (void)trees.Commit();
  Expect(trees.Committed(1)->kind == app::WindowKind::kPanel);
  Expect(Says(trees, CreateOwned(2, app::WindowKind::kPanel, 1, -1)) == "ok");
  SceneTrees desktop = ForTheDesktop();
  Expect(Says(desktop, CreateOwned(1, app::WindowKind::kPanel, 1, -1)) ==
         "the desktop asks for a panel window");
}

// Covers: toolkit-parts R11, R14
void TestAPanelWindowHoldsTheMinimumOfANormalOne() {
  SceneTrees trees(1);
  app::CreateWindow message{.window = 1,
                            .title = "t",
                            .width = 63,
                            .height = 80,
                            .min_width = 64,
                            .min_height = 64,
                            .resizable = true,
                            .kind = app::WindowKind::kPanel};
  Expect(Says(trees, message) != "ok");
  message.width = 64;
  message.min_width = 65;
  Expect(Says(trees, message) != "ok");
}

// Covers: toolkit-parts R12, R14
void TestAnOwnerIsTheSendersOwnShownNormalWindow() {
  SceneTrees trees(1);
  const std::string refused = "owner is not a shown normal window of the app";
  // No window 7, and window 1 not yet shown.
  Expect(Says(trees, CreateOwned(2, app::WindowKind::kNormal, 1, 7)) ==
         refused);
  Expect(Says(trees, Create(1)) == "ok");
  Expect(Says(trees, CreateOwned(2, app::WindowKind::kNormal, 1, 1)) ==
         refused);
  (void)trees.Commit();
  Expect(Says(trees, CreateOwned(2, app::WindowKind::kNormal, 1, 1)) == "ok");
  (void)trees.Commit();
  // A window of a kind other than normal, and a window itself.
  Expect(Says(trees, CreateOwned(3, app::WindowKind::kPanel, 1, -1)) == "ok");
  (void)trees.Commit();
  Expect(Says(trees, CreateOwned(4, app::WindowKind::kNormal, 1, 3)) ==
         refused);
  Expect(Says(trees, CreateOwned(4, app::WindowKind::kNormal, 1, 4)) ==
         refused);
}

// Covers: toolkit-parts R14
void TestTheDesktopNamesNoOwner() {
  SceneTrees desktop = ForTheDesktop();
  Expect(Says(desktop, CreateOwned(1, app::WindowKind::kNormal, 1, -1)) ==
         "ok");
  (void)desktop.Commit();
  Expect(Says(desktop, CreateOwned(2, app::WindowKind::kNormal, 1, 1)) ==
         "the desktop names an owner");
}

// Covers: toolkit-parts R70
void TestABoxCanBeHiddenAndShownAgain() {
  SceneTrees trees(1);
  Expect(Says(trees, Create(1)) == "ok");
  Expect(Says(trees, Add(1, 5, 0)) == "ok");
  auto box = Box(1, 5, 0, 0, 10, 10);
  box.hidden = true;
  Expect(Says(trees, box) == "ok");
  (void)trees.Commit();
  const auto *props = std::get_if<solibre::display::BoxProps>(
      &trees.Committed(1)->tree.Find(5)->props);
  Expect(props != nullptr && props->hidden);
  box.hidden = false;
  Expect(Says(trees, box) == "ok");
  (void)trees.Commit();
  Expect(!std::get<solibre::display::BoxProps>(
              trees.Committed(1)->tree.Find(5)->props)
              .hidden);
}

// The desktop's trees with a 1920 by 28 bar shown and one box in it, node 3.
SceneTrees WithABar() {
  SceneTrees trees = ForTheDesktop();
  Expect(Says(trees, CreateKind(1, app::WindowKind::kBar, 1920, 28)) == "ok");
  Expect(Says(trees, Add(1, 3, 0)) == "ok");
  (void)trees.Commit();
  return trees;
}

// The same, with a menu, window 2, anchored to the box and shown.
SceneTrees WithABarAndItsMenu() {
  SceneTrees trees = WithABar();
  Expect(Says(trees, CreateKind(2, app::WindowKind::kMenu, 0, 0, 0, 0, 3)) ==
         "ok");
  (void)trees.Commit();
  return trees;
}

void TestAnAnchoredMenuIsFittedAndNamesANodeOfTheBar() {
  const SceneTrees trees = WithABarAndItsMenu();
  const Window &menu = *trees.Committed(2);
  Expect(menu.anchor == 3 && menu.kind == app::WindowKind::kMenu);
  Expect(menu.tree.Width() == 0 && menu.tree.Height() == 0);
}

void TestEachAnchorErrorIsAProblem() {
  SceneTrees trees = WithABar();
  // No node of that number in the bar, or the root, which isn't a title.
  Expect(Says(trees, CreateKind(2, app::WindowKind::kMenu, 0, 0, 0, 0, 4)) ==
         "an anchor that is no node of the bar");
  Expect(Says(trees, CreateKind(2, app::WindowKind::kMenu, 0, 0, 0, 0, 0)) ==
         "an anchor that is no node of the bar");
  // Not a fitted menu.
  Expect(Says(trees, CreateKind(2, app::WindowKind::kMenu, 100, 80, 0, 0, 3)) ==
         "an anchor on a window that is not a fitted menu");
  Expect(Says(trees, CreateKind(2, app::WindowKind::kDock, 0, 0, 0, 0, 3)) ==
         "an anchor on a window that is not a fitted menu");
  Expect(Says(trees, CreateKind(2, app::WindowKind::kNormal, 0, 0, 0, 0, 3)) !=
         "ok");
}

void TestAnAnchorWithNoBarShownIsAProblem() {
  SceneTrees trees = ForTheDesktop();
  Expect(Says(trees, CreateKind(2, app::WindowKind::kMenu, 0, 0, 0, 0, 3)) ==
         "an anchor that is no node of the bar");
}

void TestFitSetsTheSizeAndPlaceInBothCopies() {
  SceneTrees trees = WithABarAndItsMenu();
  // The pending copy exists for the shown menu and the bar.
  const std::size_t built = trees.Committed(2)->tree.Size();
  trees.Fit(2, 40, 28, 150, 90);
  const Window &shown = *trees.Committed(2);
  Expect(shown.x == 40 && shown.y == 28);
  Expect(shown.tree.Width() == 150 && shown.tree.Height() == 90);
  (void)trees.Commit();
  const Window &after = *trees.Committed(2);
  Expect(after.x == 40 && after.tree.Width() == 150);
  Expect(after.tree.Size() == built);
}

void TestAWindowIdInUseOrAnAppsWindowPast256IsAProblem() {
  SceneTrees trees(1);
  Expect(Takes(trees, Create(1)));
  Expect(Says(trees, Create(1)) == "window 1 is in use");
  for (std::uint32_t id = 2; id <= 256; ++id) {
    Expect(Takes(trees, Create(id)));
  }
  Expect(Says(trees, Create(257)) == "more than 256 windows");
  // A destroyed one makes room.
  Expect(Takes(trees, Destroy(3)));
  Expect(Takes(trees, Create(257)));
  Expect(Says(trees, Create(3)) == "more than 256 windows");
}

void TestAWindowOverEightThousandDevicePixelsIsAProblem() {
  SceneTrees at_two(2);
  Expect(Takes(at_two, Create(1, 4096, 4096)));
  SceneTrees over(2.00390625);  // 2 + 1/256
  Expect(Says(over, Create(1, 4096, 100)) ==
         "window 1 is more than 8192 device pixels across");
  Expect(Says(over, Create(1, 100, 4096)) ==
         "window 1 is more than 8192 device pixels across");
  Expect(Takes(over, Create(1, 4000, 4000)));
}

void TestTheWindowsOfOneConnectionMayHaveSixtyFourMiDevicePixelsInAll() {
  SceneTrees trees(1);
  for (std::uint32_t id = 1; id <= 4; ++id) {
    Expect(Takes(trees, Create(id, 4096, 4096)));
  }
  Expect(Says(trees, Create(5, 64, 64)) ==
         "windows are more than 64 Mi device pixels in all");
  // A window destroyed before it is shown frees its share.
  Expect(Takes(trees, Destroy(4)));
  Expect(Takes(trees, Create(5, 4096, 4096)));
  // The count is of device pixels: 2048 units square at scale 2 is a quarter.
  SceneTrees at_two(2);
  Expect(Takes(at_two, Create(1, 4096, 4096)));
  Expect(Says(at_two, Create(2, 64, 64)) ==
         "windows are more than 64 Mi device pixels in all");
}

void TestTheDevicePixelLimitIsCheckedAtTheCurrentScaleRoundedHalvesUp() {
  SceneTrees trees(1);
  Expect(Takes(trees, Create(1, 100, 100)));
  trees.SetScale(2.5);
  Expect(Takes(trees, Create(2, 3276, 100)));
  // 3277 x 2.5 is 8192.5, which rounds up to a pixel too many.
  Expect(!Takes(trees, Create(3, 3277, 100)));
  Expect(!Takes(trees, Create(3, 100, 3277)));
}

// Node 5, a 10 by 10 box, is under box 1 and then, with the same properties,
// under box 2, a square of `side` at (`x`, `y`); the commit after.
CommitResult MoveANodeToAnotherParent(int x, int y, int side) {
  SceneTrees trees(1);
  Expect(Takes(trees, Create(1)));
  Expect(Takes(trees, Add(1, 1, 0)));
  Expect(Takes(trees, Box(1, 1, 0, 0, 30, 30)));
  Expect(Takes(trees, Add(1, 2, 0)));
  Expect(Takes(trees, Box(1, 2, x, y, side, side)));
  Expect(Takes(trees, Add(1, 5, 1)));
  Expect(Takes(trees, Box(1, 5, 0, 0, 10, 10)));
  (void)trees.Commit();
  Expect(Takes(trees, Remove(1, 5)));
  Expect(Takes(trees, Add(1, 5, 2)));
  Expect(Takes(trees, Box(1, 5, 0, 0, 10, 10)));
  return trees.Commit();
}

void TestANodeThatMovesToAnotherParentChangesWhateverItsOwnProperties() {
  const CommitResult result = MoveANodeToAnotherParent(50, 40, 20);
  const NodeChange *change = NodeOf(result, 1, 5);
  Expect(change != nullptr);
  if (change != nullptr) {
    Expect(change->structure);
  }
}

// Both parents have the same box, the node is the first child of each and
// draws the same: only its parent differs, which is a change all the same.
void TestANodeThatMovesToAParentWithTheSameBoxChangesByItsParentAlone() {
  const CommitResult result = MoveANodeToAnotherParent(0, 0, 30);
  const NodeChange *change = NodeOf(result, 1, 5);
  Expect(change != nullptr);
  if (change != nullptr) {
    Expect(change->structure && !change->paint && !change->text);
  }
}

void TestANodeRemovedAndAddedAgainUnderItsParentChangesItsStacking() {
  SceneTrees trees(1);
  Expect(Takes(trees, Create(1)));
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(Takes(trees, Box(1, 5, 0, 0, 10, 10)));
  Expect(Takes(trees, Add(1, 6, 0)));
  Expect(Takes(trees, Box(1, 6, 5, 5, 10, 10)));
  (void)trees.Commit();
  // Node 5 goes to the top of its siblings, with the same properties.
  Expect(Takes(trees, Remove(1, 5)));
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(Takes(trees, Box(1, 5, 0, 0, 10, 10)));
  const CommitResult result = trees.Commit();
  Expect(NodeOf(result, 1, 5) != nullptr);
}

void TestDroppingThePendingChangesLeavesTheCommittedTrees() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Create(2)));
  Expect(Takes(trees, Destroy(1)));
  Expect(!Takes(trees, Add(1, 5, 0)));
  trees.DropPending();
  // Window 2 never was, and window 1 is still there to change and destroy.
  Expect(Says(trees, Destroy(2)) == "window 2 is not in use");
  Expect(Takes(trees, Add(1, 5, 0)));
  trees.DropPending();
  Expect(!Takes(trees, Box(1, 5, 0, 0, 1, 1)));
  const CommitResult result = trees.Commit();
  Expect(result.destroyed.empty() && result.created.empty() &&
         result.changed.empty());
  Expect(trees.Committed(1) != nullptr);
  // The count of changes starts again.
  for (int i = 0; i < 4096; ++i) {
    Expect(Takes(trees, Box(1, 0, 0, 0, 100, 80)));
  }
  Expect(!Takes(trees, Box(1, 0, 0, 0, 100, 80)));
  trees.DropPending();
  Expect(Takes(trees, Box(1, 0, 0, 0, 100, 80)));
}

void TestEveryWindowMessageNeedsAWindowInUse() {
  SceneTrees trees(1);
  Expect(Says(trees, Destroy(1)) == "window 1 is not in use");
  Expect(Says(trees, Add(1, 1, 0)) == "window 1 is not in use");
  Expect(Says(trees, Remove(1, 1)) == "window 1 is not in use");
  Expect(Says(trees, Box(1, 0, 0, 0, 1, 1)) == "window 1 is not in use");
  Expect(Says(trees, Text(1, 1, "x")) == "window 1 is not in use");
  Expect(Says(trees, Region(1, 1)) == "window 1 is not in use");
  Expect(Says(trees, Surface(1, 1, 1, 4, 4), Pixels(1)) ==
         "window 1 is not in use");
}

void TestDestroyingAWindowRemovesItAtTheCommit() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Destroy(1)));
  Expect(trees.Committed(1) != nullptr);
  const CommitResult result = trees.Commit();
  Expect(result.destroyed == std::vector<std::uint32_t>{1});
  Expect(result.created.empty());
  Expect(trees.Committed(1) == nullptr);
  // And it is not in use again.
  Expect(Says(trees, Destroy(1)) == "window 1 is not in use");
}

void TestAWindowCreatedAndDestroyedInOneTransactionLeavesNoTrace() {
  SceneTrees trees(1);
  Expect(Takes(trees, Create(1)));
  Expect(Takes(trees, Destroy(1)));
  const CommitResult result = trees.Commit();
  Expect(result.created.empty());
  Expect(result.destroyed.empty());
  Expect(result.changed.empty());
  Expect(trees.Committed(1) == nullptr);
}

void TestAWindowDestroyedAndCreatedAgainKeepsTheNewTree() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  (void)trees.Commit();
  Expect(Takes(trees, Destroy(1)));
  Expect(Takes(trees, Create(1, 200, 100, "again")));
  Expect(Takes(trees, Add(1, 9, 0, NodeKind::kText)));
  const CommitResult result = trees.Commit();
  Expect(result.destroyed == std::vector<std::uint32_t>{1});
  Expect(result.created.size() == 1);
  Expect(result.created.at(0).title == "again");
  Expect(result.created.at(0).width == 200);
  Expect(result.changed.empty());
  Expect(trees.Committed(1) != nullptr);
  // The old tree's node 5 is gone, the new one's 9 is there.
  Expect(trees.Committed(1)->tree.Width() == 200);
  Expect(!Has(trees, 1, 5));
  Expect(Has(trees, 1, 9));
}

void TestANodeNeedsAFreeIdAndABoxParentThatIsInUse() {
  SceneTrees trees = Shown();
  Expect(Says(trees, Add(1, 0, 0)) == "node 0 is in use");
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(Says(trees, Add(1, 5, 0)) == "node 5 is in use");
  Expect(Says(trees, Add(1, 6, 9)) == "node 9 is not in use");
  Expect(Takes(trees, Add(1, 7, 0, NodeKind::kText)));
  Expect(Says(trees, Add(1, 8, 7)) ==
         "parent is a text, field, surface or region, or a grid that holds its "
         "field");
  Expect(Takes(trees, Add(1, 8, 5)));
}

void TestAFailedMessageChangesNothing() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(!Takes(trees, Add(1, 6, 9)));
  Expect(!Takes(trees, Add(1, 5, 0)));
  const CommitResult result = trees.Commit();
  Expect(NodesChanged(result, 1) == 1);
  Expect(NodeCount(trees, 1) == 2);
}

void TestAWindowHolds4096NodesAndTheNodeBeyondItIsAProblem() {
  SceneTrees trees = Shown();
  // Node 0 and 4095 more make 4096.
  for (std::uint32_t node = 1; node < 4096; ++node) {
    Expect(Takes(trees, Add(1, node, 0)));
  }
  Expect(Says(trees, Add(1, 4096, 0)) == "more than 4096 nodes in a window");
  // A removal pending makes room.
  (void)trees.Commit();
  Expect(Takes(trees, Remove(1, 7)));
  Expect(Takes(trees, Add(1, 4096, 0)));
}

void TestATreeIs32DeepBelowItsRoot() {
  SceneTrees trees = Shown();
  std::uint32_t parent = 0;
  for (std::uint32_t node = 1; node <= 32; ++node) {
    Expect(Takes(trees, Add(1, node, parent)));
    parent = node;
  }
  Expect(Says(trees, Add(1, 33, 32)) == "node is deeper than 32");
  // A sibling at the deepest level is as deep, and another branch is free.
  Expect(Takes(trees, Add(1, 40, 31)));
  Expect(Takes(trees, Add(1, 41, 0)));
}

void TestAMessageBeyond4096PendingChangesIsAProblemUntilTheCommit() {
  SceneTrees trees = Shown();
  for (int i = 0; i < 4096; ++i) {
    Expect(Takes(trees, Box(1, 0, 0, 0, 1, 1)));
  }
  Expect(Says(trees, Box(1, 0, 0, 0, 1, 1)) ==
         "more than 4096 changes before a commit");
  (void)trees.Commit();
  Expect(Takes(trees, Box(1, 0, 0, 0, 1, 1)));
}

void TestAFailedMessageIsNotCountedAmongThePendingChanges() {
  SceneTrees trees = Shown();
  for (int i = 0; i < 100; ++i) {
    Expect(!Takes(trees, Add(1, 5, 9)));
  }
  for (int i = 0; i < 4096; ++i) {
    Expect(Takes(trees, Box(1, 0, 0, 0, 1, 1)));
  }
}

void TestASetNeedsANodeInUseOfItsKind() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kText)));
  Expect(Takes(trees, Add(1, 6, 0, NodeKind::kRegion)));
  Expect(Says(trees, Box(1, 4, 0, 0, 1, 1)) == "node 4 is not in use");
  Expect(Says(trees, Box(1, 5, 0, 0, 1, 1)) == "node 5 is of another kind");
  Expect(Says(trees, Text(1, 6, "x")) == "node 6 is of another kind");
  Expect(Says(trees, Text(1, 0, "x")) == "node 0 is of another kind");
  Expect(Says(trees, Region(1, 5)) == "node 5 is of another kind");
  Expect(Takes(trees, Text(1, 5, "x")));
  Expect(Takes(trees, Region(1, 6)));
}

void TestASetReplacesAllTheNodesProperties() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kText)));
  app::SetText first = Text(1, 5, "hello");
  first.item.x = 3;
  first.item.width = 50;
  first.item.role = "label";
  first.font = "font.body";
  first.align = app::TextAlign::kCentre;
  first.max_lines = 2;
  Expect(Takes(trees, first));
  Expect(Takes(trees, Text(1, 5, "second")));
  (void)trees.Commit();
  const auto text = PropsOf<TextProps>(trees, 1, 5);
  Expect(text.text == "second");
  Expect(Shown(trees, 1, 5).item.x == 0);
  Expect(Shown(trees, 1, 5).item.width == -1);
  Expect(Shown(trees, 1, 5).item.role.empty());
  Expect(text.font.empty());
  Expect(text.align == app::TextAlign::kStart);
  Expect(text.max_lines == 0);
}

void TestARootBoxKeepsTheContentBoxWhateverTheAppSets() {
  SceneTrees trees = Shown();
  app::SetBox root = Box(1, 0, 7, 8, 9, 10, true);
  root.container.fill = "window";
  Expect(Takes(trees, root));
  (void)trees.Commit();
  const auto shown = PropsOf<BoxProps>(trees, 1, 0);
  Expect(shown.container.fill == "window");
  Expect(shown.container.clip);
  // The window's size is the tree's, which the root's own width never moves.
  Expect(trees.Committed(1)->tree.Width() == 100);
  Expect(trees.Committed(1)->tree.Height() == 80);
}

void TestASurfaceNeedsItsStrideItsBytesAndItsPixels() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kSurface)));
  const SurfacePixels six = Pixels(6);
  Expect(Takes(trees, Surface(5, 3, 2, 12, 24), six));
  Expect(Takes(trees, Surface(5, 3, 2, 12 + 256, 12 + 256 + 12), six));
  Expect(Says(trees, Surface(5, 3, 2, 11, 24), six) ==
         "surface stride 11 is not a multiple of 4 from its width in bytes to "
         "256 more");
  Expect(Says(trees, Surface(5, 3, 2, 269, 300), six) ==
         "surface stride 269 is not a multiple of 4 from its width in bytes to "
         "256 more");
  // A stride in the range but not a multiple of 4 cannot be read in pixels.
  Expect(Says(trees, Surface(5, 3, 2, 14, 30), six) ==
         "surface stride 14 is not a multiple of 4 from its width in bytes to "
         "256 more");
  // The last row needs only its width, not a whole stride.
  Expect(Takes(trees, Surface(5, 3, 2, 16, 16 + 12), six));
  Expect(Says(trees, Surface(5, 3, 2, 16, 27), six) ==
         "surface pixels are fewer than its size says");
  Expect(Says(trees, Surface(5, 3, 2, 12, 24)) ==
         "surface pixels were not read");
  Expect(Says(trees, Surface(5, 3, 2, 12, 24), Pixels(5)) ==
         "surface pixels were not read");
  (void)trees.Commit();
  const auto surface = PropsOf<solibre::display::SurfaceProps>(trees, 1, 5);
  Expect(surface.pixel_width == 3);
  Expect(surface.pixel_height == 2);
  Expect(surface.pixels != nullptr);
}

void TestASurfaceOutsideOneByOneToTwoThousandAndFortyEightIsAProblem() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kSurface)));
  const SurfacePixels six = Pixels(6);
  const std::string wanted =
      "surface is not from 1 by 1 to 2048 by 2048 pixels";
  Expect(Says(trees, Surface(5, 0, 2, 12, 24), six) == wanted);
  Expect(Says(trees, Surface(5, 3, 0, 12, 24), six) == wanted);
  Expect(Says(trees, Surface(5, 2049, 1, 8196, 8196), six) == wanted);
  Expect(Says(trees, Surface(5, 3, 2049, 12, 12 * 2049), six) == wanted);
}

void TestASurfaceNeedsItsNodeToBeOneOfItsKind() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 7, 0)));
  const SurfacePixels six = Pixels(6);
  Expect(Says(trees, Surface(6, 3, 2, 12, 24), six) == "node 6 is not in use");
  Expect(Says(trees, Surface(7, 3, 2, 12, 24), six) ==
         "node 7 is of another kind");
}

// Covers: canvas-slider R26: a surface sent without pixels keeps the ones it
// holds, and is refused when it has none of that size.
void TestASurfaceSentWithoutPixelsKeepsThoseItHolds() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kSurface)));
  Expect(Says(trees, Surface(5, 3, 2, 12, 0)) ==
         "surface holds no pixels of this size to keep");
  const SurfacePixels six = Pixels(6);
  Expect(Takes(trees, Surface(5, 3, 2, 12, 24), six));
  (void)trees.Commit();
  Expect(Takes(trees, Surface(5, 3, 2, 12, 0)));
  Expect(trees.Commit().changed.empty());
  Expect(PropsOf<solibre::display::SurfaceProps>(trees, 1, 5).pixels == six);
  Expect(Says(trees, Surface(5, 2, 3, 12, 0)) ==
         "surface holds no pixels of this size to keep");
}

void TestARemovedNodeTakesItsSubtreeAndFreesTheIds() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(Takes(trees, Add(1, 6, 5)));
  Expect(Takes(trees, Add(1, 7, 6)));
  Expect(Takes(trees, Add(1, 8, 0)));
  (void)trees.Commit();
  Expect(Takes(trees, Remove(1, 5)));
  Expect(Says(trees, Remove(1, 6)) == "node 6 is not in use");
  Expect(Says(trees, Remove(1, 0)) == "node 0 is not in use");
  // The ids are free in the same transaction.
  Expect(Takes(trees, Add(1, 7, 0)));
  (void)trees.Commit();
  Expect(!Has(trees, 1, 5));
  Expect(!Has(trees, 1, 6));
  Expect(Has(trees, 1, 7));
  Expect(Shown(trees, 1, 7).parent == 0);
  Expect((Shown(trees, 1, 0).children == std::vector<std::uint32_t>{8, 7}));
}

void TestAnAddedNodeIsReportedAsStructure() {
  SceneTrees trees = WithABox();
  Expect(Takes(trees, Add(1, 6, 5, NodeKind::kText)));
  const CommitResult result = trees.Commit();
  // The window was shown already, so its nodes are reported; the root, whose
  // own drawing is the same, is not.
  Expect(result.created.empty());
  Expect(result.changed.size() == 1);
  Expect(NodesChanged(result, 1) == 2);
  Expect(NodeOf(result, 1, 5)->structure);
  Expect(NodeOf(result, 1, 6)->structure);
  Expect(NodeOf(result, 1, 0) == nullptr);
}

void TestAMovedOrResizedNodeIsReportedAsLayout() {
  SceneTrees trees = WithABox();
  (void)trees.Commit();
  Expect(Takes(trees, Box(1, 5, 12, 20, 50, 40)));
  const CommitResult moved = trees.Commit();
  const NodeChange *change = NodeOf(moved, 1, 5);
  Expect(change != nullptr && change->layout && !change->paint &&
         !change->structure);
  Expect(Takes(trees, Box(1, 5, 12, 20, 60, 40)));
  const CommitResult resized = trees.Commit();
  Expect(NodeOf(resized, 1, 5) != nullptr && NodeOf(resized, 1, 5)->layout);
}

void TestANodeSetToItsOwnValuesOrChangedOnlyInItsRoleIsNotReported() {
  SceneTrees trees = WithABox();
  (void)trees.Commit();
  Expect(Takes(trees, Box(1, 5, 10, 20, 50, 40)));
  app::SetBox relabelled = Box(1, 5, 10, 20, 50, 40);
  relabelled.item.role = "button";
  relabelled.item.label = "OK";
  Expect(Takes(trees, relabelled));
  Expect(trees.Commit().changed.empty());
}

void TestAChangedFillIsReportedAsPaintAlone() {
  SceneTrees trees = WithABox();
  (void)trees.Commit();
  app::SetBox filled = Box(1, 5, 10, 20, 50, 40);
  filled.container.fill = "accent";
  Expect(Takes(trees, filled));
  const CommitResult result = trees.Commit();
  Expect(NodesChanged(result, 1) == 1);
  const NodeChange *change = NodeOf(result, 1, 5);
  Expect(change->paint && !change->layout && !change->structure &&
         !change->text);
}

// Covers: controls-state-in-app-part-1 R15: a commit that only hides a box
// changes what is shown, so it is reported.
void TestABoxHiddenAloneIsReportedAsLayout() {
  SceneTrees trees = WithABox();
  (void)trees.Commit();
  app::SetBox hidden = Box(1, 5, 10, 20, 50, 40);
  hidden.hidden = true;
  Expect(Takes(trees, hidden));
  const CommitResult result = trees.Commit();
  Expect(NodesChanged(result, 1) == 1);
  const NodeChange *change = NodeOf(result, 1, 5);
  Expect(change != nullptr && change->layout);
}

void TestAChangedTextIsReportedAsText() {
  SceneTrees trees = WithABoxHoldingAText();
  Expect(Takes(trees, Text(1, 6, "changed")));
  const CommitResult result = trees.Commit();
  Expect(NodesChanged(result, 1) == 1);
  Expect(NodeOf(result, 1, 6)->text);
}

void TestARemovedNodeIsReportedWithEverythingBelowIt() {
  SceneTrees trees = WithABox();
  Expect(Takes(trees, Add(1, 6, 5)));
  Expect(Takes(trees, Box(1, 6, 1, 2, 3, 4)));
  (void)trees.Commit();
  Expect(Takes(trees, Remove(1, 5)));
  const CommitResult result = trees.Commit();
  Expect(NodeOf(result, 1, 5)->structure);
  Expect(NodeOf(result, 1, 6)->structure);
  // The root's children changed, but its drawing did not.
  Expect(NodeOf(result, 1, 0) == nullptr);
}

void TestANodeAddedAndRemovedInOneTransactionIsNotReported() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(Takes(trees, Remove(1, 5)));
  Expect(trees.Commit().changed.empty());
}

void TestARemovedAndAddedNodeOfAnotherKindIsReported() {
  SceneTrees trees = WithABox();
  (void)trees.Commit();
  Expect(Takes(trees, Remove(1, 5)));
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kText)));
  Expect(Takes(trees, Text(1, 5, "t")));
  const CommitResult result = trees.Commit();
  Expect(NodeOf(result, 1, 5) != nullptr);
  Expect(Shown(trees, 1, 5).kind == NodeKind::kText);
}

void TestAClipChangeReportsTheClipAndTheNodeBelowIt() {
  SceneTrees trees = WithABoxHoldingAText();
  Expect(Takes(trees, Box(1, 5, 10, 20, 50, 40, true)));
  const CommitResult result = trees.Commit();
  Expect(NodesChanged(result, 1) == 1);
  Expect(NodeOf(result, 1, 5)->reclips && NodeOf(result, 1, 5)->paint);
}

void TestAChangeBelowABoxLeavesItsParentAndSiblingsAlone() {
  SceneTrees trees = WithABoxHoldingAText();
  Expect(Takes(trees, Add(1, 7, 5, NodeKind::kRegion)));
  (void)trees.Commit();
  Expect(Takes(trees, Text(1, 6, "changed")));
  const CommitResult result = trees.Commit();
  Expect(NodesChanged(result, 1) == 1);
  Expect(NodeOf(result, 1, 6) != nullptr);
}

void TestASurfaceChangesWithItsPixelsAndNotWithTheSameOnes() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kSurface)));
  const SurfacePixels pixels = Pixels(4);
  Expect(Takes(trees, Surface(5, 2, 2, 8, 16), pixels));
  (void)trees.Commit();
  Expect(Takes(trees, Surface(5, 2, 2, 8, 16), pixels));
  Expect(trees.Commit().changed.empty());
  Expect(Takes(trees, Surface(5, 2, 2, 8, 16), Pixels(4)));
  Expect(NodesChanged(trees.Commit(), 1) == 1);
}

void TestEachCommitReportsTheWindowsItCreatedByAscendingId() {
  SceneTrees trees(1);
  for (const std::uint32_t id : {3U, 1U, 2U}) {
    Expect(Takes(trees, Create(id)));
  }
  const CommitResult created = trees.Commit();
  Expect(created.created.size() == 3);
  Expect(created.created.at(0).id == 1);
  Expect(created.created.at(1).id == 2);
  Expect(created.created.at(2).id == 3);
}

void TestEachCommitReportsOnlyTheWindowsItChangedByAscendingId() {
  SceneTrees trees(1);
  for (const std::uint32_t id : {3U, 1U, 2U}) {
    Expect(Takes(trees, Create(id)));
  }
  (void)trees.Commit();
  Expect(Takes(trees, Add(3, 5, 0)));
  Expect(Takes(trees, Add(1, 5, 0)));
  const CommitResult result = trees.Commit();
  Expect(result.changed.size() == 2);
  Expect(result.changed.at(0).id == 1);
  Expect(result.changed.at(1).id == 3);
  // Nothing pending: nothing changed.
  const CommitResult none = trees.Commit();
  Expect(none.changed.empty());
  Expect(none.created.empty());
  Expect(none.destroyed.empty());
}

void TestAMessageThatIsNoChangeOfASceneIsAProblem() {
  SceneTrees trees = Shown();
  Expect(Says(trees, app::Hello{.min_version = 1, .max_version = 1}) ==
         "not a change of a scene");
  Expect(Says(trees, app::Join{0}) == "not a change of a scene");
  Expect(Says(trees, app::Commit{}) == "not a change of a scene");
}

// Covers: text-editor R14: the messages of version 4 that the worker doesn't
// build as scene changes are protocol errors.
void TestTheMessagesOfATextAreaAreProblemsUntilTheWorkerTakesThem() {
  SceneTrees trees = Shown();
  Expect(Says(trees, app::OpenDocument{"/a"}) == "not a change of a scene");
}

// Covers: system-settings R4: `set-variant` is the session's, not a change
// of a scene.
void TestASetVariantIsNoChangeOfAScene() {
  SceneTrees trees = Shown();
  Expect(Says(trees, app::SetVariant{app::ThemeVariant::kDark}) ==
         "not a change of a scene");
}

// ----- Version 2: the kinds, the rules and the parsed values.

app::SetList List(std::uint32_t node, std::uint32_t rows) {
  app::SetList message;
  message.window = 1;
  message.node = node;
  message.rows = rows;
  message.row_height = 20;
  return message;
}

app::SetField Field(std::uint32_t node, std::string text,
                    std::uint16_t max_length = 100) {
  app::SetField message;
  message.window = 1;
  message.node = node;
  message.text = std::move(text);
  message.max_length = max_length;
  return message;
}

app::Animate Animation(std::uint32_t node, app::Property property,
                       std::string from, std::string to) {
  return app::Animate{.window = 1,
                      .node = node,
                      .property = property,
                      .from = std::move(from),
                      .to = std::move(to),
                      .duration = "10",
                      .easing = app::Easing::kLinear,
                      .repeat = 0,
                      .alternate = false};
}

// A window of a list, a scroll and a button, with room for children.
SceneTrees WithEveryContainer() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 1, 0, NodeKind::kButton)));
  Expect(Takes(trees, Add(1, 2, 0, NodeKind::kScroll)));
  Expect(Takes(trees, Add(1, 3, 0, NodeKind::kList)));
  Expect(Takes(trees, List(3, 10)));
  return trees;
}

void TestTheNewKindsHoldTheChildrenTheTreeRulesSay() {
  SceneTrees trees = WithEveryContainer();
  Expect(Says(trees, Add(1, 10, 1, NodeKind::kField)) ==
         "a control is under a button");
  Expect(Says(trees, Add(1, 10, 1, NodeKind::kList)) ==
         "a control is under a button");
  Expect(Takes(trees, Add(1, 10, 1, NodeKind::kText)));
  Expect(Takes(trees, Add(1, 11, 2, NodeKind::kBox)));
  Expect(Says(trees, Add(1, 12, 2, NodeKind::kBox)) ==
         "a scroll holds one child");
  Expect(Says(trees, Add(1, 12, 10, NodeKind::kBox)) ==
         "parent is a text, field, surface or region, or a grid that holds its "
         "field");
  Expect(Takes(trees, Add(1, 13, 0, NodeKind::kField)));
  Expect(Says(trees, Add(1, 14, 13)) ==
         "parent is a text, field, surface or region, or a grid that holds its "
         "field");
}

void TestAListsRowsAreBelowItsRowsAndEachHeldOnce() {
  SceneTrees trees = WithEveryContainer();
  Expect(Takes(trees, Add(1, 20, 3, NodeKind::kBox, 9)));
  Expect(Says(trees, Add(1, 21, 3, NodeKind::kBox, 10)) ==
         "row is not below the list's rows");
  Expect(Says(trees, Add(1, 21, 3, NodeKind::kBox, 9)) ==
         "row is held by another child");
  Expect(Takes(trees, Add(1, 21, 3, NodeKind::kBox, 0)));
  // The rows stay above the highest row a child holds.
  Expect(Says(trees, List(3, 9)) == "rows are not above every child's row");
  Expect(Takes(trees, List(3, 10)));
  Expect(Takes(trees, List(3, 1000000)));
  // A row elsewhere is no rule's.
  Expect(Takes(trees, Add(1, 22, 2, NodeKind::kBox, 4000)));
}

void TestBeforePlacesANodeAmongItsSiblings() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(Takes(trees, Add(1, 6, 0)));
  Expect(Takes(trees, Add(1, 7, 0, NodeKind::kBox, 0, 5)));
  Expect(Takes(trees, Add(1, 8, 0, NodeKind::kBox, 0, 6)));
  Expect(Takes(trees, Add(1, 9, 0, NodeKind::kBox, 0, 0)));
  (void)trees.Commit();
  Expect((Shown(trees, 1, 0).children ==
          std::vector<std::uint32_t>{7, 5, 8, 6, 9}));
  Expect(Says(trees, Add(1, 10, 0, NodeKind::kBox, 0, 77)) ==
         "before is not a child of the parent");
  Expect(Takes(trees, Add(1, 11, 5)));
  Expect(Says(trees, Add(1, 12, 5, NodeKind::kBox, 0, 7)) ==
         "before is not a child of the parent");
  Expect(Says(trees, Add(1, 12, 5, NodeKind::kBox, 0, 11)) == "ok");
}

void TestBeforeIsNeverSetUnderAList() {
  SceneTrees trees = WithEveryContainer();
  Expect(Takes(trees, Add(1, 20, 3, NodeKind::kBox, 1)));
  Expect(Says(trees, Add(1, 21, 3, NodeKind::kBox, 2, 20)) ==
         "before is set under a list");
}

void TestAMaximumBelowItsMinimumIsAProblemOnEverySet() {
  SceneTrees trees = WithEveryContainer();
  app::SetBox box = Box(1, 0, 0, 0, 1, 1);
  box.item.min_width = 50;
  box.item.max_width = 49;
  Expect(Says(trees, box) == "a maximum size is below its minimum");
  box.item.max_width = 50;
  Expect(Takes(trees, box));
  box.item.min_height = 9;
  box.item.max_height = 8;
  Expect(!Takes(trees, box));
  app::SetList list = List(3, 10);
  list.item.min_height = 5;
  list.item.max_height = 4;
  Expect(!Takes(trees, list));
  app::SetRegion region;
  region.window = 1;
  region.node = 0;
  Expect(!Takes(trees, region));  // node 0 is a box
}

// Covers: toolkit-showcase R4, R21
void TestABoxKeepsItsFocusStopAndReportSizeAndAStopOutsideItIsAProblem() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(Takes(trees, Add(1, 6, 5, NodeKind::kButton)));
  Expect(Takes(trees, Add(1, 7, 0, NodeKind::kButton)));
  app::SetBox box = Box(1, 5, 0, 0, 10, 10);
  box.focus_stop = 6;
  box.report_size = true;
  Expect(Takes(trees, box));
  (void)trees.Commit();
  const auto props = PropsOf<BoxProps>(trees, 1, 5);
  Expect(props.focus_stop == 6);
  Expect(props.report_size);
  box.focus_stop = 7;
  Expect(Says(trees, box) == "focus stop is not a node inside its box");
  box.focus_stop = -1;
  Expect(Takes(trees, box));
}

// Covers: canvas-slider R11, R17, R19
void TestABoxKeepsItsPointerAndFocusPropertiesAndAChangeOfOneShows() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  app::SetBox box = Box(1, 5, 0, 0, 10, 10);
  Expect(Takes(trees, box));
  (void)trees.Commit();
  const auto change = [&](const auto &set) {
    set(box);
    Expect(Takes(trees, box));
    const CommitResult result = trees.Commit();
    Expect(NodesChanged(result, 1) == 1);
  };
  change([](app::SetBox &b) { b.pointer_buttons = 5; });
  change([](app::SetBox &b) { b.keep_drags = app::KeepDrags::kEvery; });
  change([](app::SetBox &b) { b.focusable = true; });
  change([](app::SetBox &b) { b.takes_ring = true; });
  const auto props = PropsOf<BoxProps>(trees, 1, 5);
  Expect(props.pointer_buttons == 5);
  Expect(props.keep_drags == app::KeepDrags::kEvery);
  Expect(props.focusable);
  Expect(props.takes_ring);
}

// Covers: canvas-slider R20, R23
void TestAScrollKeepsItsAxesAndCenteringAndAChangeOfOneShows() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kScroll)));
  app::SetScroll scroll{.window = 1, .node = 5};
  Expect(Takes(trees, scroll));
  (void)trees.Commit();
  const auto change = [&](const auto &set) {
    set(scroll);
    Expect(Takes(trees, scroll));
    const CommitResult result = trees.Commit();
    Expect(NodesChanged(result, 1) == 1);
  };
  change([](app::SetScroll &s) { s.axes = app::ScrollAxes::kBoth; });
  change([](app::SetScroll &s) { s.keep_center = true; });
  const auto props = PropsOf<solibre::display::ScrollProps>(trees, 1, 5);
  Expect(props.axes == app::ScrollAxes::kBoth);
  Expect(props.keep_center);
}

// Covers: canvas-slider R11, R19
void TestABoxThatTakesPressesOrFocusIsNeverUnderAButton() {
  SceneTrees trees = WithEveryContainer();
  Expect(Takes(trees, Add(1, 10, 1)));
  Expect(Takes(trees, Add(1, 11, 10)));
  app::SetBox box = Box(1, 11, 0, 0, 10, 10);
  Expect(Takes(trees, box));
  box.pointer_buttons = 1;
  Expect(Says(trees, box) == "a control is under a button");
  box.pointer_buttons = 0;
  box.focusable = true;
  Expect(Says(trees, box) == "a control is under a button");
}

// Covers: canvas-slider R17
void TestAFocusRequestMayNameAFocusableBox() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  app::SetBox box = Box(1, 5, 0, 0, 10, 10);
  box.focusable = true;
  Expect(Takes(trees, box));
  Expect(Says(trees, app::FocusField{.window = 1, .node = 5}) == "ok");
}

void TestARoleIsAnAccessibilityRoleOrEmpty() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  app::SetBox box = Box(1, 5, 0, 0, 1, 1);
  box.item.role = "group";
  Expect(Takes(trees, box));
  box.item.role = "Checkbox";
  Expect(Says(trees, box) == "role is not an accessibility role");
  box.item.role.clear();
  Expect(Takes(trees, box));
}

void TestEveryStringValueIsParsedOnceAndABadOneIsAProblem() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  app::SetBox box = Box(1, 5, 0, 0, 1, 1);
  box.item.offset_x = "50%";
  box.item.offset_y = "-12.5";
  box.gap = "space.small";
  box.container.padding_top = "1000";
  box.container.padding_left = "3.5";
  Expect(Takes(trees, box));
  (void)trees.Commit();
  const Node &node = Shown(trees, 1, 5);
  Expect(node.item.offset_x.percent && node.item.offset_x.amount == 50);
  Expect(!node.item.offset_y.percent && node.item.offset_y.amount == -12.5);
  const auto props = PropsOf<BoxProps>(trees, 1, 5);
  Expect(props.flex.gap.name == "space.small");
  Expect(props.container.padding.top.number == 1000);
  Expect(props.container.padding.left.number == 3.5);
  // An empty value is the property's default, 0.
  (void)trees.Commit();
  Expect(Takes(trees, Box(1, 5, 0, 0, 1, 1)));
  (void)trees.Commit();
  Expect(Shown(trees, 1, 5).item.offset_x.amount == 0);
  Expect(PropsOf<BoxProps>(trees, 1, 5).flex.gap.number == 0);
  for (const char *bad : {"+3", "1e3", "8193", "101%", "x%", "nan", " 1"}) {
    app::SetBox broken = Box(1, 5, 0, 0, 1, 1);
    broken.item.offset_x = bad;
    Expect(!Takes(trees, broken));
  }
  for (const char *bad : {"1001", "-1", "1e1", "Bad", "a b"}) {
    app::SetBox broken = Box(1, 5, 0, 0, 1, 1);
    broken.gap = bad;
    Expect(!Takes(trees, broken));
    broken = Box(1, 5, 0, 0, 1, 1);
    broken.container.padding_right = bad;
    Expect(!Takes(trees, broken));
  }
}

void TestAFieldsTextIsAtMostItsMaxLength() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kField)));
  Expect(Takes(trees, Field(5, "abc", 3)));
  Expect(Says(trees, Field(5, "abcd", 3)) ==
         "field text is longer than its max-length");
  // Code points count, not bytes.
  Expect(Takes(trees, Field(5, "\xC3\xA9\xC3\xA9\xC3\xA9", 3)));
  (void)trees.Commit();
  Expect(PropsOf<FieldProps>(trees, 1, 5).text == "\xC3\xA9\xC3\xA9\xC3\xA9");
}

// Covers: file-tracking R39: a field's whole text with its caret and anchor is
// taken for a field when it is text with its carets on character boundaries
// and it fits the field's max length, and the field has them at the commit;
// any other is a protocol error and changes nothing.
void TestASetFieldTextIsCheckedAndAppliedAtTheCommit() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kField)));
  Expect(Takes(trees, Add(1, 6, 0, NodeKind::kBox)));
  Expect(Takes(trees, Field(5, "start")));
  (void)trees.Commit();
  Expect(PropsOf<FieldProps>(trees, 1, 5).text == "start");
  Expect(PropsOf<FieldProps>(trees, 1, 5).caret == 5);

  Expect(Takes(trees, app::SetFieldText{.window = 1,
                                        .node = 5,
                                        .text = "h\xC3\xA9llo",
                                        .caret = 6,
                                        .anchor = 1}));
  Expect(Says(trees, app::SetFieldText{.window = 1,
                                       .node = 5,
                                       .text = "h\xC3\xA9llo",
                                       .caret = 2,
                                       .anchor = 0}) ==
         "the caret is not in the field's text");
  Expect(Says(trees, app::SetFieldText{.window = 1,
                                       .node = 5,
                                       .text = "abc",
                                       .caret = 1,
                                       .anchor = 4}) ==
         "the caret is not in the field's text");
  Expect(Says(trees, app::SetFieldText{.window = 1,
                                       .node = 5,
                                       .text = "a\xFF",
                                       .caret = 0,
                                       .anchor = 0}) ==
         "a field's text is not text");
  Expect(
      !Says(trees,
            app::SetFieldText{
                .window = 1, .node = 6, .text = "abc", .caret = 0, .anchor = 0})
           .empty());
  Expect(
      !Says(trees,
            app::SetFieldText{
                .window = 1, .node = 9, .text = "abc", .caret = 0, .anchor = 0})
           .empty());
  (void)trees.Commit();
  const auto field = PropsOf<FieldProps>(trees, 1, 5);
  Expect(field.text == "h\xC3\xA9llo");
  Expect(field.caret == 6 && field.anchor == 1);
}

// Covers: file-tracking R39: a text longer than the field's max length is
// broken protocol, and a `set-field` that changes the text puts the caret at
// its end.
void TestASetFieldTextOverTheMaxLengthIsRefusedAndASetFieldMovesTheCaret() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kField)));
  app::SetField set = Field(5, "ab");
  set.max_length = 3;
  Expect(Takes(trees, set));
  Expect(
      !Says(
           trees,
           app::SetFieldText{
               .window = 1, .node = 5, .text = "abcd", .caret = 0, .anchor = 0})
           .empty());
  Expect(Takes(
      trees,
      app::SetFieldText{
          .window = 1, .node = 5, .text = "abc", .caret = 1, .anchor = 1}));
  (void)trees.Commit();
  Expect(PropsOf<FieldProps>(trees, 1, 5).caret == 1);
  set.text = "xy";
  Expect(Takes(trees, set));
  (void)trees.Commit();
  const auto field = PropsOf<FieldProps>(trees, 1, 5);
  Expect(field.text == "xy" && field.caret == 2 && field.anchor == 2);
}

// A shown window with the committed, empty field 5.
SceneTrees ShownWithACommittedField() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kField)));
  Expect(Takes(trees, Field(5, "")));
  (void)trees.Commit();
  return trees;
}

// Covers: files-app R42: a field's first focus is true until a set says
// otherwise.
void TestAFieldMayStayOutOfFirstFocus() {
  SceneTrees trees = ShownWithACommittedField();
  Expect(PropsOf<FieldProps>(trees, 1, 5).first_focus);
  app::SetField later = Field(5, "");
  later.first_focus = false;
  Expect(Takes(trees, later));
  (void)trees.Commit();
  Expect(!PropsOf<FieldProps>(trees, 1, 5).first_focus);
}

// Covers: files-app R39: a focus request names a field of the window, and
// a clear names the sender's window.
void TestAFocusRequestNamesAFieldAndAClearAWindowInUse() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kField)));
  Expect(Takes(trees, Add(1, 6, 0, NodeKind::kBox)));
  Expect(Takes(trees, app::FocusField{.window = 1, .node = 5}));
  Expect(Takes(trees, Add(1, 7, 0, NodeKind::kButton)));
  Expect(Takes(trees, Add(1, 8, 0, NodeKind::kSwitch)));
  Expect(Takes(
      trees, app::FocusField{.window = 1, .node = 7}));  // toolkit-showcase R4
  Expect(Takes(trees, app::FocusField{.window = 1, .node = 8}));
  Expect(Says(trees, app::FocusField{.window = 1, .node = 6}) ==
         "node 6 is of another kind");
  Expect(Says(trees, app::FocusField{.window = 1, .node = 9}) ==
         "node 9 is not in use");
  Expect(Says(trees, app::FocusField{.window = 2, .node = 5}) ==
         "window 2 is not in use");
  Expect(Takes(trees, app::ClearFocus{1}));
  Expect(Says(trees, app::ClearFocus{2}) == "window 2 is not in use");
}

// Covers: files-app R39: a scroll names a list of the window.
void TestAScrollNamesAListOfTheWindow() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 3, 0, NodeKind::kList)));
  Expect(Takes(trees, Add(1, 4, 0, NodeKind::kScroll)));
  Expect(Takes(trees, app::ScrollToRow{.window = 1, .node = 3, .row = 5}));
  Expect(Says(trees, app::ScrollToRow{.window = 1, .node = 4, .row = 5}) ==
         "node 4 is of another kind");
  Expect(Says(trees, app::ScrollToRow{.window = 1, .node = 9, .row = 5}) ==
         "node 9 is not in use");
  Expect(Says(trees, app::ScrollToRow{.window = 2, .node = 3, .row = 5}) ==
         "window 2 is not in use");
}

// Covers: files-app R39: of a window's focus requests in a commit the last
// wins, whichever message it is, and a commit with none reports none.
void TestTheLastFocusRequestOfACommitWins() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kField)));
  Expect(Takes(trees, Add(1, 6, 0, NodeKind::kField)));
  Expect(Takes(trees, app::FocusField{.window = 1, .node = 5}));
  Expect(Takes(trees, app::FocusField{.window = 1, .node = 6}));
  CommitResult result = trees.Commit();
  Expect(result.focus.size() == 1);
  Expect(result.focus[0].window == 1 && result.focus[0].node == 6U);
  Expect(Takes(trees, app::FocusField{.window = 1, .node = 5}));
  Expect(Takes(trees, app::ClearFocus{1}));
  result = trees.Commit();
  Expect(result.focus.size() == 1);
  Expect(result.focus[0].window == 1 && !result.focus[0].node.has_value());
  Expect(Takes(trees, app::ClearFocus{1}));
  Expect(Takes(trees, app::FocusField{.window = 1, .node = 5}));
  result = trees.Commit();
  Expect(result.focus.size() == 1 && result.focus[0].node == 5U);
  Expect(trees.Commit().focus.empty());
}

// Covers: files-app R39: the last scroll of each list in a commit is
// reported, and a window made in the commit reports its requests too.
void TestTheLastScrollOfEachListIsReported() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 3, 0, NodeKind::kList)));
  Expect(Takes(trees, Add(1, 4, 0, NodeKind::kList)));
  Expect(Takes(trees, app::ScrollToRow{.window = 1, .node = 3, .row = 5}));
  Expect(Takes(trees, app::ScrollToRow{.window = 1, .node = 4, .row = 2}));
  Expect(Takes(trees, app::ScrollToRow{.window = 1, .node = 3, .row = 7}));
  const CommitResult result = trees.Commit();
  Expect(result.scrolls.size() == 2);
  const auto has = [&](const ScrollRequest &want) {
    return std::ranges::find(result.scrolls, want) != result.scrolls.end();
  };
  Expect(has({.window = 1, .node = 3, .row = 7, .target = std::nullopt}) &&
         has({.window = 1, .node = 4, .row = 2, .target = std::nullopt}));
  Expect(trees.Commit().scrolls.empty());

  Expect(Takes(trees, Create(2)));
  Expect(Takes(trees, Add(2, 5, 0, NodeKind::kField)));
  Expect(Takes(trees, app::FocusField{.window = 2, .node = 5}));
  const CommitResult fresh = trees.Commit();
  Expect(fresh.focus.size() == 1 &&
         fresh.focus[0] == FocusRequest{.window = 2, .node = 5});
}

// Window 1, shown, with a scroll 3 holding a box 4 holding a text 5, and a
// text 6 outside it, committed.
SceneTrees WithAScrollHoldingAText() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 3, 0, NodeKind::kScroll)));
  Expect(Takes(trees, Add(1, 4, 3)));
  Expect(Takes(trees, Add(1, 5, 4, NodeKind::kText)));
  Expect(Takes(trees, Add(1, 6, 0, NodeKind::kText)));
  (void)trees.Commit();
  return trees;
}

// Covers: toolkit-showcase R12: a `scroll-to` names a scroll and a node
// inside it, and refuses any other.
void TestAScrollToNamesAScrollAndANodeInsideIt() {
  SceneTrees trees = WithAScrollHoldingAText();
  Expect(Takes(trees, app::ScrollTo{.window = 1, .node = 3, .target = 5}));
  Expect(Takes(trees, app::ScrollTo{.window = 1, .node = 3, .target = 4}));
  Expect(!Takes(trees, app::ScrollTo{.window = 1, .node = 4, .target = 5}));
  Expect(!Takes(trees, app::ScrollTo{.window = 1, .node = 3, .target = 6}));
  Expect(!Takes(trees, app::ScrollTo{.window = 1, .node = 3, .target = 3}));
  Expect(!Takes(trees, app::ScrollTo{.window = 1, .node = 3, .target = 9}));
  Expect(!Takes(trees, app::ScrollTo{.window = 1, .node = 9, .target = 5}));
  Expect(!Takes(trees, app::ScrollTo{.window = 2, .node = 3, .target = 5}));
}

// Covers: toolkit-showcase R12: the last `scroll-to` of each scroll in a
// commit is reported with its target, and the next commit reports none.
void TestTheLastScrollToOfEachScrollIsReportedWithItsTarget() {
  SceneTrees trees = WithAScrollHoldingAText();
  Expect(Takes(trees, app::ScrollTo{.window = 1, .node = 3, .target = 4}));
  Expect(Takes(trees, app::ScrollTo{.window = 1, .node = 3, .target = 5}));
  const CommitResult result = trees.Commit();
  Expect(result.scrolls.size() == 1);
  Expect(result.scrolls.at(0).node == 3U);
  Expect(result.scrolls.at(0).target == std::optional<std::uint32_t>(5U));
  Expect(trees.Commit().scrolls.empty());
}

// Covers: files-app R39: dropping the pending changes drops the requests.
void TestDroppingThePendingChangesDropsTheRequests() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 3, 0, NodeKind::kList)));
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kField)));
  (void)trees.Commit();
  Expect(Takes(trees, app::FocusField{.window = 1, .node = 5}));
  Expect(Takes(trees, app::ScrollToRow{.window = 1, .node = 3, .row = 1}));
  trees.DropPending();
  const CommitResult result = trees.Commit();
  Expect(result.focus.empty() && result.scrolls.empty());
}

// ----- Own enabled setting and the box flags (toolkit-polish).

// A window with one box, node 5, committed.
SceneTrees WithABoxFive() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(Takes(trees, Box(1, 5, 0, 0, 10, 10)));
  (void)trees.Commit();
  return trees;
}

// Covers: toolkit-polish R1: a node is enabled until its own setting says
// otherwise, and the setting is one the wire carries on the item.
void TestANodeIsEnabledUntilItsOwnSettingSaysOtherwise() {
  SceneTrees trees = WithABoxFive();
  Expect(OwnEnabled(Shown(trees, 1, 5)));
  app::SetBox off = Box(1, 5, 0, 0, 10, 10);
  off.item.enabled = false;
  Expect(Takes(trees, off));
  (void)trees.Commit();
  Expect(!OwnEnabled(Shown(trees, 1, 5)));
}

// Covers: toolkit-polish R2, R5: a node is enabled in its window when it and
// every ancestor are, however deep the disabled one is.
void TestANodeIsEnabledInItsWindowOnlyWhenEveryAncestorIs() {
  SceneTrees trees = Shown();
  for (const std::uint32_t node : {5U, 6U, 7U}) {
    Expect(Takes(trees, Add(1, node, node == 5U ? 0 : node - 1)));
  }
  app::SetBox middle = Box(1, 6, 0, 0, 10, 10);
  middle.item.enabled = false;
  Expect(Takes(trees, middle));
  (void)trees.Commit();
  const auto &tree = trees.Committed(1)->tree;
  Expect(IsEnabledIn(tree, 5));
  Expect(!IsEnabledIn(tree, 6));
  Expect(!IsEnabledIn(tree, 7));
  Expect(OwnEnabled(Shown(trees, 1, 7)));
  Expect(!IsEnabledIn(tree, 99));
}

// Covers: toolkit-polish R53: a container's corners and edges are bits of
// the wire, all four until set, each its own.
void TestAContainersCornersAndEdgesDecodeFromTheirBits() {
  SceneTrees trees = WithABoxFive();
  const auto all = PropsOf<BoxProps>(trees, 1, 5);
  Expect(all.container.radius_corners == BoxCorners{});
  Expect(all.container.border_edges == BoxEdges{});
  app::SetBox set = Box(1, 5, 0, 0, 10, 10);
  set.container.radius_corners = 0b1010;
  set.container.border_edges = 0b0101;
  Expect(Takes(trees, set));
  (void)trees.Commit();
  const auto some = PropsOf<BoxProps>(trees, 1, 5);
  Expect(some.container.radius_corners == BoxCorners(false, true, false, true));
  Expect(some.container.border_edges == BoxEdges(true, false, true, false));
}

// Covers: toolkit-polish R15: a text keeps the node of the control it
// labels, or none.
void TestATextKeepsTheControlItLabels() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kText)));
  Expect(Takes(trees, Text(1, 5, "Name")));
  (void)trees.Commit();
  Expect(PropsOf<TextProps>(trees, 1, 5).label_for == -1);
  app::SetText labelled = Text(1, 5, "Name");
  labelled.label_for = 9;
  Expect(Takes(trees, labelled));
  (void)trees.Commit();
  Expect(PropsOf<TextProps>(trees, 1, 5).label_for == 9);
}

// ----- Switches (system-settings R13).

app::SetSwitch Switch(std::uint32_t node, bool on, std::uint32_t seen,
                      bool enabled = true) {
  app::SetSwitch message;
  message.window = 1;
  message.node = node;
  message.on = on;
  message.item.enabled = enabled;
  message.seen = seen;
  return message;
}

// Window 1, shown, with a switch 5 that is off and enabled, committed.
SceneTrees WithASwitch() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kSwitch)));
  Expect(Takes(trees, Switch(5, false, 0)));
  (void)trees.Commit();
  return trees;
}

// Covers: system-settings R13, Scene nodes
void TestASwitchKeepsItsOnAndEnabledFromTheCommit() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kSwitch)));
  Expect(Takes(trees, Switch(5, true, 0)));
  Expect(!PropsOf<SwitchProps>(trees, 1, 5).on);
  (void)trees.Commit();
  const auto props = PropsOf<SwitchProps>(trees, 1, 5);
  Expect(props.on && OwnEnabled(Shown(trees, 1, 5)) && props.serial == 0);
  Expect(Shown(trees, 1, 5).kind == NodeKind::kSwitch);
}

// Covers: system-settings R13: a switch's parent rules are a field's.
void TestASwitchFollowsTheTreeRulesOfAField() {
  SceneTrees trees = WithEveryContainer();
  Expect(Says(trees, Add(1, 10, 1, NodeKind::kSwitch)) ==
         "a control is under a button");
  Expect(Takes(trees, Add(1, 11, 2, NodeKind::kSwitch)));
  Expect(Takes(trees, Add(1, 12, 0, NodeKind::kSwitch)));
  Expect(Says(trees, Add(1, 13, 12)) ==
         "parent is a text, field, surface or region, or a grid that holds its "
         "field");
}

// Covers: system-settings R13
void TestASetSwitchNeedsANodeOfItsKind() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(!Takes(trees, Switch(5, true, 0)));
  Expect(!Takes(trees, Switch(9, true, 0)));
}

// Covers: system-settings R13: a seen equal to the latest serial sets `on`,
// an older one ignores it and applies the rest, a newer one is a problem.
void TestAFlipsSerialDecidesWhetherASetSwitchSetsOn() {
  SceneTrees trees = WithASwitch();
  Expect(trees.Flip(1, 5) == 1U);
  Expect(trees.Flip(1, 5) == 2U);
  Expect(!PropsOf<SwitchProps>(trees, 1, 5).on);
  // An older seen keeps `on` and applies the other properties.
  Expect(Takes(trees, Switch(5, true, 1, false)));
  (void)trees.Commit();
  auto props = PropsOf<SwitchProps>(trees, 1, 5);
  Expect(!props.on && !OwnEnabled(Shown(trees, 1, 5)) && props.serial == 2);
  Expect(Says(trees, Switch(5, true, 3)) ==
         "seen is newer than the switch's latest flip");
  Expect(Takes(trees, Switch(5, true, 2)));
  (void)trees.Commit();
  props = PropsOf<SwitchProps>(trees, 1, 5);
  Expect(props.on && props.serial == 2);
}

// Covers: system-settings R13: a switch that has had no flip has seen 0.
void TestASwitchWithNoFlipTakesASeenOfZeroAndNoOther() {
  SceneTrees trees = WithASwitch();
  Expect(Says(trees, Switch(5, true, 1)) ==
         "seen is newer than the switch's latest flip");
  Expect(Takes(trees, Switch(5, true, 0)));
}

// Covers: system-settings R12, R13: a flip is numbered from 1 and changes
// both copies, so a commit never loses it.
void TestAFlipTakesTheNextSerialAndSurvivesACommit() {
  SceneTrees trees = WithASwitch();
  Expect(Takes(trees, Add(1, 6, 0)));
  Expect(trees.Flip(1, 5) == 1U);
  Expect(PropsOf<SwitchProps>(trees, 1, 5).on);
  (void)trees.Commit();
  Expect(PropsOf<SwitchProps>(trees, 1, 5).on);
  Expect(trees.Flip(1, 5) == 2U);
  Expect(!PropsOf<SwitchProps>(trees, 1, 5).on);
  (void)trees.Commit();
  Expect(!PropsOf<SwitchProps>(trees, 1, 5).on);
  Expect(trees.Flip(1, 6) == std::nullopt);
  Expect(trees.Flip(1, 9) == std::nullopt);
  Expect(trees.Flip(2, 5) == std::nullopt);
}

// Covers: system-settings R12: a flip is in the pending copy too, so the
// app's next set of other properties never undoes it.
void TestAFlipIsInThePendingCopyToo() {
  SceneTrees trees = WithASwitch();
  Expect(Takes(trees, Switch(5, false, 0, false)));
  Expect(trees.Flip(1, 5) == 1U);
  const CommitResult result = trees.Commit();
  Expect(PropsOf<SwitchProps>(trees, 1, 5).on);
  Expect(NodeOf(result, 1, 5) != nullptr);
  Expect(!OwnEnabled(Shown(trees, 1, 5)));
  Expect(trees.Commit().changed.empty());
  Expect(PropsOf<SwitchProps>(trees, 1, 5).on);
}

// Covers: system-settings R11: a changed `on` or `enabled` is a change of
// paint alone.
void TestAChangedSwitchIsReportedAsPaintAlone() {
  SceneTrees trees = WithASwitch();
  Expect(Takes(trees, Switch(5, false, 0)));
  Expect(trees.Commit().changed.empty());
  Expect(Takes(trees, Switch(5, true, 0)));
  const CommitResult turned = trees.Commit();
  const NodeChange *change = NodeOf(turned, 1, 5);
  Expect(change != nullptr && change->paint && !change->layout &&
         !change->text);
  Expect(Takes(trees, Switch(5, true, 0, false)));
  const CommitResult disabled = trees.Commit();
  const NodeChange *off = NodeOf(disabled, 1, 5);
  Expect(off != nullptr && off->paint);
}

// Covers: system-settings R13: a switch takes the common rules.
void TestASwitchTakesTheCommonRules() {
  SceneTrees trees = WithASwitch();
  app::SetSwitch broken = Switch(5, false, 0);
  broken.item.role = "no such role";
  Expect(!Takes(trees, broken));
  broken = Switch(5, false, 0);
  broken.item.min_width = 10;
  broken.item.max_width = 5;
  Expect(!Takes(trees, broken));
}

// ----- Choices (toolkit-showcase R22, R23).

using solibre::display::ChoiceChange;
using solibre::display::ChoiceProps;
using solibre::display::protocol::app::ChoiceShape;
using solibre::display::protocol::app::ChoiceState;

app::SetChoice Choice(std::uint32_t node, ChoiceShape shape, ChoiceState state,
                      std::uint32_t seen = 0, bool enabled = true) {
  app::SetChoice message;
  message.window = 1;
  message.node = node;
  message.shape = shape;
  message.state = state;
  message.item.enabled = enabled;
  message.seen = seen;
  return message;
}

// Covers: toolkit-showcase R22, R23: a choice keeps its shape, state and
// enabled from the commit.
void TestAChoiceKeepsItsShapeStateAndEnabledFromTheCommit() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kChoice)));
  Expect(Takes(trees, Choice(5, ChoiceShape::kRadio, ChoiceState::kOn, 0)));
  Expect(PropsOf<ChoiceProps>(trees, 1, 5).state == ChoiceState::kOff);
  (void)trees.Commit();
  const auto props = PropsOf<ChoiceProps>(trees, 1, 5);
  Expect(props.shape == ChoiceShape::kRadio);
  Expect(props.state == ChoiceState::kOn);
  Expect(OwnEnabled(Shown(trees, 1, 5)));
  Expect(Shown(trees, 1, 5).kind == NodeKind::kChoice);
}

// Window 1, shown, with a checkbox 5 in the given state, committed.
SceneTrees WithACheckbox(ChoiceState state) {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kChoice)));
  Expect(Takes(trees, Choice(5, ChoiceShape::kBox, state)));
  (void)trees.Commit();
  return trees;
}

// Covers: toolkit-showcase R22: a checkbox goes off to on, on to off and
// mixed to on, each with the next serial from 1, and the commit keeps it.
void TestACheckboxFlipsOffOnAndMixedToOn() {
  SceneTrees trees = WithACheckbox(ChoiceState::kOff);
  Expect(trees.Choose(1, 5) ==
         (ChoiceChange{.serial = 1, .state = ChoiceState::kOn}));
  Expect(trees.Choose(1, 5) ==
         (ChoiceChange{.serial = 2, .state = ChoiceState::kOff}));
  Expect(PropsOf<ChoiceProps>(trees, 1, 5).state == ChoiceState::kOff);
  (void)trees.Commit();
  Expect(PropsOf<ChoiceProps>(trees, 1, 5).serial == 2U);
  SceneTrees mixed = WithACheckbox(ChoiceState::kMixed);
  Expect(mixed.Choose(1, 5) ==
         (ChoiceChange{.serial = 1, .state = ChoiceState::kOn}));
}

// Covers: toolkit-showcase R22: only an enabled choice that is shown changes.
void TestOnlyAnEnabledShownChoiceChanges() {
  SceneTrees trees = WithACheckbox(ChoiceState::kOff);
  Expect(
      Takes(trees, Choice(5, ChoiceShape::kBox, ChoiceState::kOff, 0, false)));
  (void)trees.Commit();
  Expect(trees.Choose(1, 5) == std::nullopt);
  Expect(trees.Choose(1, 9) == std::nullopt);
  Expect(trees.Choose(2, 5) == std::nullopt);
}

// Covers: toolkit-showcase R22: a change is in the pending copy too, so the
// app's next set of other properties never undoes it.
void TestAChoiceChangeIsInThePendingCopyToo() {
  SceneTrees trees = WithACheckbox(ChoiceState::kOff);
  Expect(
      Takes(trees, Choice(5, ChoiceShape::kBox, ChoiceState::kOff, 0, false)));
  Expect(trees.Choose(1, 5) ==
         (ChoiceChange{.serial = 1, .state = ChoiceState::kOn}));
  const CommitResult result = trees.Commit();
  Expect(PropsOf<ChoiceProps>(trees, 1, 5).state == ChoiceState::kOn);
  Expect(!OwnEnabled(Shown(trees, 1, 5)));
  Expect(NodeOf(result, 1, 5) != nullptr);
}

// Covers: toolkit-showcase R22, R23: a set whose `seen` is the latest serial
// sets the state, an older one keeps the worker's, a newer one is refused.
void TestASeenOlderThanTheLatestChangeKeepsTheWorkersState() {
  SceneTrees trees = WithACheckbox(ChoiceState::kOff);
  Expect(trees.Choose(1, 5).has_value());
  Expect(Takes(trees, Choice(5, ChoiceShape::kBox, ChoiceState::kOff, 0)));
  (void)trees.Commit();
  Expect(PropsOf<ChoiceProps>(trees, 1, 5).state == ChoiceState::kOn);
  Expect(Takes(trees, Choice(5, ChoiceShape::kBox, ChoiceState::kOff, 1)));
  (void)trees.Commit();
  Expect(PropsOf<ChoiceProps>(trees, 1, 5).state == ChoiceState::kOff);
  Expect(!Takes(trees, Choice(5, ChoiceShape::kBox, ChoiceState::kOn, 2)));
}

// Window 1, shown, with a box 4 holding radio options 5 (on), 6 and 7 (off),
// and a checkbox 8, committed.
SceneTrees WithARadioGroup() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 4, 0)));
  for (std::uint32_t node = 5; node <= 8; ++node) {
    Expect(Takes(trees, Add(1, node, 4, NodeKind::kChoice)));
    const bool box = node == 8;
    Expect(
        Takes(trees, Choice(node, box ? ChoiceShape::kBox : ChoiceShape::kRadio,
                            node == 5 ? ChoiceState::kOn : ChoiceState::kOff)));
  }
  (void)trees.Commit();
  return trees;
}

// Covers: toolkit-showcase R23: choosing a radio option turns its siblings
// off, the group sharing one serial, and a checkbox beside them is not in it.
void TestChoosingARadioOptionTurnsItsGroupOff() {
  SceneTrees trees = WithARadioGroup();
  Expect(trees.Choose(1, 8) ==
         (ChoiceChange{.serial = 1, .state = ChoiceState::kOn}));
  Expect(trees.Choose(1, 6) ==
         (ChoiceChange{.serial = 1, .state = ChoiceState::kOn}));
  Expect(PropsOf<ChoiceProps>(trees, 1, 5).state == ChoiceState::kOff);
  Expect(PropsOf<ChoiceProps>(trees, 1, 5).serial == 1U);
  Expect(PropsOf<ChoiceProps>(trees, 1, 6).state == ChoiceState::kOn);
  Expect(PropsOf<ChoiceProps>(trees, 1, 7).serial == 1U);
  Expect(PropsOf<ChoiceProps>(trees, 1, 8).state == ChoiceState::kOn);
  Expect(trees.Choose(1, 7) ==
         (ChoiceChange{.serial = 2, .state = ChoiceState::kOn}));
  Expect(PropsOf<ChoiceProps>(trees, 1, 6).serial == 2U);
  Expect(PropsOf<ChoiceProps>(trees, 1, 8).serial == 1U);
}

// Covers: toolkit-showcase R23: a radio option that is on stays on, with no
// change to report.
void TestAnOptionThatIsOnAlreadyChangesNothing() {
  SceneTrees trees = WithARadioGroup();
  Expect(trees.Choose(1, 5) == std::nullopt);
  Expect(PropsOf<ChoiceProps>(trees, 1, 5).serial == 0U);
}

// Covers: toolkit-polish R2: a choice in a disabled box does not change, and
// changes again when the box is enabled.
void TestAChoiceInADisabledBoxChangesNothing() {
  SceneTrees trees = WithARadioGroup();
  app::SetBox group = Box(1, 4, 0, 0, 10, 10);
  group.item.enabled = false;
  Expect(Takes(trees, group));
  (void)trees.Commit();
  Expect(trees.Choose(1, 6) == std::nullopt);
  Expect(trees.Choose(1, 8) == std::nullopt);
  group.item.enabled = true;
  Expect(Takes(trees, group));
  (void)trees.Commit();
  Expect(trees.Choose(1, 6).has_value());
}

// Covers: toolkit-showcase R23: the group is in the pending copy too.
void TestTheGroupsChangeIsInThePendingCopyToo() {
  SceneTrees trees = WithARadioGroup();
  Expect(Takes(trees,
               Choice(7, ChoiceShape::kRadio, ChoiceState::kOff, 0, false)));
  Expect(trees.Choose(1, 6).has_value());
  (void)trees.Commit();
  Expect(PropsOf<ChoiceProps>(trees, 1, 6).state == ChoiceState::kOn);
  Expect(PropsOf<ChoiceProps>(trees, 1, 5).state == ChoiceState::kOff);
}

// Covers: toolkit-showcase R23: a radio option is never mixed.
void TestARadioOptionIsNeverMixed() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kChoice)));
  Expect(!Takes(trees, Choice(5, ChoiceShape::kRadio, ChoiceState::kMixed)));
  Expect(Takes(trees, Choice(5, ChoiceShape::kBox, ChoiceState::kMixed)));
}

// ----- Dividers (toolkit-showcase R9).

using solibre::display::DividerChange;
using solibre::display::DividerProps;

app::SetDivider Divider(std::uint32_t node, std::uint32_t pane, int width = 200,
                        int minimum = 160, int maximum = 320,
                        std::uint32_t seen = 0, bool enabled = true) {
  app::SetDivider message;
  message.window = 1;
  message.node = node;
  message.pane = pane;
  message.width = width;
  message.min = minimum;
  message.max = maximum;
  message.item.enabled = enabled;
  message.seen = seen;
  return message;
}

// Window 1, shown, with a row 4 holding a box 5 (the pane), a divider 6 whose
// pane is 5 and a box 7, committed.
SceneTrees WithADivider() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 4, 0)));
  Expect(Takes(trees, Add(1, 5, 4)));
  Expect(Takes(trees, Add(1, 6, 4, NodeKind::kDivider)));
  Expect(Takes(trees, Add(1, 7, 4)));
  Expect(Takes(trees, Divider(6, 5)));
  (void)trees.Commit();
  return trees;
}

// Covers: toolkit-showcase R9: a divider keeps its pane, width, range and
// enabled from the commit.
void TestADividerKeepsItsPropertiesFromTheCommit() {
  const SceneTrees trees = WithADivider();
  const auto props = PropsOf<DividerProps>(trees, 1, 6);
  Expect(props.pane == 5U);
  Expect(props.width == 200);
  Expect(props.min == 160 && props.max == 320);
  Expect(OwnEnabled(Shown(trees, 1, 6)));
  Expect(props.serial == 0U);
  Expect(Shown(trees, 1, 6).kind == NodeKind::kDivider);
}

// Covers: toolkit-showcase R9: a divider's pane is a sibling box, and its
// minimum is not above its maximum.
void TestADividerNeedsASiblingBoxPaneAndARange() {
  SceneTrees trees = WithADivider();
  Expect(!Takes(trees, Divider(6, 0)));
  Expect(!Takes(trees, Divider(6, 99)));
  Expect(!Takes(trees, Divider(6, 6)));
  Expect(!Takes(trees, Divider(6, 4)));
  Expect(Takes(trees, Add(1, 8, 0)));
  Expect(!Takes(trees, Divider(6, 8)));
  Expect(Takes(trees, Add(1, 9, 4, NodeKind::kText)));
  Expect(!Takes(trees, Divider(6, 9)));
  Expect(!Takes(trees, Divider(6, 5, 200, 320, 160)));
  Expect(Takes(trees, Divider(6, 5, 200, 160, 160)));
}

// Covers: toolkit-showcase R9: the worker's divide sets the width in both
// copies with the next serial from 1.
void TestDivideSetsTheWidthInBothCopiesWithTheNextSerial() {
  SceneTrees trees = WithADivider();
  Expect(Takes(trees, Divider(6, 5, 200, 160, 320, 0, false)));
  Expect(trees.Divide(1, 6, 250) == (DividerChange{.serial = 1, .width = 250}));
  Expect(trees.Divide(1, 6, 180) == (DividerChange{.serial = 2, .width = 180}));
  Expect(PropsOf<DividerProps>(trees, 1, 6).width == 180);
  const CommitResult result = trees.Commit();
  Expect(PropsOf<DividerProps>(trees, 1, 6).width == 180);
  Expect(PropsOf<DividerProps>(trees, 1, 6).serial == 2U);
  Expect(!OwnEnabled(Shown(trees, 1, 6)));
  Expect(NodeOf(result, 1, 6) != nullptr);
}

// Covers: toolkit-showcase R9: only an enabled divider that is shown divides,
// and its width is kept within its range.
void TestOnlyAnEnabledShownDividerDividesWithinItsRange() {
  SceneTrees trees = WithADivider();
  Expect(trees.Divide(1, 5, 200) == std::nullopt);
  Expect(trees.Divide(1, 99, 200) == std::nullopt);
  Expect(trees.Divide(2, 6, 200) == std::nullopt);
  Expect(trees.Divide(1, 6, 1000) ==
         (DividerChange{.serial = 1, .width = 320}));
  Expect(trees.Divide(1, 6, 0) == (DividerChange{.serial = 2, .width = 160}));
  Expect(Takes(trees, Divider(6, 5, 200, 160, 320, 2, false)));
  (void)trees.Commit();
  Expect(trees.Divide(1, 6, 200) == std::nullopt);
}

// Covers: toolkit-polish R2: a divider in a disabled box does not divide,
// and divides again when the box is enabled.
void TestADividerInADisabledBoxDoesNotDivide() {
  SceneTrees trees = WithADivider();
  app::SetBox row = Box(1, 4, 0, 0, 10, 10);
  row.item.enabled = false;
  Expect(Takes(trees, row));
  (void)trees.Commit();
  Expect(trees.Divide(1, 6, 250) == std::nullopt);
  row.item.enabled = true;
  Expect(Takes(trees, row));
  (void)trees.Commit();
  Expect(trees.Divide(1, 6, 250).has_value());
}

// Covers: toolkit-showcase R9: a set whose `seen` is below the divider's
// serial keeps the worker's width, one that has seen it sets the width, and
// a newer one is refused.
void TestASeenOlderThanTheLatestDivideKeepsTheWorkersWidth() {
  SceneTrees trees = WithADivider();
  Expect(trees.Divide(1, 6, 250).has_value());
  Expect(Takes(trees, Divider(6, 5, 180, 160, 320, 0)));
  (void)trees.Commit();
  Expect(PropsOf<DividerProps>(trees, 1, 6).width == 250);
  Expect(Takes(trees, Divider(6, 5, 180, 160, 320, 1)));
  (void)trees.Commit();
  Expect(PropsOf<DividerProps>(trees, 1, 6).width == 180);
  Expect(!Takes(trees, Divider(6, 5, 180, 160, 320, 2)));
}

// ----- Tooltips (toolkit-showcase R47).

// Covers: toolkit-showcase R47: any kind of node keeps a tooltip and its
// `beside` from the commit, and none has one before.
void TestAnyNodeKeepsATooltipFromTheCommit() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kButton)));
  Expect(Takes(trees, Add(1, 6, 0, NodeKind::kText)));
  Expect(Takes(
      trees,
      app::SetTooltip{.window = 1, .node = 5, .text = "Save", .beside = -1}));
  Expect(Takes(
      trees,
      app::SetTooltip{.window = 1, .node = 6, .text = "Name", .beside = 5}));
  Expect(!Shown(trees, 1, 5).tooltip.has_value());
  (void)trees.Commit();
  Expect(Shown(trees, 1, 5).tooltip.has_value());
  const TooltipText save = Shown(trees, 1, 5).tooltip.value_or(TooltipText{});
  Expect(save.text == "Save" && save.beside == -1);
  const TooltipText name = Shown(trees, 1, 6).tooltip.value_or(TooltipText{});
  Expect(name.text == "Name" && name.beside == 5);
  Expect(!Shown(trees, 1, 0).tooltip.has_value());
}

// Covers: toolkit-showcase R47: an empty text removes the tooltip, and a text
// that is not 1 to 255 bytes of display text is refused.
void TestAnEmptyTextRemovesTheTooltipAndABadOneIsRefused() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kButton)));
  Expect(Takes(
      trees,
      app::SetTooltip{.window = 1, .node = 5, .text = "Save", .beside = -1}));
  (void)trees.Commit();
  Expect(Takes(trees, app::SetTooltip{
                          .window = 1, .node = 5, .text = "", .beside = -1}));
  (void)trees.Commit();
  Expect(!Shown(trees, 1, 5).tooltip.has_value());
  Expect(Takes(trees, app::SetTooltip{.window = 1,
                                      .node = 5,
                                      .text = std::string(255, 'a'),
                                      .beside = -1}));
  Expect(!Takes(trees, app::SetTooltip{.window = 1,
                                       .node = 5,
                                       .text = std::string(256, 'a'),
                                       .beside = -1}));
  Expect(!Takes(
      trees,
      app::SetTooltip{.window = 1, .node = 5, .text = "a\nb", .beside = -1}));
  Expect(!Takes(
      trees,
      app::SetTooltip{.window = 1, .node = 9, .text = "Save", .beside = -1}));
  Expect(!Takes(
      trees,
      app::SetTooltip{.window = 2, .node = 5, .text = "Save", .beside = -1}));
}

// ----- Text areas (text-editor R2, R4).

app::SetTextArea Area(std::uint32_t node, std::string font = "mono",
                      bool enabled = true) {
  app::SetTextArea message;
  message.window = 1;
  message.node = node;
  message.font = std::move(font);
  message.colour = "text";
  message.item.enabled = enabled;
  message.container.fill = "field";
  message.container.padding_left = "4";
  message.item.width = 200;
  message.item.height = 100;
  return message;
}

// Covers: text-editor R4, Scene nodes
void TestATextAreaKeepsItsPropertiesAndAnEmptyTextFromTheCommit() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kTextArea)));
  Expect(Takes(trees, Area(5)));
  Expect(!Has(trees, 1, 5));
  (void)trees.Commit();
  const auto area = PropsOf<AreaProps>(trees, 1, 5);
  Expect(area.font == "mono");
  Expect(area.colour == "text");
  Expect(OwnEnabled(Shown(trees, 1, 5)));
  Expect(area.serial == 0U);
  Expect(area.container.fill == "field");
  Expect(Shown(trees, 1, 5).item.width == 200);
  Expect(Shown(trees, 1, 5).kind == NodeKind::kTextArea);
  Expect(trees.Text(1, 5).Size() == 0U);
}

// Covers: text-editor R2: a node of another kind, or none, has no text.
void TestOnlyATextAreaHasAText() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kField)));
  (void)trees.Commit();
  Expect(trees.Text(1, 5).Size() == 0U);
  Expect(trees.Text(1, 9).Size() == 0U);
  Expect(trees.Text(2, 5).Size() == 0U);
}

// Covers: text-editor R4: a text area's parent rules are a field's.
void TestATextAreaFollowsTheTreeRulesOfAField() {
  SceneTrees trees = WithEveryContainer();
  Expect(Says(trees, Add(1, 10, 1, NodeKind::kTextArea)) ==
         "a control is under a button");
  Expect(Takes(trees, Add(1, 11, 0, NodeKind::kTextArea)));
  Expect(Says(trees, Add(1, 12, 11)) ==
         "parent is a text, field, surface or region, or a grid that holds its "
         "field");
  Expect(Says(trees, Add(1, 12, 11, NodeKind::kTextArea)) ==
         "parent is a text, field, surface or region, or a grid that holds its "
         "field");
  Expect(Takes(trees, Add(1, 13, 2, NodeKind::kTextArea)));
  Expect(Takes(trees, Add(1, 14, 3, NodeKind::kTextArea)));
}

// Covers: text-editor R4, Limits
void TestAWindowHoldsFourTextAreas() {
  SceneTrees trees = Shown();
  for (std::uint32_t node = 1; node <= 4; ++node) {
    Expect(Takes(trees, Add(1, node, 0, NodeKind::kTextArea)));
  }
  Expect(Says(trees, Add(1, 5, 0, NodeKind::kTextArea)) ==
         "more than 4 text areas in a window");
  (void)trees.Commit();
  Expect(Says(trees, Add(1, 5, 0, NodeKind::kTextArea)) ==
         "more than 4 text areas in a window");
  Expect(Takes(trees, Remove(1, 2)));
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kTextArea)));
  trees.DropPending();
  Expect(Says(trees, Add(1, 6, 0, NodeKind::kTextArea)) ==
         "more than 4 text areas in a window");
}

// Covers: text-editor R4: a window's text areas are counted by the window.
void TestEachWindowCountsItsOwnTextAreas() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Create(2)));
  for (std::uint32_t node = 1; node <= 4; ++node) {
    Expect(Takes(trees, Add(1, node, 0, NodeKind::kTextArea)));
    Expect(Takes(trees, Add(2, node, 0, NodeKind::kTextArea)));
  }
}

// Covers: text-editor R2: a text area's text counts in no window text.
void TestATextAreaLeavesTheWindowsTextBytesFree() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kTextArea)));
  Expect(Takes(trees, Area(5)));
  Expect(Takes(trees, Add(1, 6, 0, NodeKind::kText)));
  Expect(Takes(trees, Text(1, 6, std::string(4096, 'a'))));
}

void TestASetTextAreaNeedsANodeOfItsKind() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kField)));
  Expect(Says(trees, Area(5)) == "node 5 is of another kind");
  Expect(Says(trees, Area(9)) == "node 9 is not in use");
}

// Covers: text-editor R4: its look is a field's (toolkit-demo R44).
void TestATextAreaTakesTheCommonRulesAndParsesItsLook() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kTextArea)));
  app::SetTextArea bad = Area(5);
  bad.item.role = "button-ish";
  Expect(Says(trees, bad) != "ok");
  bad = Area(5);
  bad.container.padding_top = "-5";
  Expect(Says(trees, bad) != "ok");
  bad = Area(5);
  bad.item.min_width = 10;
  bad.item.max_width = 5;
  Expect(Says(trees, bad) != "ok");
}

// Window 1, shown, holding the committed text area 5.
SceneTrees WithAnArea() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kTextArea)));
  Expect(Takes(trees, Area(5)));
  (void)trees.Commit();
  return trees;
}

// Covers: text-editor R4
void TestAChangedTextAreaIsReportedLikeAField() {
  SceneTrees trees = WithAnArea();
  Expect(Takes(trees, Area(5)));
  Expect(trees.Commit().changed.empty());
  Expect(Takes(trees, Area(5, "mono", false)));
  const CommitResult result = trees.Commit();
  const NodeChange *change = NodeOf(result, 1, 5);
  Expect(change != nullptr && change->paint && !change->layout);
  Expect(Takes(trees, Area(5, "sans", false)));
  const CommitResult fonted = trees.Commit();
  const NodeChange *refont = NodeOf(fonted, 1, 5);
  Expect(refont != nullptr && refont->text);
}

// ----- Setting a text area's text (text-editor R9, R10).

// A text as the mapping of a memfd would give it.
MappedText Mapped(const std::string &text) {
  auto keeper = std::make_shared<const std::string>(text);
  const std::string_view bytes(*keeper);
  return MappedText{.keeper = std::move(keeper), .bytes = bytes};
}

std::string FlatOf(const TextRope &rope) {
  std::string flat;
  rope.ForEachChunk(0, rope.Size(),
                    [&flat](std::string_view piece) { flat += piece; });
  return flat;
}

// A set of the area 5 of window 1, of `serial`.
app::SetAreaText SetOf(std::uint32_t serial, std::uint32_t node = 5) {
  app::SetAreaText message;
  message.window = 1;
  message.node = node;
  message.serial = serial;
  return message;
}

// Whether the trees take a set of area 5 to `text`, of `serial`.
bool SetsTo(SceneTrees &trees, const std::string &text, std::uint32_t serial) {
  return trees.Apply(SetOf(serial), {}, Mapped(text)).has_value();
}

std::string SetSays(SceneTrees &trees, const std::string &text,
                    std::uint32_t serial, std::uint32_t node = 5) {
  const auto done = trees.Apply(SetOf(serial, node), {}, Mapped(text));
  return done ? "ok" : done.error();
}

// A change of area 5 of window 1 made on the text of `after`: `[start, end)`
// replaced by `inserted`, the result the text of `serial`, the caret after it.
app::ChangeAreaText ChangeOf(std::uint32_t after, std::uint32_t serial,
                             std::uint64_t start, std::uint64_t end,
                             const std::string &inserted, std::uint64_t caret) {
  app::ChangeAreaText change;
  change.window = 1;
  change.node = 5;
  change.serial = serial;
  change.after = after;
  change.start = start;
  change.end = end;
  change.text = inserted;
  change.caret = caret;
  change.anchor = caret;
  return change;
}

// What the trees say of a change of area 5: "ok", or the problem.
std::string ChangeSays(SceneTrees &trees, app::ChangeAreaText change) {
  const auto done = trees.Apply(std::move(change), {}, MappedText{});
  return done ? "ok" : done.error();
}

const AreaAnswer *AnswerOf(const CommitResult &result, std::uint32_t node) {
  for (const AreaAnswer &answer : result.areas) {
    if (answer.window == 1 && answer.node == node) {
      return &answer;
    }
  }
  return nullptr;
}

// Covers: text-editor R10: the set is kept, and decided at the commit.
void TestASetIsDecidedAtTheCommitAndAnswered() {
  SceneTrees trees = WithAnArea();
  Expect(SetsTo(trees, "hello\nworld", 0));
  Expect(trees.Text(1, 5).Size() == 0U);
  const CommitResult result = trees.Commit();
  Expect(FlatOf(trees.Text(1, 5)) == "hello\nworld");
  const AreaAnswer *answer = AnswerOf(result, 5);
  Expect(answer != nullptr && !answer->refusal.has_value());
  // The set's text has its serial, and the caret is at its start.
  const auto &props = PropsOf<AreaProps>(trees, 1, 5);
  Expect(props.serial == 0U);
  Expect(props.caret == 0U && props.anchor == 0U);
  Expect(trees.Commit().areas.empty());
}

// Covers: text-editor R10: a window shown with its text.
void TestAWindowCreatedWithASetShowsItsTextAtOnce() {
  SceneTrees trees(1);
  Expect(Takes(trees, Create(1)));
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kTextArea)));
  Expect(Takes(trees, Area(5)));
  Expect(SetsTo(trees, "first", 0));
  const CommitResult result = trees.Commit();
  Expect(FlatOf(trees.Text(1, 5)) == "first");
  Expect(AnswerOf(result, 5) != nullptr);
}

// Covers: text-editor R10, file-tracking R40: a node of its kind and text that
// is text; no set is stale.
void TestASetNeedsAnAreaAndAText() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kField)));
  Expect(SetSays(trees, "x", 0) == "node 5 is of another kind");
  Expect(SetSays(trees, "x", 0, 9) == "node 9 is not in use");
  Expect(Takes(trees, Add(1, 6, 0, NodeKind::kTextArea)));
  Expect(SetSays(trees, std::string("a\0b", 3), 0, 6) ==
         "the text is not text");
  Expect(SetSays(trees, "a\xFF", 0, 6) == "the text is not text");
  Expect(SetSays(trees, "x", 7, 6) == "ok");
  Expect(SetSays(trees, "ok", 0, 6) == "ok");
  Expect(SetSays(trees, "", 0, 6) == "ok");
}

// Covers: file-tracking R40: a change made on a set's text in the same
// transaction is applied to it, and the set is answered with its serial.
void TestAChangeAfterASetInATransactionIsMadeOnTheSetText() {
  SceneTrees trees = WithAnArea();
  Expect(SetsTo(trees, "set", 1));
  Expect(ChangeSays(trees, ChangeOf(1, 2, 3, 3, "!", 4)) == "ok");
  const CommitResult result = trees.Commit();
  Expect(FlatOf(trees.Text(1, 5)) == "set!");
  const auto &props = PropsOf<AreaProps>(trees, 1, 5);
  Expect(props.serial == 2U && props.caret == 4U && props.anchor == 4U);
  const AreaAnswer *answer = AnswerOf(result, 5);
  Expect(answer != nullptr && answer->serial == 1U &&
         !answer->refusal.has_value());
}

// Covers: file-tracking R40: a set of any serial sets: the worker never
// refuses one as stale.
void TestASetOfAnySerialSetsAndNoSetIsStale() {
  SceneTrees trees = WithAnArea();
  Expect(SetsTo(trees, "new", 5));
  Expect(AnswerOf(trees.Commit(), 5)->refusal == std::nullopt);
  Expect(SetsTo(trees, "older", 3));
  const CommitResult again = trees.Commit();
  Expect(AnswerOf(again, 5)->refusal == std::nullopt);
  Expect(AnswerOf(again, 5)->serial == 3U);
  Expect(FlatOf(trees.Text(1, 5)) == "older");
  Expect(PropsOf<AreaProps>(trees, 1, 5).serial == 3U);
}

// Covers: text-editor R10: a set of the text already held still resets.
void TestASetOfTheTextAlreadyHeldStillResets() {
  SceneTrees trees = WithAnArea();
  Expect(SetsTo(trees, "same", 0));
  (void)trees.Commit();
  Expect(SetsTo(trees, "same", 0));
  const CommitResult result = trees.Commit();
  Expect(AnswerOf(result, 5) != nullptr);
  const NodeChange *change = NodeOf(result, 1, 5);
  Expect(change != nullptr && change->text);
}

// Covers: text-editor R10, file-tracking R40: the newest set of a transaction
// is the text, and each set is answered, as the toolkit counts them.
void TestTheNewestSetOfATransactionIsTheOneDecided() {
  SceneTrees trees = WithAnArea();
  Expect(SetsTo(trees, "one", 0));
  Expect(SetsTo(trees, "two", 0));
  const CommitResult result = trees.Commit();
  Expect(FlatOf(trees.Text(1, 5)) == "two");
  Expect(result.areas.size() == 2U);
}

// Covers: text-editor R10: no answer for a node that is gone.
void TestASetOfAnAreaRemovedBeforeTheCommitIsNotAnswered() {
  SceneTrees trees = WithAnArea();
  Expect(SetsTo(trees, "one", 0));
  Expect(Takes(trees, Remove(1, 5)));
  Expect(trees.Commit().areas.empty());
}

// Covers: text-editor R10: a set kept pending is dropped with the pending
// changes.
void TestDroppingThePendingChangesDropsAPendingSet() {
  SceneTrees trees = WithAnArea();
  Expect(SetsTo(trees, "one", 0));
  trees.DropPending();
  Expect(trees.Commit().areas.empty());
  Expect(trees.Text(1, 5).Size() == 0U);
}

// Covers: text-editor R10: a set a worker can't hold changes nothing.
void TestASetThatCannotBeHeldIsRefusedForMemory() {
  SceneTrees trees = WithAnArea();
  Expect(SetsTo(trees, "kept", 0));
  (void)trees.Commit();
  FailingAllocator failing;
  trees.SetRopeAllocator(failing);
  Expect(SetsTo(trees, "lost", 0));
  const CommitResult result = trees.Commit();
  const AreaAnswer *answer = AnswerOf(result, 5);
  Expect(answer != nullptr && answer->refusal == app::AreaRefusal::kMemory);
  Expect(FlatOf(trees.Text(1, 5)) == "kept");
}

// Covers: text-editor R2, R10: the pending and committed trees share the
// rope, so a commit and a drop copy no text.
void TestThePendingAndCommittedTreesShareTheRope() {
  // The allocator outlives every rope made through it.
  CountingAllocator counting;
  SceneTrees trees = WithAnArea();
  trees.SetRopeAllocator(counting);
  Expect(SetsTo(trees, std::string(100000, 'a'), 0));
  (void)trees.Commit();
  const std::size_t made = counting.Allocations();
  Expect(made > 0U);
  Expect(Takes(trees, Add(1, 6, 0)));
  (void)trees.Commit();
  trees.DropPending();
  Expect(Takes(trees, Area(5, "sans")));
  (void)trees.Commit();
  Expect(counting.Allocations() == made);
  Expect(trees.Text(1, 5).Size() == 100000U);
}

// Covers: file-tracking R40: a change takes its serial, caret and anchor, and
// survives a commit; the text it is made on is the text the worker holds.
void TestAnAreaChangeTakesItsSerialAndCaretAndSurvivesACommit() {
  SceneTrees trees = WithAnArea();
  Expect(ChangeSays(trees, ChangeOf(0, 1, 0, 0, "typed", 5)) == "ok");
  Expect(Takes(trees, Add(1, 6, 0)));
  (void)trees.Commit();
  Expect(FlatOf(trees.Text(1, 5)) == "typed");
  Expect(ChangeSays(trees, ChangeOf(1, 2, 5, 5, "!", 6)) == "ok");
  Expect(ChangeSays(trees, ChangeOf(2, 3, 0, 1, "T", 1)) == "ok");
  (void)trees.Commit();
  Expect(FlatOf(trees.Text(1, 5)) == "Typed!");
  Expect(PropsOf<AreaProps>(trees, 1, 5).serial == 3U);
}

// Covers: file-tracking R40: a change made on another text than the one the
// worker holds is left out, and one outside the text is a problem.
void TestAChangeOnAnotherTextIsIgnoredAndOneOutsideTheTextIsAProblem() {
  SceneTrees trees = WithAnArea();
  Expect(SetsTo(trees, "abc", 4));
  Expect(ChangeSays(trees, ChangeOf(3, 5, 0, 1, "X", 1)) == "ok");
  (void)trees.Commit();
  Expect(PropsOf<AreaProps>(trees, 1, 5).serial == 4U);
  Expect(ChangeSays(trees, ChangeOf(4, 5, 2, 9, "X", 1)) ==
         "a change's range is outside the text");
  Expect(ChangeSays(trees, ChangeOf(4, 5, 0, 1, "\xC3\xA9", 1)) ==
         "the caret is not in the changed text");
  (void)trees.Commit();
  Expect(FlatOf(trees.Text(1, 5)) == "abc");
}

// Covers: file-tracking R40: a change the worker can't hold for want of
// memory changes nothing and is refused for memory with its serial; the
// changes made on it are then left out.
void TestAChangeThatCannotBeHeldIsRefusedForMemory() {
  // The rope keeps the allocator it was made with, which fails from now on.
  SwitchedAllocator switched;
  SceneTrees trees = WithAnArea();
  trees.SetRopeAllocator(switched);
  Expect(SetsTo(trees, "kept", 1));
  (void)trees.Commit();
  switched.Fail();
  const std::string lost(8192, 'l');
  Expect(ChangeSays(trees, ChangeOf(1, 2, 0, 0, lost, lost.size())) == "ok");
  Expect(ChangeSays(trees, ChangeOf(2, 3, 0, 0, "later", 5)) == "ok");
  const CommitResult result = trees.Commit();
  const AreaAnswer *answer = AnswerOf(result, 5);
  Expect(answer != nullptr && answer->refusal == app::AreaRefusal::kMemory);
  Expect(answer->serial == 2U && result.areas.size() == 1U);
  Expect(FlatOf(trees.Text(1, 5)) == "kept");
}

// Covers: file-tracking R40, R45: a caret move takes the caret and anchor on
// character boundaries of the text alone.
void TestASetCaretTakesBoundariesOfTheText() {
  SceneTrees trees = WithAnArea();
  Expect(SetsTo(trees, "a\xC3\xA9", 1));
  app::SetCaret move;
  move.window = 1;
  move.node = 5;
  move.caret = 1;
  move.anchor = 3;
  Expect(trees.Apply(move).has_value());
  move.caret = 2;
  Expect(trees.Apply(move).error() == "the caret is not in the text");
  (void)trees.Commit();
  const auto &props = PropsOf<AreaProps>(trees, 1, 5);
  Expect(props.caret == 1U && props.anchor == 3U);
}

void TestATransitionAndAnAnimationAreChangesOfTheNodeInUse() {
  SceneTrees trees = Shown();
  Expect(Says(trees, app::SetTransition{.window = 2,
                                        .node = 0,
                                        .property = app::Property::kFill,
                                        .duration = "10",
                                        .easing = app::Easing::kLinear}) ==
         "window 2 is not in use");
  Expect(Says(trees, app::SetTransition{.window = 1,
                                        .node = 9,
                                        .property = app::Property::kFill,
                                        .duration = "10",
                                        .easing = app::Easing::kLinear}) ==
         "node 9 is not in use");
  Expect(Says(trees,
              app::StopAnimation{
                  .window = 1, .node = 9, .property = app::Property::kFill}) ==
         "node 9 is not in use");
  Expect(Says(trees, Animation(9, app::Property::kFill, "", "")) ==
         "node 9 is not in use");
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(Takes(trees, app::SetTransition{.window = 1,
                                         .node = 5,
                                         .property = app::Property::kFill,
                                         .duration = "motion.state",
                                         .easing = app::Easing::kEaseOut}));
  Expect(Says(trees, app::SetTransition{.window = 1,
                                        .node = 5,
                                        .property = app::Property::kFill,
                                        .duration = "10001",
                                        .easing = app::Easing::kLinear}) !=
         "ok");
  // Nothing takes effect before the commit.
  Expect(Shown(trees, 1, 5).transitions.empty());
  (void)trees.Commit();
  Expect(Shown(trees, 1, 5).transitions.size() == 1);
  Expect(
      Shown(trees, 1, 5).transitions.at(app::Property::kFill).duration.name ==
      "motion.state");
  // A duration of 0 removes it.
  Expect(Takes(trees, app::SetTransition{.window = 1,
                                         .node = 5,
                                         .property = app::Property::kFill,
                                         .duration = "0",
                                         .easing = app::Easing::kLinear}));
  (void)trees.Commit();
  Expect(Shown(trees, 1, 5).transitions.empty());
}

void TestAnAnimationsEndsAreOfItsPropertysKind() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(Takes(trees, Animation(5, app::Property::kFill, "#ff0000", "accent")));
  Expect(Takes(trees, Animation(5, app::Property::kOpacity, "0", "255")));
  Expect(Takes(trees, Animation(5, app::Property::kOffset, "10% 4", "-3 0")));
  Expect(!Takes(trees, Animation(5, app::Property::kOpacity, "256", "0")));
  Expect(!Takes(trees, Animation(5, app::Property::kOpacity, "x", "0")));
  Expect(!Takes(trees, Animation(5, app::Property::kOffset, "1", "2 3")));
  Expect(!Takes(trees, Animation(5, app::Property::kOffset, "1  2", "2 3")));
  app::Animate slow = Animation(5, app::Property::kFill, "", "");
  slow.duration = "10001";
  Expect(!Takes(trees, slow));
  (void)trees.Commit();
  Expect(Shown(trees, 1, 5).animations.size() == 3);
  Expect(Takes(
      trees, app::StopAnimation{
                 .window = 1, .node = 5, .property = app::Property::kOpacity}));
  (void)trees.Commit();
  Expect(Shown(trees, 1, 5).animations.size() == 2);
}

// The lesson of the spike's review: the motion messages are counted as
// changes before a commit, so a window holds at most 4,096 of them.
void TestTheMotionMessagesAreCountedAsChangesBeforeACommit() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  (void)trees.Commit();
  for (int i = 0; i < 4096; ++i) {
    Expect(Takes(trees, Animation(5, app::Property::kFill, "", "")));
  }
  Expect(Says(trees, Animation(5, app::Property::kFill, "", "")) ==
         "more than 4096 changes before a commit");
  Expect(Says(trees,
              app::StopAnimation{
                  .window = 1, .node = 5, .property = app::Property::kFill}) ==
         "more than 4096 changes before a commit");
  (void)trees.Commit();
  Expect(Takes(trees,
               app::StopAnimation{
                   .window = 1, .node = 5, .property = app::Property::kFill}));
}

void TestAWindowHolds256TransitionsAndRunningAnimations() {
  SceneTrees trees = Shown();
  constexpr std::uint32_t kNodes = 52;
  for (std::uint32_t node = 1; node <= kNodes; ++node) {
    Expect(Takes(trees, Add(1, node, 0)));
  }
  std::size_t held = 0;
  for (std::uint32_t node = 1; node <= kNodes; ++node) {
    for (const app::Property property :
         {app::Property::kFill, app::Property::kBorder, app::Property::kColour,
          app::Property::kOpacity, app::Property::kOffset}) {
      if (held == 256) {
        continue;
      }
      Expect(Takes(trees, app::SetTransition{.window = 1,
                                             .node = node,
                                             .property = property,
                                             .duration = "10",
                                             .easing = app::Easing::kLinear}));
      ++held;
    }
  }
  Expect(held == 256);
  // Replacing one adds none; another is over the limit.
  Expect(Takes(trees, app::SetTransition{.window = 1,
                                         .node = 1,
                                         .property = app::Property::kFill,
                                         .duration = "20",
                                         .easing = app::Easing::kLinear}));
  Expect(Says(trees, app::SetTransition{.window = 1,
                                        .node = 2,
                                        .property = app::Property::kOffset,
                                        .duration = "10",
                                        .easing = app::Easing::kLinear}) ==
         "ok");
  Expect(Says(trees, Animation(52, app::Property::kOffset, "0 0", "1 1")) ==
         "more than 256 transitions and animations in a window");
  // Removing one makes room, and so does an animation that ended.
  Expect(Takes(trees, app::SetTransition{.window = 1,
                                         .node = 1,
                                         .property = app::Property::kFill,
                                         .duration = "0",
                                         .easing = app::Easing::kLinear}));
  Expect(Takes(trees, Animation(52, app::Property::kOffset, "0 0", "1 1")));
  (void)trees.Commit();
  trees.EndAnimation(1, 52, app::Property::kOffset);
  Expect(Shown(trees, 1, 52).animations.empty());
  Expect(Takes(trees, Animation(1, app::Property::kFill, "", "")));
}

// A shown window whose box 52 runs an animation of its offset.
SceneTrees ShownWithARunningAnimation() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 52, 0, NodeKind::kBox)));
  Expect(Takes(trees, Animation(52, app::Property::kOffset, "0 0", "1 1")));
  (void)trees.Commit();
  return trees;
}

// Covers: toolkit-demo R44: an animation that ends while the app has an
// uncommitted `animate` of the same property replacing it drops only the one
// that ended; the app's own starts at its commit.
void TestAnEndedAnimationLeavesTheAppsReplacementOfItPending() {
  SceneTrees trees = ShownWithARunningAnimation();
  Expect(Takes(trees, Animation(52, app::Property::kOffset, "0 0", "5 5")));
  trees.EndAnimation(1, 52, app::Property::kOffset);
  Expect(Shown(trees, 1, 52).animations.empty());
  (void)trees.Commit();
  Expect(Shown(trees, 1, 52).animations.size() == 1);
}

// Covers: toolkit-demo R44: an `animate` the app sends again, equal to the
// running one, replaces it all the same: the ended one's end leaves it pending.
void TestAnEndedAnimationLeavesTheAppsEqualAnimateAgainPending() {
  SceneTrees trees = ShownWithARunningAnimation();
  Expect(Takes(trees, Animation(52, app::Property::kOffset, "0 0", "1 1")));
  trees.EndAnimation(1, 52, app::Property::kOffset);
  (void)trees.Commit();
  Expect(Shown(trees, 1, 52).animations.size() == 1);
}

void TestAWindowHolds256KiBOfText() {
  SceneTrees trees = Shown();
  const std::string big(4096, 'a');
  for (std::uint32_t node = 1; node <= 64; ++node) {
    Expect(Takes(trees, Add(1, node, 0, NodeKind::kText)));
    Expect(Takes(trees, Text(1, node, big)));
  }
  Expect(Takes(trees, Add(1, 65, 0, NodeKind::kText)));
  Expect(Says(trees, Text(1, 65, "a")) ==
         "text of a window is more than 256 KiB");
  // A text replaced by a shorter one makes room.
  Expect(Takes(trees, Text(1, 1, "")));
  Expect(Takes(trees, Text(1, 65, std::string(4096, 'b'))));
  Expect(Says(trees, Text(1, 65, std::string(4097, 'b'))) ==
         "text is more than 4096 bytes");
}

void TestACreateWindowsMinimumIs64UpToItsSize() {
  SceneTrees trees(1);
  app::CreateWindow window{.window = 1,
                           .title = "t",
                           .width = 200,
                           .height = 100,
                           .min_width = 64,
                           .min_height = 100,
                           .resizable = true};
  Expect(Takes(trees, window));
  window.window = 2;
  window.min_width = 201;
  Expect(Says(trees, window) ==
         "minimum size is not from 64 to the window's size");
  window.min_width = 200;
  window.min_height = 101;
  Expect(!Takes(trees, window));
}

void TestAChangedTransitionedPropertyReportsItsOldValue() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  app::SetBox box = Box(1, 5, 0, 0, 1, 1);
  box.container.fill = "#112233";
  box.item.opacity = 100;
  Expect(Takes(trees, box));
  Expect(Takes(trees, app::SetTransition{.window = 1,
                                         .node = 5,
                                         .property = app::Property::kFill,
                                         .duration = "10",
                                         .easing = app::Easing::kLinear}));
  Expect(Takes(trees, app::SetTransition{.window = 1,
                                         .node = 5,
                                         .property = app::Property::kOpacity,
                                         .duration = "10",
                                         .easing = app::Easing::kLinear}));
  (void)trees.Commit();
  box.container.fill = "accent";
  box.item.opacity = 200;
  box.item.offset_x = "5";
  Expect(Takes(trees, box));
  const CommitResult result = trees.Commit();
  const NodeChange *change = NodeOf(result, 1, 5);
  Expect(change != nullptr && change->old_values.size() == 2);
  if (change == nullptr || change->old_values.size() != 2) {
    return;
  }
  Expect(change->old_values.at(0).property == app::Property::kFill);
  const auto *colour = std::get_if<solibre::display::scene::ColourValue>(
      &change->old_values.at(0).value);
  Expect(colour != nullptr && colour->rgba.has_value());
  Expect(change->old_values.at(1).property == app::Property::kOpacity);
  Expect(std::get<double>(change->old_values.at(1).value) == 100);
}

void TestACommitReportsTheAnimationsItStartedAndStopped() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  (void)trees.Commit();
  Expect(Takes(trees, Animation(5, app::Property::kFill, "", "accent")));
  const CommitResult began = trees.Commit();
  const NodeChange *started = NodeOf(began, 1, 5);
  Expect(started != nullptr && started->started.size() == 1);
  Expect(Takes(trees,
               app::StopAnimation{
                   .window = 1, .node = 5, .property = app::Property::kFill}));
  const CommitResult ended = trees.Commit();
  const NodeChange *stopped = NodeOf(ended, 1, 5);
  Expect(stopped != nullptr && stopped->stopped.size() == 1);
}

// Covers: toolkit-demo R44: an animation starts at the commit that adds it,
// whether its node was there before or is added by the same commit.
void TestANodeAddedWithAnAnimationReportsItAsStarted() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(Takes(trees, Animation(5, app::Property::kFill, "", "accent")));
  const CommitResult result = trees.Commit();
  const NodeChange *change = NodeOf(result, 1, 5);
  Expect(change != nullptr && change->structure);
  Expect(change != nullptr && change->started.size() == 1);
  Expect(change != nullptr && change->started.size() == 1 &&
         change->started.at(0) == app::Property::kFill);
}

// A `set-menu` of one item, whose id and shortcut a case chooses.
solibre::display::testing::Listed MenuOf(std::uint32_t menu, std::uint32_t item,
                                         const std::string &shortcut = "") {
  return {.head = app::SetMenu{.menu = menu, .title = "Menu", .count = 0},
          .items = {app::MenuItem{.item = item,
                                  .title = "Item",
                                  .enabled = true,
                                  .shortcut = shortcut}}};
}

// Covers: desktop R22: the menu calls are applied to the transaction's
// working copy as they come and become the committed menus at `commit`.
void TestMenuCallsTakeEffectAtTheCommitAndSetTheAppsSettings() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, MenuOf(0, 1)));
  Expect(Takes(trees, MenuOf(1, 2)));
  Expect(Takes(trees, app::SetApp{true}));
  Expect(trees.Menus().Menus().empty());
  Expect(trees.CheckPendingMenus().has_value());
  const CommitResult result = trees.Commit();
  Expect(result.menus);
  Expect(trees.Menus().Menus().size() == 2);
  Expect(trees.Menus().Settings());
  // A commit that changes nothing in them says so.
  Expect(Takes(trees, MenuOf(1, 2)));
  Expect(!trees.Commit().menus);
  Expect(Takes(trees, app::RemoveMenu{1}));
  Expect(trees.Commit().menus);
  Expect(trees.Menus().Menus().size() == 1);
}

// Covers: desktop R22, R49: a transaction that breaks a rule on the way and
// meets it again is taken, one valid only as a whole is taken.
void TestATransactionValidOnlyAsAWholeIsTaken() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, MenuOf(0, 1, "Super+A")));
  Expect(Takes(trees, MenuOf(1, 2, "Super+B")));
  Expect(trees.CheckPendingMenus().has_value());
  static_cast<void>(trees.Commit());
  // The two swap their ids: the id 2 is held twice between the two calls.
  Expect(Takes(trees, MenuOf(0, 2, "Super+B")));
  Expect(Takes(trees, MenuOf(1, 1, "Super+A")));
  Expect(trees.CheckPendingMenus().has_value());
  Expect(trees.Commit().menus);
  // A remove then a re-add is valid whole.
  Expect(Takes(trees, app::RemoveMenu{0}));
  Expect(Takes(trees, MenuOf(0, 2, "Super+B")));
  Expect(Takes(trees, MenuOf(1, 1, "Super+A")));
  Expect(trees.CheckPendingMenus().has_value());
  Expect(!trees.Commit().menus);
}

// Covers: desktop R22, R49: the whole is checked at the commit, by the Limits
// predicate, and a breach drops the copy.
void TestAMenuSetThatBreaksALimitIsAProblemAtTheCommit() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, MenuOf(0, 1)));
  static_cast<void>(trees.Commit());
  Expect(Takes(trees, MenuOf(1, 1)));
  const auto problem = trees.CheckPendingMenus();
  Expect(!problem.has_value());
  Expect(trees.Menus().Menus().size() == 1);
  // The copy is the committed one again.
  Expect(trees.CheckPendingMenus().has_value());
  Expect(!trees.Commit().menus);
}

// Covers: toolkit-polish R46, R50: a checked item that is not checkable is a
// problem at the commit, in any menu; a checkable one is kept with its mark.
void TestACheckedItemThatIsNotCheckableIsAProblemAtTheCommit() {
  SceneTrees trees = Shown();
  const auto marked = [](bool checkable) {
    app::MenuItem item{.item = 1,
                       .title = "Item",
                       .enabled = true,
                       .shortcut = "",
                       .checkable = checkable,
                       .checked = true};
    return solibre::display::testing::Listed{
        .head = app::SetMenu{.menu = 0, .title = "Menu", .count = 0},
        .items = {item}};
  };
  Expect(Takes(trees, marked(false)));
  Expect(!trees.CheckPendingMenus().has_value());
  trees.DropPending();
  Expect(Takes(trees, marked(true)));
  Expect(trees.CheckPendingMenus().has_value());
  static_cast<void>(trees.Commit());
  const auto &kept = trees.Menus().Menus().at(0).items.at(0);
  Expect(kept.checkable && kept.checked);
}

// An enabled item `item` titled `title`, with no shortcut.
app::MenuItem PlainItem(std::uint32_t item, std::string title) {
  return {
      .item = item, .title = std::move(title), .enabled = true, .shortcut = ""};
}

// The item 5, Recent, which opens a submenu.
app::MenuItem RecentItem() {
  app::MenuItem recent = PlainItem(5, "Recent");
  recent.submenu = true;
  return recent;
}

// A batch of `items` in the list `list` of the menu (kind 0) or menu window
// (kind 1) `target`, a list of `count` items in all.
app::MenuItems ItemsBatch(std::uint8_t kind, std::uint32_t target,
                          std::uint32_t list, std::uint32_t count,
                          std::vector<app::MenuItem> items) {
  return {.kind = kind,
          .target = target,
          .list = list,
          .count = count,
          .items = std::move(items)};
}

// Covers: file-tracking R42: a menu is set at the end of its list, not at its
// begin, and a list left open at the commit is a protocol error that sets
// nothing.
void TestAMenuIsSetAtTheEndOfItsListAndAnOpenListIsAProblemAtTheCommit() {
  SceneTrees trees = Shown();
  // Sent as they are, not turned into a list.
  Expect(trees.Apply(app::SetMenu{.menu = 0, .title = "Menu", .count = 2})
             .has_value());
  Expect(trees.Apply(ItemsBatch(0, 0, 0, 2, {PlainItem(1, "A")})).has_value());
  Expect(!trees.CheckPendingMenus().has_value());
  Expect(trees.Menus().Menus().empty());

  trees.DropPending();
  Expect(trees.Apply(app::SetMenu{.menu = 0, .title = "Menu", .count = 1})
             .has_value());
  Expect(trees.Apply(ItemsBatch(0, 0, 0, 1, {PlainItem(1, "A")})).has_value());
  Expect(trees.Apply(app::MenuItemsEnd{.kind = 0, .target = 0, .list = 0})
             .has_value());
  Expect(trees.CheckPendingMenus().has_value());
  static_cast<void>(trees.Commit());
  Expect(trees.Menus().Menus().size() == 1);
}

// Sends menu 0 with the submenu item 5, which has no list yet.
void SendRecentMenuAlone(SceneTrees &trees) {
  Expect(trees.Apply(app::SetMenu{.menu = 0, .title = "Menu", .count = 1})
             .has_value());
  Expect(trees.Apply(ItemsBatch(0, 0, 0, 1, {RecentItem()})).has_value());
  Expect(trees.Apply(app::MenuItemsEnd{.kind = 0, .target = 0, .list = 0})
             .has_value());
}

// Sends the list of the item 5, of one item `first`.
void SendRecentList(SceneTrees &trees, std::uint32_t first) {
  Expect(
      trees.Apply(ItemsBatch(0, 0, 5, 1, {PlainItem(first, "A")})).has_value());
  Expect(trees.Apply(app::MenuItemsEnd{.kind = 0, .target = 0, .list = 5})
             .has_value());
}

// Checks and commits the menus sent, and gives the first menu's items.
const std::vector<solibre::display::scene::MenuItemSpec> &CommittedItems(
    SceneTrees &trees) {
  Expect(trees.CheckPendingMenus().has_value());
  static_cast<void>(trees.Commit());
  return trees.Menus().Menus().at(0).items;
}

// Covers: file-tracking R29, R42: a submenu item's list follows its menu's,
// named by the item's id, and is held in that item at the commit; a list of
// an item that opens no submenu is a protocol error.
void TestASubmenuListIsHeldInItsItem() {
  SceneTrees trees = Shown();
  SendRecentMenuAlone(trees);
  SendRecentList(trees, 7);
  const auto &items = CommittedItems(trees);
  Expect(items.size() == 1 && items.at(0).submenu.size() == 1);
  Expect(items.at(0).submenu.at(0).item == 7);
  // No item 6 opens a submenu.
  Expect(trees.Apply(app::SetMenu{.menu = 0, .title = "Menu", .count = 1})
             .has_value());
  Expect(!trees.Apply(app::MenuItemsEnd{.kind = 0, .target = 0, .list = 6})
              .has_value());
}

bool CanHoldNothing(std::size_t /*bytes*/) { return false; }

// Covers: file-tracking R42: a submenu list the memory can't hold leaves the
// entries the item last showed, and the menu's own list is the new one.
void TestASubmenuListTheMemoryCannotHoldKeepsTheEntriesLastShown() {
  SceneTrees trees = Shown();
  SendRecentMenuAlone(trees);
  SendRecentList(trees, 6);
  static_cast<void>(CommittedItems(trees));

  SendRecentMenuAlone(trees);
  trees.SetMenuMemory(&CanHoldNothing);
  SendRecentList(trees, 7);
  const auto &items = CommittedItems(trees);
  Expect(items.size() == 1 && items.at(0).submenu.size() == 1);
  Expect(!items.at(0).submenu.empty() && items.at(0).submenu.at(0).item == 6);
}

// Covers: desktop R22: a `set-menu` past the working copy's count, and a
// ninth menu, are protocol errors, so the copy never holds more than 8.
void TestASetMenuPastTheCountIsAProblemAndNeverMoreThanEightAreHeld() {
  SceneTrees trees = Shown();
  Expect(!Takes(trees, MenuOf(1, 1)));
  for (std::uint32_t menu = 0; menu < 8; ++menu) {
    Expect(Takes(trees, MenuOf(menu, menu + 1)));
  }
  Expect(!Takes(trees, MenuOf(8, 9)));
  trees.DropPending();
  // Thousands of uncommitted calls: each is a replacement or a refusal.
  for (std::uint32_t call = 0; call < 5000; ++call) {
    Expect(Takes(trees, MenuOf(call, call + 1)) == (call < 8));
  }
  Expect(trees.CheckPendingMenus().has_value());
  static_cast<void>(trees.Commit());
  Expect(trees.Menus().Menus().size() == 8);
}

// Covers: desktop R22: what the app left uncommitted is never kept.
void TestDroppingThePendingChangesDropsTheMenuCalls() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, MenuOf(0, 1)));
  Expect(Takes(trees, app::SetApp{true}));
  trees.DropPending();
  Expect(!trees.Commit().menus);
  Expect(trees.Menus().Menus().empty());
  Expect(!trees.Menus().Settings());
}

// ---- Grids (spreadsheet R33, R34, Errors) --------------------------------

app::SetGrid GridOf(std::uint32_t node, std::uint32_t rows,
                    std::uint32_t columns, int linked_field = -1) {
  app::SetGrid message;
  message.window = 1;
  message.node = node;
  message.rows = rows;
  message.columns = columns;
  message.linked_field = linked_field;
  return message;
}

// One cell of a set: where, its kind and its text.
struct CellOf {
  std::uint32_t row;
  std::uint32_t column;
  std::string text;
  app::CellKind kind = app::CellKind::kStart;
};

app::SetCells CellsOf(std::uint32_t node, const std::vector<CellOf> &cells) {
  app::SetCells message;
  message.window = 1;
  message.node = node;
  for (const CellOf &cell : cells) {
    message.cells.push_back(
        {.row = cell.row,
         .column = cell.column,
         .kind = cell.kind,
         .bytes = static_cast<std::uint32_t>(cell.text.size())});
    message.texts += cell.text;
  }
  return message;
}

// A window 1 shown, holding a field 4 and a grid 5 of 10 by 5 cells.
SceneTrees WithAGrid(RopeAllocator &allocator = DefaultRopeAllocator()) {
  SceneTrees trees(1);
  trees.SetRopeAllocator(allocator);
  Expect(Takes(trees, Create(1)));
  Expect(Takes(trees, Add(1, 4, 0, NodeKind::kField)));
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kGrid)));
  Expect(Takes(trees, GridOf(5, 10, 5, 4)));
  (void)trees.Commit();
  return trees;
}

const GridProps &GridPropsOf(const SceneTrees &trees) {
  static const GridProps kNothing;
  const auto *props = std::get_if<GridProps>(&Shown(trees, 1, 5).props);
  return props == nullptr ? kNothing : *props;
}

std::string HeldAt(const SceneTrees &trees, std::uint32_t row,
                   std::uint32_t column) {
  const auto held =
      GridPropsOf(trees).cells->At({.row = row, .column = column});
  return held ? std::string(held->text) : "none";
}

const GridAnswer *GridAnswerOf(const CommitResult &result) {
  for (const GridAnswer &answer : result.grids) {
    if (answer.window == 1 && answer.node == 5) {
      return &answer;
    }
  }
  return nullptr;
}

// Covers: spreadsheet R34: a grid is a node of a window, at most one.
void TestAWindowHoldsOneGridAndAGridHoldsNothing() {
  SceneTrees trees = WithAGrid();
  Expect(Shown(trees, 1, 5).kind == NodeKind::kGrid);
  Expect(Says(trees, Add(1, 6, 0, NodeKind::kGrid)) ==
         "more than 1 grid in a window");
  Expect(!Takes(trees, Add(1, 6, 5, NodeKind::kBox)));
  // Removing the grid makes room for another.
  Expect(Takes(trees, Remove(1, 5)));
  Expect(Takes(trees, Add(1, 6, 0, NodeKind::kGrid)));
}

// Covers: spreadsheet R34: set-grid's size, its linked field, always clipped.
void TestSetGridKeepsItsSizeLinkedFieldAndClipsAlways() {
  SceneTrees trees = WithAGrid();
  const GridProps &grid = GridPropsOf(trees);
  Expect(grid.rows == 10 && grid.columns == 5);
  Expect(grid.linked_field == 4 && OwnEnabled(Shown(trees, 1, 5)));
  Expect(grid.container.clip);
  Expect(grid.cells != nullptr && grid.group != nullptr);
  Expect(Says(trees, GridOf(5, 10, 5, 0)) == "node 0 is not a field");
  Expect(Says(trees, GridOf(5, 10, 5, 9)) == "node 9 is not in use");
  Expect(Says(trees, GridOf(4, 10, 5)) == "node 4 is of another kind");
  Expect(Takes(trees, GridOf(5, 10, 5, -1)));
}

// Covers: spreadsheet R34: the linked field is a field of the grid's window.
void TestTheLinkedFieldIsAFieldOfTheWindow() {
  SceneTrees trees = WithAGrid();
  Expect(Takes(trees, Create(2)));
  Expect(Takes(trees, Add(2, 3, 0, NodeKind::kField)));
  Expect(Says(trees, GridOf(5, 10, 5, 3)) == "node 3 is not in use");
  Expect(Takes(trees, Add(1, 6, 0, NodeKind::kBox)));
  Expect(Says(trees, GridOf(5, 10, 5, 6)) == "node 6 is not a field");
}

// Covers: spreadsheet R33: set-cells sets at commit, answered cells-set.
void TestCellsAreSetAtTheCommitAndAnswered() {
  SceneTrees trees = WithAGrid();
  Expect(Takes(trees, CellsOf(5, {{.row = 0, .column = 0, .text = "a"},
                                  {.row = 3,
                                   .column = 2,
                                   .text = "2.5",
                                   .kind = app::CellKind::kNumber}})));
  Expect(HeldAt(trees, 0, 0) == "none");
  const CommitResult result = trees.Commit();
  Expect(HeldAt(trees, 0, 0) == "a");
  Expect(HeldAt(trees, 3, 2) == "2.5");
  const GridAnswer *answer = GridAnswerOf(result);
  Expect(answer != nullptr && answer->set == GridSet::kSet);
  Expect(answer != nullptr && answer->cells.size() == 2);
  Expect(NodeOf(result, 1, 5) != nullptr && NodeOf(result, 1, 5)->text);
  // Nothing asked, nothing answered.
  Expect(GridAnswerOf(trees.Commit()) == nullptr);
}

// Covers: spreadsheet R33: several sets of a transaction are one group.
void TestSeveralSetsOfATransactionAreOneGroupAnsweredOnce() {
  SceneTrees trees = WithAGrid();
  Expect(Takes(trees, CellsOf(5, {{.row = 0, .column = 0, .text = "a"}})));
  Expect(Takes(trees, CellsOf(5, {{.row = 0, .column = 0, .text = "b"},
                                  {.row = 1, .column = 1, .text = "c"}})));
  const CommitResult result = trees.Commit();
  Expect(HeldAt(trees, 0, 0) == "b");
  Expect(HeldAt(trees, 1, 1) == "c");
  Expect(result.grids.size() == 1);
}

// Covers: spreadsheet R33: a text that isn't text, a number that isn't one, a
// cell outside the grid and bytes that don't add up are protocol errors on
// receipt.
void TestACellSetIsCheckedOnReceipt() {
  SceneTrees trees = WithAGrid();
  Expect(Says(trees, CellsOf(5, {{.row = 10, .column = 0, .text = "x"}})) ==
         "cell 10, 0 is outside the grid");
  Expect(Says(trees, CellsOf(5, {{.row = 0, .column = 5, .text = "x"}})) ==
         "cell 0, 5 is outside the grid");
  Expect(Says(trees, CellsOf(5, {{.row = 0, .column = 0, .text = "a\xFF"}})) ==
         "the text of cell 0, 0 is not text");
  Expect(
      Says(trees,
           CellsOf(
               5, {{.row = 0, .column = 0, .text = std::string("a\0b", 3)}})) ==
      "the text of cell 0, 0 is not text");
  for (const char *bad : {"abc", "", "1e999", "1.2.3", "e5", "--1", " 1", "1 ",
                          "0x10", "inf", "nan", "1e", ".", "-"}) {
    Expect(Says(trees, CellsOf(5, {{.row = 0,
                                    .column = 0,
                                    .text = bad,
                                    .kind = app::CellKind::kNumber}})) ==
           "the number of cell 0, 0 is not a finite number");
  }
  for (const char *good : {"0", "-1", "+1.5", ".5", "5.", "1e10", "-1.5E-3",
                           "1e308", "123456789012345678901234567890"}) {
    Expect(Says(trees, CellsOf(5, {{.row = 0,
                                    .column = 0,
                                    .text = good,
                                    .kind = app::CellKind::kNumber}})) == "ok");
  }
  app::SetCells mismatch = CellsOf(5, {{.row = 0, .column = 0, .text = "abc"}});
  mismatch.texts = "ab";
  Expect(Says(trees, mismatch) == "the texts are not the cells' bytes");
  Expect(Says(trees, CellsOf(4, {{.row = 0, .column = 0, .text = "x"}})) ==
         "node 4 is of another kind");
  Expect(Says(trees, CellsOf(9, {{.row = 0, .column = 0, .text = "x"}})) ==
         "node 9 is not in use");
}

// Covers: spreadsheet R33: an empty text clears a cell, and a text over 256
// bytes can't be sent (the message's limit).
void TestAnEmptyTextClearsAHeldCell() {
  SceneTrees trees = WithAGrid();
  Expect(Takes(trees, CellsOf(5, {{.row = 2, .column = 2, .text = "x"}})));
  (void)trees.Commit();
  Expect(HeldAt(trees, 2, 2) == "x");
  Expect(Takes(trees, CellsOf(5, {{.row = 2, .column = 2, .text = ""}})));
  (void)trees.Commit();
  Expect(HeldAt(trees, 2, 2) == "none");
}

// Covers: spreadsheet R33: what the app left uncommitted is never kept.
void TestDroppingThePendingChangesDropsTheGroup() {
  SceneTrees trees = WithAGrid();
  Expect(Takes(trees, CellsOf(5, {{.row = 0, .column = 0, .text = "a"}})));
  Expect(Takes(trees,
               app::SelectCell{.window = 1, .node = 5, .row = 1, .column = 1}));
  trees.DropPending();
  const CommitResult result = trees.Commit();
  Expect(HeldAt(trees, 0, 0) == "none");
  Expect(GridAnswerOf(result) == nullptr);
  // The next transaction's group holds only its own.
  Expect(Takes(trees, CellsOf(5, {{.row = 1, .column = 1, .text = "b"}})));
  const CommitResult next = trees.Commit();
  Expect(GridAnswerOf(next)->cells.size() == 1);
  Expect(HeldAt(trees, 0, 0) == "none" && HeldAt(trees, 1, 1) == "b");
}

// Covers: spreadsheet R33, Errors: every allocation of a group failing in turn
// on receipt is answered cells-refused with nothing changed and nothing left.
void TestEveryAllocationFailingOnReceiptRefusesTheGroupAndChangesNothing() {
  for (std::size_t failing = 0; failing < 8; ++failing) {
    TrackingAllocator allocator;
    {
      SceneTrees trees = WithAGrid(allocator);
      Expect(
          Takes(trees, CellsOf(5, {{.row = 0, .column = 0, .text = "keep"}})));
      (void)trees.Commit();
      const bool allocates = failing < 4;
      allocator.FailAt(failing);
      Expect(Takes(trees, CellsOf(5, {{.row = 1, .column = 1, .text = "a"},
                                      {.row = 2, .column = 2, .text = "b"},
                                      {.row = 3, .column = 3, .text = "c"}})));
      allocator.FailNone();
      const CommitResult result = trees.Commit();
      const GridAnswer *answer = GridAnswerOf(result);
      Expect(answer != nullptr);
      Expect(answer != nullptr &&
             answer->set == (allocates ? GridSet::kRefused : GridSet::kSet));
      Expect(HeldAt(trees, 0, 0) == "keep");
      Expect(HeldAt(trees, 1, 1) == (allocates ? "none" : "a"));
      // The group is gone: the next transaction is its own.
      Expect(Takes(trees, CellsOf(5, {{.row = 4, .column = 4, .text = "d"}})));
      Expect(GridAnswerOf(trees.Commit())->set == GridSet::kSet);
      Expect(HeldAt(trees, 4, 4) == "d");
    }
    Expect(allocator.Live() == 0);
  }
}

// Covers: spreadsheet R33, Errors: the table that can't grow at the commit
// refuses the group, and the cells stay as they were.
void TestTheTableFailingToGrowAtTheCommitRefusesTheGroup() {
  TrackingAllocator allocator;
  {
    SceneTrees trees = WithAGrid(allocator);
    Expect(Takes(trees, CellsOf(5, {{.row = 1, .column = 1, .text = "a"},
                                    {.row = 2, .column = 2, .text = "b"}})));
    allocator.FailFrom(0);
    const CommitResult result = trees.Commit();
    allocator.FailNone();
    Expect(GridAnswerOf(result) != nullptr &&
           GridAnswerOf(result)->set == GridSet::kRefused);
    Expect(HeldAt(trees, 1, 1) == "none" && HeldAt(trees, 2, 2) == "none");
    Expect(GridAnswerOf(result)->cells.empty());
    Expect(Takes(trees, CellsOf(5, {{.row = 1, .column = 1, .text = "a"}})));
    Expect(GridAnswerOf(trees.Commit())->set == GridSet::kSet);
    Expect(HeldAt(trees, 1, 1) == "a");
  }
  Expect(allocator.Live() == 0);
}

// Covers: spreadsheet R33, Errors: a shrink drops the group's cells past the
// new size on receipt and the table's at the commit.
void TestAShrinkDropsCellsPastTheNewSize() {
  SceneTrees trees = WithAGrid();
  Expect(Takes(trees, CellsOf(5, {{.row = 0, .column = 0, .text = "in"},
                                  {.row = 8, .column = 0, .text = "row"},
                                  {.row = 0, .column = 4, .text = "col"}})));
  (void)trees.Commit();
  Expect(Takes(trees, CellsOf(5, {{.row = 9, .column = 4, .text = "new"},
                                  {.row = 1, .column = 1, .text = "kept"}})));
  Expect(Takes(trees, GridOf(5, 5, 3, 4)));
  const CommitResult result = trees.Commit();
  Expect(HeldAt(trees, 0, 0) == "in" && HeldAt(trees, 1, 1) == "kept");
  Expect(HeldAt(trees, 8, 0) == "none" && HeldAt(trees, 0, 4) == "none");
  Expect(HeldAt(trees, 9, 4) == "none");
  Expect(GridPropsOf(trees).rows == 5 && GridPropsOf(trees).columns == 3);
  Expect(GridAnswerOf(result)->cells.size() == 1);
  // A cell past the new size is a protocol error.
  Expect(Says(trees, CellsOf(5, {{.row = 5, .column = 0, .text = "x"}})) ==
         "cell 5, 0 is outside the grid");
}

// Covers: spreadsheet R33: a set, a shrink past it and a growth in one
// transaction leave no cell past the shrink.
void TestASetAShrinkPastItAndAGrowthInOneTransaction() {
  SceneTrees trees = WithAGrid();
  Expect(Takes(trees, CellsOf(5, {{.row = 7, .column = 3, .text = "old"}})));
  (void)trees.Commit();
  Expect(
      Takes(trees, CellsOf(5, {{.row = 5, .column = 5 - 1, .text = "set"}})));
  Expect(Takes(trees, GridOf(5, 3, 3, 4)));
  Expect(Takes(trees, GridOf(5, 10, 5, 4)));
  Expect(Takes(trees, CellsOf(5, {{.row = 6, .column = 1, .text = "after"}})));
  (void)trees.Commit();
  Expect(HeldAt(trees, 7, 3) == "none");
  Expect(HeldAt(trees, 5, 4) == "none");
  Expect(HeldAt(trees, 6, 1) == "after");
  Expect(GridPropsOf(trees).rows == 10);
}

// Covers: spreadsheet R33: a shrink of a full table allocates nothing.
void TestAShrinkOfAFullTableAllocatesNothing() {
  TrackingAllocator allocator;
  {
    SceneTrees trees = WithAGrid(allocator);
    Expect(Takes(trees, GridOf(5, 1000, 5, 4)));
    (void)trees.Commit();
    for (std::uint32_t row = 0; row < 1000; row += 100) {
      std::vector<CellOf> cells;
      cells.reserve(100);
      for (std::uint32_t i = 0; i < 100; ++i) {
        cells.push_back({.row = row + i, .column = i % 5, .text = "v"});
      }
      Expect(Takes(trees, CellsOf(5, cells)));
    }
    (void)trees.Commit();
    Expect(GridPropsOf(trees).cells->Size() == 1000);
    Expect(Takes(trees, GridOf(5, 10, 5, 4)));
    allocator.FailFrom(0);
    const CommitResult result = trees.Commit();
    allocator.FailNone();
    Expect(GridPropsOf(trees).cells->Size() == 10);
    Expect(GridAnswerOf(result) == nullptr);
  }
  Expect(allocator.Live() == 0);
}

// Covers: spreadsheet R34: the app's grid calls are checked on receipt and
// kept in order, each one pending change.
void TestGridCallsAreCheckedOnReceiptAndKeptInOrder() {
  SceneTrees trees = WithAGrid();
  Expect(Takes(trees,
               app::SelectCell{.window = 1, .node = 5, .row = 2, .column = 1}));
  Expect(Takes(trees, app::OpenEdit{.window = 1,
                                    .node = 5,
                                    .row = 2,
                                    .column = 1,
                                    .field = 4,
                                    .text = "=1"}));
  Expect(Takes(trees, app::EndEdit{.window = 1, .node = 5}));
  Expect(Takes(trees,
               app::SelectCell{.window = 1, .node = 5, .row = 0, .column = 0}));
  const CommitResult result = trees.Commit();
  const GridAnswer *answer = GridAnswerOf(result);
  Expect(answer != nullptr && answer->calls.size() == 4);
  if (answer != nullptr && answer->calls.size() == 4) {
    Expect(answer->calls[0].kind == GridCall::Kind::kSelect);
    Expect(answer->calls[0].cell.row == 2);
    Expect(answer->calls[1].kind == GridCall::Kind::kOpen);
    Expect(answer->calls[1].field == 4 && answer->calls[1].text == "=1");
    Expect(answer->calls[2].kind == GridCall::Kind::kEnd);
    Expect(answer->calls[3].kind == GridCall::Kind::kSelect);
  }
  Expect(answer != nullptr && !answer->set.has_value());
  Expect(trees.Commit().grids.empty());
}

// Covers: file-tracking R39: what the app's grid editor draws is kept in order
// with the grid's other calls.
void TestGridDrawMessagesAreKeptInOrderWithTheGridCalls() {
  SceneTrees trees = WithAGrid();
  Expect(Takes(trees, app::GridDrawPending{.window = 1,
                                           .node = 5,
                                           .present = true,
                                           .by_typing = true,
                                           .in_linked_field = false,
                                           .text = "ab"}));
  Expect(Takes(trees, app::GridDrawCommit{.window = 1,
                                          .node = 5,
                                          .row = 2,
                                          .column = 1,
                                          .after_input = true,
                                          .text = "cd"}));
  Expect(Takes(trees, app::GridDrawPending{.window = 1,
                                           .node = 5,
                                           .present = false,
                                           .by_typing = false,
                                           .in_linked_field = false,
                                           .text = ""}));
  const CommitResult result = trees.Commit();
  const GridAnswer *answer = GridAnswerOf(result);
  Expect(answer != nullptr && answer->calls.size() == 3);
  if (answer != nullptr && answer->calls.size() == 3) {
    Expect(answer->calls[0].kind == GridCall::Kind::kPending);
    Expect(answer->calls[0].present && answer->calls[0].by_typing);
    Expect(!answer->calls[0].in_linked_field && answer->calls[0].text == "ab");
    Expect(answer->calls[1].kind == GridCall::Kind::kCommit);
    Expect(answer->calls[1].cell.row == 2 && answer->calls[1].cell.column == 1);
    Expect(answer->calls[1].after_input && answer->calls[1].text == "cd");
    Expect(answer->calls[2].kind == GridCall::Kind::kPending);
    Expect(!answer->calls[2].present);
  }
}

// Covers: file-tracking R39: a commit text for a cell outside the grid, or a
// draw message for a node that isn't a grid, is a protocol error.
void TestAGridDrawOutsideTheGridIsAProtocolError() {
  SceneTrees trees = WithAGrid();
  Expect(Says(trees, app::GridDrawCommit{.window = 1,
                                         .node = 5,
                                         .row = 10,
                                         .column = 0,
                                         .after_input = false,
                                         .text = "x"}) ==
         "cell 10, 0 is outside the grid");
  Expect(Says(trees, app::GridDrawPending{.window = 1,
                                          .node = 4,
                                          .present = true,
                                          .by_typing = true,
                                          .in_linked_field = false,
                                          .text = "x"}) ==
         "node 4 is of another kind");
}

// Covers: spreadsheet R34, Errors: a call to a cell outside the grid, a field
// that isn't one of the window, or a node that isn't a grid is a protocol
// error.
void TestAGridCallOutsideTheGridOrWithABadFieldIsAProtocolError() {
  SceneTrees trees = WithAGrid();
  Expect(
      Says(trees,
           app::SelectCell{.window = 1, .node = 5, .row = 10, .column = 0}) ==
      "cell 10, 0 is outside the grid");
  Expect(Says(trees,
              app::SelectCell{.window = 1, .node = 5, .row = 0, .column = 5}) ==
         "cell 0, 5 is outside the grid");
  Expect(Says(trees, app::OpenEdit{.window = 1,
                                   .node = 5,
                                   .row = 0,
                                   .column = 0,
                                   .field = 9,
                                   .text = ""}) == "node 9 is not in use");
  Expect(Says(trees, app::OpenEdit{.window = 1,
                                   .node = 5,
                                   .row = 0,
                                   .column = 0,
                                   .field = 0,
                                   .text = ""}) == "node 0 is not a field");
  Expect(Says(trees, app::OpenEdit{.window = 1,
                                   .node = 5,
                                   .row = 0,
                                   .column = 0,
                                   .field = 5,
                                   .text = ""}) == "node 5 is not a field");
  Expect(Says(trees,
              app::SelectCell{.window = 1, .node = 4, .row = 0, .column = 0}) ==
         "node 4 is of another kind");
  Expect(Says(trees, app::EndEdit{.window = 1, .node = 4}) ==
         "node 4 is of another kind");
  Expect(Says(trees, app::OpenEdit{.window = 1,
                                   .node = 4,
                                   .row = 0,
                                   .column = 0,
                                   .field = 4,
                                   .text = ""}) == "node 4 is of another kind");
  Expect(Says(trees, app::EndEdit{.window = 1, .node = 9}) ==
         "node 9 is not in use");
}

// Covers: spreadsheet R34, Limits: each grid call is one of the 4,096 pending
// changes.
void TestEachGridCallIsOnePendingChange() {
  SceneTrees trees = WithAGrid();
  for (int call = 0; call < 4096; ++call) {
    Expect(Takes(trees, app::EndEdit{.window = 1, .node = 5}));
  }
  Expect(Says(trees, app::EndEdit{.window = 1, .node = 5}) ==
         "more than 4096 changes before a commit");
  Expect(Says(trees, CellsOf(5, {{.row = 0, .column = 0, .text = "x"}})) ==
         "more than 4096 changes before a commit");
}

// Covers: spreadsheet R34: the pending and committed copies of a grid share
// its table, which only a commit changes.
void TestTheCopiesOfAGridShareItsTable() {
  SceneTrees trees = WithAGrid();
  const auto *before = GridPropsOf(trees).cells.get();
  Expect(Takes(trees, GridOf(5, 20, 6, 4)));
  Expect(Takes(trees, CellsOf(5, {{.row = 19, .column = 5, .text = "z"}})));
  (void)trees.Commit();
  Expect(GridPropsOf(trees).cells.get() == before);
  Expect(HeldAt(trees, 19, 5) == "z");
}

// Covers: toolkit-parts R27: a `menu` window has its items, no other window
// has any, and the worker builds the menu's tree, which no node message of
// the app may name.
void TestAMenuWindowIsBuiltFromItsItems() {
  SceneTrees trees = ForTheDesktop();
  const app::CreateWindow bare{.window = 1,
                               .title = "t",
                               .width = 100,
                               .height = 28,
                               .min_width = 64,
                               .min_height = 64,
                               .resizable = false,
                               .kind = app::WindowKind::kMenu,
                               .x = 0,
                               .y = 0,
                               .anchor = -1};
  // A menu with no items is refused: its tree is built from them.
  Expect(Says(trees, bare) != "ok");
  app::CreateWindow normal{.window = 1,
                           .title = "t",
                           .width = 100,
                           .height = 80,
                           .min_width = 64,
                           .min_height = 64,
                           .resizable = false};
  normal.count = 1;
  Expect(Says(trees, normal) != "ok");
  Expect(Says(trees, CreateKind(2, app::WindowKind::kMenu, 100, 68)) == "ok");
  (void)trees.Commit();
  Expect(trees.MenuOf(2) != nullptr);
  Expect(trees.Committed(2)->tree.Size() > 4);
  Expect(Says(trees, Add(2, 40, 0)) != "ok");
}

// A menu window `window` whose one item, 5, opens a submenu.
solibre::display::testing::Listed MenuWithSubmenu(std::uint32_t window) {
  const app::CreateWindow menu{.window = window,
                               .title = "t",
                               .width = 100,
                               .height = 68,
                               .min_width = 64,
                               .min_height = 64,
                               .resizable = false,
                               .kind = app::WindowKind::kMenu};
  return {.head = menu, .items = {RecentItem()}};
}

// Covers: file-tracking R29, R36: a menu window may hold submenu items, which
// a pop-up's items may not.
void TestAMenuWindowMayHoldASubmenuItem() {
  SceneTrees trees = ForTheDesktop();
  Expect(Says(trees, MenuWithSubmenu(1)) == "ok");
}

// Covers: file-tracking R29, R36: a submenu's list after a menu window's is
// held by that window's menu.
void TestASubmenuListIsHeldByItsMenuWindow() {
  SceneTrees trees = ForTheDesktop();
  Expect(Says(trees, MenuWithSubmenu(1)) == "ok");
  Expect(Says(trees,
              ItemsBatch(1, 1, 5, 2, {PlainItem(6, "A"), PlainItem(7, "B")})) ==
         "ok");
  Expect(Says(trees, app::MenuItemsEnd{.kind = 1, .target = 1, .list = 5}) ==
         "ok");
  static_cast<void>(trees.Commit());
  const auto items = trees.MenuOf(1)->SubmenuOf(5);
  Expect(items.has_value() && items->size() == 2);
}

// Covers: file-tracking R36: a menu window keeps the window its submenu opens
// in, none when the app reserved none.
void TestAMenuWindowKeepsItsSubmenuWindow() {
  SceneTrees trees = ForTheDesktop();
  auto menu = MenuWithSubmenu(1);
  auto &head = std::get<app::CreateWindow>(menu.head);
  head.submenu_window = 2;
  Expect(Says(trees, menu) == "ok");
  head.window = 3;
  head.submenu_window = -1;
  Expect(Says(trees, menu) == "ok");
  static_cast<void>(trees.Commit());
  Expect(trees.Committed(1)->submenu_window == 2);
  Expect(trees.Committed(3)->submenu_window == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAMenuWindowMayHoldASubmenuItem();
  TestASubmenuListIsHeldByItsMenuWindow();
  TestAMenuWindowKeepsItsSubmenuWindow();
  TestADividerInADisabledBoxDoesNotDivide();
  TestAChoiceInADisabledBoxChangesNothing();
  TestAMenuWindowIsBuiltFromItsItems();
  TestAWindowIsSeenOnlyAfterTheCommitThatCreatesIt();
  TestACreatedWindowIsReportedWithItsTitleAndSizeAndHasItsRoot();
  TestAChangeIsSeenOnlyAfterTheCommit();
  TestATitleIsSeenOnlyAfterTheCommitAndOnlyWhenItChanged();
  TestATitleNeedsAWindowInUseAndANewWindowTakesIt();
  TestAButtonKeepsItsHoverEventsAndASurfaceItsAlpha();
  TestAnAppThatIsNotTheDesktopMakesNormalWindowsOnly();
  TestTheDesktopsWindowsKeepTheirKindAndPlace();
  TestOnlyOneBarOneDockAndThreeMenusAtATime();
  TestADesktopWindowOfNoSizeNeedsAnAnchorAndANormalOneNeedsItsMinimum();
  TestAWindowKeepsItsButtonsAndItsOwner();
  TestAnAppMakesPanelWindowsAndTheDesktopDoesNot();
  TestAPanelWindowHoldsTheMinimumOfANormalOne();
  TestAnOwnerIsTheSendersOwnShownNormalWindow();
  TestTheDesktopNamesNoOwner();
  TestABoxCanBeHiddenAndShownAgain();
  TestAnAnchoredMenuIsFittedAndNamesANodeOfTheBar();
  TestEachAnchorErrorIsAProblem();
  TestAnAnchorWithNoBarShownIsAProblem();
  TestFitSetsTheSizeAndPlaceInBothCopies();
  TestAWindowIdInUseOrAnAppsWindowPast256IsAProblem();
  TestAWindowOverEightThousandDevicePixelsIsAProblem();
  TestTheWindowsOfOneConnectionMayHaveSixtyFourMiDevicePixelsInAll();
  TestANodeThatMovesToAnotherParentChangesWhateverItsOwnProperties();
  TestANodeThatMovesToAParentWithTheSameBoxChangesByItsParentAlone();
  TestANodeRemovedAndAddedAgainUnderItsParentChangesItsStacking();
  TestDroppingThePendingChangesLeavesTheCommittedTrees();
  TestTheDevicePixelLimitIsCheckedAtTheCurrentScaleRoundedHalvesUp();
  TestEveryWindowMessageNeedsAWindowInUse();
  TestDestroyingAWindowRemovesItAtTheCommit();
  TestAWindowCreatedAndDestroyedInOneTransactionLeavesNoTrace();
  TestAWindowDestroyedAndCreatedAgainKeepsTheNewTree();
  TestANodeNeedsAFreeIdAndABoxParentThatIsInUse();
  TestAFailedMessageChangesNothing();
  TestAWindowHolds4096NodesAndTheNodeBeyondItIsAProblem();
  TestATreeIs32DeepBelowItsRoot();
  TestAMessageBeyond4096PendingChangesIsAProblemUntilTheCommit();
  TestAFailedMessageIsNotCountedAmongThePendingChanges();
  TestASetNeedsANodeInUseOfItsKind();
  TestASetReplacesAllTheNodesProperties();
  TestARootBoxKeepsTheContentBoxWhateverTheAppSets();
  TestASurfaceNeedsItsStrideItsBytesAndItsPixels();
  TestASurfaceOutsideOneByOneToTwoThousandAndFortyEightIsAProblem();
  TestASurfaceNeedsItsNodeToBeOneOfItsKind();
  TestASurfaceSentWithoutPixelsKeepsThoseItHolds();
  TestARemovedNodeTakesItsSubtreeAndFreesTheIds();
  TestAnAddedNodeIsReportedAsStructure();
  TestAMovedOrResizedNodeIsReportedAsLayout();
  TestANodeSetToItsOwnValuesOrChangedOnlyInItsRoleIsNotReported();
  TestAChangedFillIsReportedAsPaintAlone();
  TestABoxHiddenAloneIsReportedAsLayout();
  TestAChangedTextIsReportedAsText();
  TestARemovedNodeIsReportedWithEverythingBelowIt();
  TestANodeAddedAndRemovedInOneTransactionIsNotReported();
  TestARemovedAndAddedNodeOfAnotherKindIsReported();
  TestAClipChangeReportsTheClipAndTheNodeBelowIt();
  TestAChangeBelowABoxLeavesItsParentAndSiblingsAlone();
  TestASurfaceChangesWithItsPixelsAndNotWithTheSameOnes();
  TestEachCommitReportsTheWindowsItCreatedByAscendingId();
  TestEachCommitReportsOnlyTheWindowsItChangedByAscendingId();
  TestAMessageThatIsNoChangeOfASceneIsAProblem();
  TestTheMessagesOfATextAreaAreProblemsUntilTheWorkerTakesThem();
  TestASetVariantIsNoChangeOfAScene();
  TestTheNewKindsHoldTheChildrenTheTreeRulesSay();
  TestAListsRowsAreBelowItsRowsAndEachHeldOnce();
  TestBeforePlacesANodeAmongItsSiblings();
  TestBeforeIsNeverSetUnderAList();
  TestAMaximumBelowItsMinimumIsAProblemOnEverySet();
  TestABoxKeepsItsFocusStopAndReportSizeAndAStopOutsideItIsAProblem();
  TestABoxKeepsItsPointerAndFocusPropertiesAndAChangeOfOneShows();
  TestAScrollKeepsItsAxesAndCenteringAndAChangeOfOneShows();
  TestABoxThatTakesPressesOrFocusIsNeverUnderAButton();
  TestAFocusRequestMayNameAFocusableBox();
  TestARoleIsAnAccessibilityRoleOrEmpty();
  TestEveryStringValueIsParsedOnceAndABadOneIsAProblem();
  TestAFieldsTextIsAtMostItsMaxLength();
  TestASetFieldTextIsCheckedAndAppliedAtTheCommit();
  TestASetFieldTextOverTheMaxLengthIsRefusedAndASetFieldMovesTheCaret();
  TestAFieldMayStayOutOfFirstFocus();
  TestAFocusRequestNamesAFieldAndAClearAWindowInUse();
  TestAScrollNamesAListOfTheWindow();
  TestAScrollToNamesAScrollAndANodeInsideIt();
  TestTheLastScrollToOfEachScrollIsReportedWithItsTarget();
  TestTheLastFocusRequestOfACommitWins();
  TestTheLastScrollOfEachListIsReported();
  TestDroppingThePendingChangesDropsTheRequests();
  TestASwitchKeepsItsOnAndEnabledFromTheCommit();
  TestASwitchFollowsTheTreeRulesOfAField();
  TestASetSwitchNeedsANodeOfItsKind();
  TestAFlipsSerialDecidesWhetherASetSwitchSetsOn();
  TestASwitchWithNoFlipTakesASeenOfZeroAndNoOther();
  TestAFlipTakesTheNextSerialAndSurvivesACommit();
  TestANodeIsEnabledUntilItsOwnSettingSaysOtherwise();
  TestANodeIsEnabledInItsWindowOnlyWhenEveryAncestorIs();
  TestAContainersCornersAndEdgesDecodeFromTheirBits();
  TestATextKeepsTheControlItLabels();
  TestAFlipIsInThePendingCopyToo();
  TestAChangedSwitchIsReportedAsPaintAlone();
  TestASwitchTakesTheCommonRules();
  TestAChoiceKeepsItsShapeStateAndEnabledFromTheCommit();
  TestACheckboxFlipsOffOnAndMixedToOn();
  TestOnlyAnEnabledShownChoiceChanges();
  TestAChoiceChangeIsInThePendingCopyToo();
  TestASeenOlderThanTheLatestChangeKeepsTheWorkersState();
  TestChoosingARadioOptionTurnsItsGroupOff();
  TestAnOptionThatIsOnAlreadyChangesNothing();
  TestTheGroupsChangeIsInThePendingCopyToo();
  TestARadioOptionIsNeverMixed();
  TestADividerKeepsItsPropertiesFromTheCommit();
  TestADividerNeedsASiblingBoxPaneAndARange();
  TestDivideSetsTheWidthInBothCopiesWithTheNextSerial();
  TestOnlyAnEnabledShownDividerDividesWithinItsRange();
  TestASeenOlderThanTheLatestDivideKeepsTheWorkersWidth();
  TestAnyNodeKeepsATooltipFromTheCommit();
  TestAnEmptyTextRemovesTheTooltipAndABadOneIsRefused();
  TestATextAreaKeepsItsPropertiesAndAnEmptyTextFromTheCommit();
  TestOnlyATextAreaHasAText();
  TestATextAreaFollowsTheTreeRulesOfAField();
  TestAWindowHoldsFourTextAreas();
  TestEachWindowCountsItsOwnTextAreas();
  TestATextAreaLeavesTheWindowsTextBytesFree();
  TestASetTextAreaNeedsANodeOfItsKind();
  TestATextAreaTakesTheCommonRulesAndParsesItsLook();
  TestAChangedTextAreaIsReportedLikeAField();
  TestASetIsDecidedAtTheCommitAndAnswered();
  TestAWindowCreatedWithASetShowsItsTextAtOnce();
  TestASetNeedsAnAreaAndAText();
  TestAChangeAfterASetInATransactionIsMadeOnTheSetText();
  TestASetOfAnySerialSetsAndNoSetIsStale();
  TestASetOfTheTextAlreadyHeldStillResets();
  TestTheNewestSetOfATransactionIsTheOneDecided();
  TestASetOfAnAreaRemovedBeforeTheCommitIsNotAnswered();
  TestDroppingThePendingChangesDropsAPendingSet();
  TestASetThatCannotBeHeldIsRefusedForMemory();
  TestThePendingAndCommittedTreesShareTheRope();
  TestAnAreaChangeTakesItsSerialAndCaretAndSurvivesACommit();
  TestAChangeOnAnotherTextIsIgnoredAndOneOutsideTheTextIsAProblem();
  TestAChangeThatCannotBeHeldIsRefusedForMemory();
  TestASetCaretTakesBoundariesOfTheText();
  TestATransitionAndAnAnimationAreChangesOfTheNodeInUse();
  TestAnAnimationsEndsAreOfItsPropertysKind();
  TestTheMotionMessagesAreCountedAsChangesBeforeACommit();
  TestAWindowHolds256TransitionsAndRunningAnimations();
  TestAnEndedAnimationLeavesTheAppsReplacementOfItPending();
  TestAnEndedAnimationLeavesTheAppsEqualAnimateAgainPending();
  TestAWindowHolds256KiBOfText();
  TestACreateWindowsMinimumIs64UpToItsSize();
  TestAChangedTransitionedPropertyReportsItsOldValue();
  TestACommitReportsTheAnimationsItStartedAndStopped();
  TestANodeAddedWithAnAnimationReportsItAsStarted();
  TestMenuCallsTakeEffectAtTheCommitAndSetTheAppsSettings();
  TestATransactionValidOnlyAsAWholeIsTaken();
  TestAMenuSetThatBreaksALimitIsAProblemAtTheCommit();
  TestACheckedItemThatIsNotCheckableIsAProblemAtTheCommit();
  TestAMenuIsSetAtTheEndOfItsListAndAnOpenListIsAProblemAtTheCommit();
  TestASubmenuListIsHeldInItsItem();
  TestASubmenuListTheMemoryCannotHoldKeepsTheEntriesLastShown();
  TestASetMenuPastTheCountIsAProblemAndNeverMoreThanEightAreHeld();
  TestDroppingThePendingChangesDropsTheMenuCalls();
  TestAWindowHoldsOneGridAndAGridHoldsNothing();
  TestSetGridKeepsItsSizeLinkedFieldAndClipsAlways();
  TestTheLinkedFieldIsAFieldOfTheWindow();
  TestCellsAreSetAtTheCommitAndAnswered();
  TestSeveralSetsOfATransactionAreOneGroupAnsweredOnce();
  TestACellSetIsCheckedOnReceipt();
  TestAnEmptyTextClearsAHeldCell();
  TestDroppingThePendingChangesDropsTheGroup();
  TestEveryAllocationFailingOnReceiptRefusesTheGroupAndChangesNothing();
  TestTheTableFailingToGrowAtTheCommitRefusesTheGroup();
  TestAShrinkDropsCellsPastTheNewSize();
  TestASetAShrinkPastItAndAGrowthInOneTransaction();
  TestAShrinkOfAFullTableAllocatesNothing();
  TestGridCallsAreCheckedOnReceiptAndKeptInOrder();
  TestAGridCallOutsideTheGridOrWithABadFieldIsAProtocolError();
  TestGridDrawMessagesAreKeptInOrderWithTheGridCalls();
  TestAGridDrawOutsideTheGridIsAProtocolError();
  TestEachGridCallIsOnePendingChange();
  TestTheCopiesOfAGridShareItsTable();
  return check_status();
}
