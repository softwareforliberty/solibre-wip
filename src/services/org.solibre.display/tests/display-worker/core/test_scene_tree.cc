// Covers: scene-workers R24, R32, R60; toolkit-demo R10, R27, R35, R44, R56;
// desktop R22, R49
//
// The scene trees: the rules of Tree rules and the counts of Limits, the
// pending and committed copies, the version 2 properties parsed once, the
// motion messages counted, and what a commit says changed.
#include "core/app_role.h"
#include "core/scene_tree.h"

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
#include "placed.h"
#include "protocol/app.h"
#include "scene/text_rope.h"
#include "scene/values.h"

// The numbers are the spec's limits and the cases' boxes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AppRole;
using solibre::display::AreaAnswer;
using solibre::display::AreaProps;
using solibre::display::BoxProps;
using solibre::display::ChangedWindow;
using solibre::display::CommitResult;
using solibre::display::FieldProps;
using solibre::display::MappedText;
using solibre::display::NewWindow;
using solibre::display::Node;
using solibre::display::NodeChange;
using solibre::display::SceneTrees;
using solibre::display::SurfacePixels;
using solibre::display::SliderProps;
using solibre::display::SwitchProps;
using solibre::display::TextProps;
using solibre::display::Window;
using solibre::display::protocol::app::FromApp;
using solibre::display::protocol::app::NodeKind;
using solibre::display::scene::DefaultRopeAllocator;
using solibre::display::scene::RopeAllocator;
using solibre::display::scene::TextRope;
using solibre::display::testing::Placed;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;

// One of the app's messages, with the fields a case cares about.
FromApp Create(std::uint32_t window, int width = 100, int height = 80,
               std::string title = "t") {
  return app::CreateWindow{window, std::move(title), width, height, 64, 64,
                           true};
}
// A window of the desktop's kinds, at `x`, `y`, anchored to a node of the bar
// when `anchor` isn't -1 (desktop R34, R35).
FromApp CreateKind(std::uint32_t window, app::WindowKind kind, int width,
                   int height, int x = 0, int y = 0, int anchor = -1) {
  return app::CreateWindow{window, "t",  width, height, 64,    64,
                           false,  kind, x,     y,      anchor};
}
FromApp Destroy(std::uint32_t window) { return app::DestroyWindow{window}; }
FromApp Add(std::uint32_t window, std::uint32_t node, std::uint32_t parent,
            NodeKind kind = NodeKind::kBox, std::uint32_t row = 0,
            std::uint32_t before = 0) {
  return app::NodeAdd{window, node, parent, kind, row, before};
}
FromApp Remove(std::uint32_t window, std::uint32_t node) {
  return app::NodeRemove{window, node};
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

// Applies the message, saying whether the trees took it.
bool Takes(SceneTrees &trees, const FromApp &message,
           const SurfacePixels &pixels = {}) {
  return trees.Apply(message, pixels).has_value();
}

// The message's problem, or `ok`.
std::string Says(SceneTrees &trees, const FromApp &message,
                 const SurfacePixels &pixels = {}) {
  const auto done = trees.Apply(message, pixels);
  return done ? "ok" : done.error();
}

// A rope allocator that has no memory.
class FailingAllocator final : public RopeAllocator {
 public:
  void *Allocate(std::size_t /*bytes*/) override { return nullptr; }
  void Deallocate(void * /*memory*/, std::size_t /*bytes*/) override {}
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
  Expect(Takes(trees, app::SetTitle{1, "Documents"}));
  Expect(trees.Committed(1)->title == "t");
  const CommitResult result = trees.Commit();
  using Retitled = std::pair<std::uint32_t, std::string>;
  Expect(result.retitled == std::vector<Retitled>{{1, "Documents"}});
  Expect(trees.Committed(1)->title == "Documents");
  Expect(Takes(trees, app::SetTitle{1, "Documents"}));
  Expect(trees.Commit().retitled.empty());
  Expect(Takes(trees, app::SetTitle{1, "Home"}));
  Expect(Takes(trees, app::SetTitle{1, "t"}));
  Expect(Takes(trees, app::SetTitle{1, "Documents"}));
  Expect(trees.Commit().retitled.empty());
}

// Covers: desktop R54: a title for a window that is not in use is a problem,
// and one set in the transaction that creates a window is the new window's.
void TestATitleNeedsAWindowInUseAndANewWindowTakesIt() {
  SceneTrees trees(1);
  Expect(Says(trees, app::SetTitle{3, "x"}) == "window 3 is not in use");
  Expect(Takes(trees, Create(3)));
  Expect(Takes(trees, app::SetTitle{3, "Home"}));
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

void TestOnlyOneBarOneDockAndTwoMenusAtATime() {
  SceneTrees trees = ForTheDesktop();
  Expect(Says(trees, CreateKind(1, app::WindowKind::kBar, 100, 28)) == "ok");
  Expect(Says(trees, CreateKind(2, app::WindowKind::kBar, 100, 28)) ==
         "more desktop windows of its kind than the limit");
  Expect(Says(trees, CreateKind(3, app::WindowKind::kDock, 100, 68)) == "ok");
  Expect(Says(trees, CreateKind(4, app::WindowKind::kDock, 100, 68)) ==
         "more desktop windows of its kind than the limit");
  Expect(Says(trees, CreateKind(5, app::WindowKind::kMenu, 100, 68)) == "ok");
  Expect(Says(trees, CreateKind(6, app::WindowKind::kMenu, 100, 68)) == "ok");
  Expect(Says(trees, CreateKind(7, app::WindowKind::kMenu, 100, 68)) ==
         "more desktop windows of its kind than the limit");
  // A destroyed one makes room.
  Expect(Says(trees, Destroy(6)) == "ok");
  Expect(Says(trees, CreateKind(7, app::WindowKind::kMenu, 100, 68)) == "ok");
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
  // A pending copy now exists for the shown menu and the bar.
  Expect(Says(trees, Add(2, 1, 0)) == "ok");
  trees.Fit(2, 40, 28, 150, 90);
  const Window &shown = *trees.Committed(2);
  Expect(shown.x == 40 && shown.y == 28);
  Expect(shown.tree.Width() == 150 && shown.tree.Height() == 90);
  (void)trees.Commit();
  const Window &after = *trees.Committed(2);
  Expect(after.x == 40 && after.tree.Width() == 150);
  Expect(after.tree.Size() == 2);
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
         "parent is a text, field, surface or region");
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
  Expect(Says(trees, app::Hello{1, 1}) == "not a change of a scene");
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

app::SetField Field(std::uint32_t node, std::string text, std::uint32_t seen,
                    std::uint16_t max_length = 100) {
  app::SetField message;
  message.window = 1;
  message.node = node;
  message.text = std::move(text);
  message.max_length = max_length;
  message.seen = seen;
  return message;
}

app::Animate Animation(std::uint32_t node, app::Property property,
                       std::string from, std::string to) {
  return app::Animate{1,
                      node,
                      property,
                      std::move(from),
                      std::move(to),
                      "10",
                      app::Easing::kLinear,
                      0,
                      false};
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
         "parent is a text, field, surface or region");
  Expect(Takes(trees, Add(1, 13, 0, NodeKind::kField)));
  Expect(Says(trees, Add(1, 14, 13)) ==
         "parent is a text, field, surface or region");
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

void TestARoleIsAnAccessibilityRoleOrEmpty() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  app::SetBox box = Box(1, 5, 0, 0, 1, 1);
  box.item.role = "group";
  Expect(Takes(trees, box));
  box.item.role = "checkbox";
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

void TestAFieldsTextIsAtMostItsMaxLengthWhenSeenIsTheLatestSerial() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kField)));
  Expect(Takes(trees, Field(5, "abc", 0, 3)));
  Expect(Says(trees, Field(5, "abcd", 0, 3)) ==
         "field text is longer than its max-length");
  // Code points count, not bytes.
  Expect(Takes(trees, Field(5, "\xC3\xA9\xC3\xA9\xC3\xA9", 0, 3)));
  (void)trees.Commit();
  Expect(PropsOf<FieldProps>(trees, 1, 5).text == "\xC3\xA9\xC3\xA9\xC3\xA9");
}

void TestAnEditsSerialDecidesWhetherASetFieldSetsTheText() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kField)));
  Expect(Takes(trees, Field(5, "start", 0)));
  (void)trees.Commit();
  const std::optional<std::uint32_t> first = trees.ApplyEdit(1, 5, "one");
  const std::optional<std::uint32_t> second = trees.ApplyEdit(1, 5, "two");
  Expect(first == 1U && second == 2U);
  Expect(PropsOf<FieldProps>(trees, 1, 5).text == "two");
  // An older seen keeps the text, past a lower max-length too, and applies
  // the other properties.
  app::SetField older = Field(5, "stale", 1, 1);
  older.placeholder = "hint";
  older.container.fill = "accent";
  Expect(Takes(trees, older));
  (void)trees.Commit();
  const auto field = PropsOf<FieldProps>(trees, 1, 5);
  Expect(field.text == "two");
  Expect(field.placeholder == "hint");
  Expect(field.container.fill == "accent");
  Expect(field.max_length == 1);
  // The latest serial sets the text; a newer one is a protocol error.
  Expect(Says(trees, Field(5, "ab", 3)) ==
         "seen is newer than the field's latest edit");
  Expect(Takes(trees, Field(5, "fixed", 2, 10)));
  (void)trees.Commit();
  Expect(PropsOf<FieldProps>(trees, 1, 5).text == "fixed");
  Expect(PropsOf<FieldProps>(trees, 1, 5).serial == 2);
}

void TestAnEditSurvivesACommitOfAnOtherChange() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kField)));
  Expect(Takes(trees, Field(5, "", 0)));
  (void)trees.Commit();
  Expect(trees.ApplyEdit(1, 5, "typed") == 1U);
  Expect(Takes(trees, Add(1, 6, 0)));
  (void)trees.Commit();
  Expect(PropsOf<FieldProps>(trees, 1, 5).text == "typed");
  Expect(trees.ApplyEdit(1, 6, "x") == std::nullopt);
  Expect(trees.ApplyEdit(2, 5, "x") == std::nullopt);
}

// ----- Switches (system-settings R13).

app::SetSwitch Switch(std::uint32_t node, bool on, std::uint32_t seen,
                      bool enabled = true) {
  app::SetSwitch message;
  message.window = 1;
  message.node = node;
  message.on = on;
  message.enabled = enabled;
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
  Expect(props.on && props.enabled && props.serial == 0);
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
         "parent is a text, field, surface or region");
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
  Expect(!props.on && !props.enabled && props.serial == 2);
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
  Expect(!PropsOf<SwitchProps>(trees, 1, 5).enabled);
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

// ----- Sliders, tracked regions and keep-center (image-editor R2, R4, R5).

app::SetSlider Slider(std::uint32_t node, int min, int max, int value,
                      std::uint32_t seen, bool enabled = true) {
  app::SetSlider message;
  message.window = 1;
  message.node = node;
  message.min = min;
  message.max = max;
  message.value = value;
  message.enabled = enabled;
  message.seen = seen;
  return message;
}

// Window 1, shown, with a slider 5 from 0 to 100 at 40, enabled, committed.
SceneTrees WithASlider() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kSlider)));
  Expect(Takes(trees, Slider(5, 0, 100, 40, 0)));
  (void)trees.Commit();
  return trees;
}

// Covers: image-editor R4, R5
void TestASliderKeepsItsRangeValueAndEnabledFromTheCommit() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kSlider)));
  Expect(Takes(trees, Slider(5, -10, 10, 3, 0)));
  Expect(PropsOf<SliderProps>(trees, 1, 5).max != 10);
  (void)trees.Commit();
  const auto props = PropsOf<SliderProps>(trees, 1, 5);
  Expect(props.min == -10 && props.max == 10 && props.value == 3 &&
         props.enabled && props.serial == 0);
  Expect(Shown(trees, 1, 5).kind == NodeKind::kSlider);
}

// Covers: image-editor R4, Scene nodes: a slider's parent rules are a field's.
void TestASliderFollowsTheTreeRulesOfAField() {
  SceneTrees trees = WithEveryContainer();
  Expect(Says(trees, Add(1, 10, 1, NodeKind::kSlider)) ==
         "a control is under a button");
  Expect(Takes(trees, Add(1, 11, 2, NodeKind::kSlider)));
  Expect(Takes(trees, Add(1, 12, 0, NodeKind::kSlider)));
  Expect(Says(trees, Add(1, 13, 12)) ==
         "parent is a text, field, surface or region");
}

// Covers: image-editor R4, Limits: 32 sliders in a window.
void TestAThirtyThirdSliderInAWindowIsAProblem() {
  SceneTrees trees = Shown();
  for (std::uint32_t node = 1; node <= 32; ++node) {
    Expect(Takes(trees, Add(1, node, 0, NodeKind::kSlider)));
  }
  Expect(Says(trees, Add(1, 33, 0, NodeKind::kSlider)) ==
         "more than 32 sliders in a window");
  // A removed slider makes room, in the window's pending count.
  Expect(Takes(trees, Remove(1, 7)));
  Expect(Takes(trees, Add(1, 33, 0, NodeKind::kSlider)));
}

// Covers: image-editor R5
void TestASetSliderNeedsANodeOfItsKind() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(!Takes(trees, Slider(5, 0, 1, 0, 0)));
  Expect(!Takes(trees, Slider(9, 0, 1, 0, 0)));
}

// Covers: image-editor R5: a seen equal to the latest serial sets the value,
// an older one ignores it and applies the rest, a newer one is a problem.
void TestASlidesSerialDecidesWhetherASetSliderSetsTheValue() {
  SceneTrees trees = WithASlider();
  Expect(trees.Slide(1, 5, 50) == 1U);
  Expect(trees.Slide(1, 5, 60) == 2U);
  // An older seen keeps the value and applies the other properties.
  Expect(Takes(trees, Slider(5, 0, 200, 10, 1, false)));
  (void)trees.Commit();
  auto props = PropsOf<SliderProps>(trees, 1, 5);
  Expect(props.value == 60 && props.max == 200 && !props.enabled &&
         props.serial == 2);
  Expect(Says(trees, Slider(5, 0, 200, 10, 3)) ==
         "seen is newer than the slider's latest change");
  Expect(Takes(trees, Slider(5, 0, 200, 10, 2)));
  (void)trees.Commit();
  props = PropsOf<SliderProps>(trees, 1, 5);
  Expect(props.value == 10 && props.serial == 2);
}

// Covers: image-editor R5: a slider with no change has seen 0 and no other.
void TestASliderWithNoChangeTakesASeenOfZeroAndNoOther() {
  SceneTrees trees = WithASlider();
  Expect(Says(trees, Slider(5, 0, 100, 1, 1)) ==
         "seen is newer than the slider's latest change");
  Expect(Takes(trees, Slider(5, 0, 100, 1, 0)));
}

// Covers: image-editor R5: a min not below max is a problem, a value outside
// the range is clamped.
void TestASliderNeedsMinBelowMaxAndClampsItsValue() {
  SceneTrees trees = WithASlider();
  Expect(Says(trees, Slider(5, 5, 5, 5, 0)) == "min is not below max");
  Expect(Says(trees, Slider(5, 6, 5, 5, 0)) == "min is not below max");
  Expect(Takes(trees, Slider(5, 0, 10, 99, 0)));
  Expect(Takes(trees, Slider(5, 0, 10, 99, 0)));
  (void)trees.Commit();
  Expect(PropsOf<SliderProps>(trees, 1, 5).value == 10);
  Expect(Takes(trees, Slider(5, 0, 10, -99, 0)));
  (void)trees.Commit();
  Expect(PropsOf<SliderProps>(trees, 1, 5).value == 0);
}

// Covers: image-editor R5: a narrowed range clamps the value an older seen
// keeps.
void TestANarrowedRangeClampsTheValueAnOlderSeenKeeps() {
  SceneTrees trees = WithASlider();
  Expect(trees.Slide(1, 5, 90) == 1U);
  Expect(Takes(trees, Slider(5, 0, 50, 0, 0)));
  (void)trees.Commit();
  Expect(PropsOf<SliderProps>(trees, 1, 5).value == 50);
}

// Covers: image-editor R4: a change is numbered from 1, clamped, and changes
// both copies, so a commit never loses it; no change is no serial.
void TestASlideTakesTheNextSerialAndSurvivesACommit() {
  SceneTrees trees = WithASlider();
  Expect(Takes(trees, Add(1, 6, 0)));
  Expect(Takes(trees, Slider(5, 0, 100, 40, 0, false)));
  Expect(trees.Slide(1, 5, 400) == 1U);
  Expect(PropsOf<SliderProps>(trees, 1, 5).value == 100);
  (void)trees.Commit();
  Expect(PropsOf<SliderProps>(trees, 1, 5).value == 100);
  Expect(!PropsOf<SliderProps>(trees, 1, 5).enabled);
  Expect(trees.Slide(1, 5, 100) == std::nullopt);
  Expect(trees.Slide(1, 5, 7) == 2U);
  Expect(trees.Slide(1, 6, 7) == std::nullopt);
  Expect(trees.Slide(1, 9, 7) == std::nullopt);
  Expect(trees.Slide(2, 5, 7) == std::nullopt);
}

// Covers: image-editor R4: a changed value is a change of paint alone.
void TestAChangedSliderIsReportedAsPaintAlone() {
  SceneTrees trees = WithASlider();
  Expect(Takes(trees, Slider(5, 0, 100, 40, 0)));
  Expect(trees.Commit().changed.empty());
  Expect(Takes(trees, Slider(5, 0, 100, 41, 0)));
  const CommitResult moved = trees.Commit();
  const NodeChange *change = NodeOf(moved, 1, 5);
  Expect(change != nullptr && change->paint && !change->layout &&
         !change->text);
}

// Covers: image-editor R2: a region's `track` is kept from the commit.
void TestARegionKeepsItsTrackFromTheCommit() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kRegion)));
  app::SetRegion tracked = Region(1, 5);
  tracked.track = true;
  Expect(Takes(trees, tracked));
  Expect(!PropsOf<solibre::display::RegionProps>(trees, 1, 5).track);
  (void)trees.Commit();
  Expect(PropsOf<solibre::display::RegionProps>(trees, 1, 5).track);
  Expect(Takes(trees, Region(1, 5)));
  (void)trees.Commit();
  Expect(!PropsOf<solibre::display::RegionProps>(trees, 1, 5).track);
}

// Covers: image-editor R21: a scroll's `keep-center` is kept from the commit.
void TestAScrollKeepsItsKeepCenterFromTheCommit() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kScroll)));
  app::SetScroll scroll;
  scroll.window = 1;
  scroll.node = 5;
  scroll.keep_center = true;
  Expect(Takes(trees, scroll));
  (void)trees.Commit();
  Expect(PropsOf<solibre::display::ScrollProps>(trees, 1, 5).keep_center);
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

// ----- Text areas (text-editor R2, R4).

app::SetTextArea Area(std::uint32_t node, std::string font = "mono",
                      bool enabled = true) {
  app::SetTextArea message;
  message.window = 1;
  message.node = node;
  message.font = std::move(font);
  message.colour = "text";
  message.enabled = enabled;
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
  Expect(area.enabled);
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
         "parent is a text, field, surface or region");
  Expect(Says(trees, Add(1, 12, 11, NodeKind::kTextArea)) ==
         "parent is a text, field, surface or region");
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
  return MappedText{std::move(keeper), bytes};
}

TextRope RopeOf(std::string_view text) {
  auto made = TextRope::FromBytes(text);
  Expect(made.has_value());
  return made.value_or(TextRope());
}

std::string FlatOf(const TextRope &rope) {
  std::string flat;
  rope.ForEachChunk(0, rope.Size(),
                    [&flat](std::string_view piece) { flat += piece; });
  return flat;
}

// A set of the area 5 of window 1, which has seen `seen`.
app::SetAreaText SetOf(std::uint32_t seen, std::uint32_t node = 5) {
  app::SetAreaText message;
  message.window = 1;
  message.node = node;
  message.seen = seen;
  return message;
}

// Whether the trees take a set of area 5 to `text`.
bool SetsTo(SceneTrees &trees, const std::string &text, std::uint32_t seen) {
  return trees.Apply(SetOf(seen), {}, Mapped(text)).has_value();
}

std::string SetSays(SceneTrees &trees, const std::string &text,
                    std::uint32_t seen, std::uint32_t node = 5) {
  const auto done = trees.Apply(SetOf(seen, node), {}, Mapped(text));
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
  // A set takes no serial.
  Expect(PropsOf<AreaProps>(trees, 1, 5).serial == 0U);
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

// Covers: text-editor R10: a node of its kind, text that is text, a seen not
// newer than the serial.
void TestASetNeedsAnAreaAndATextAndASeenNotNewer() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kField)));
  Expect(SetSays(trees, "x", 0) == "node 5 is of another kind");
  Expect(SetSays(trees, "x", 0, 9) == "node 9 is not in use");
  Expect(Takes(trees, Add(1, 6, 0, NodeKind::kTextArea)));
  Expect(SetSays(trees, std::string("a\0b", 3), 0, 6) ==
         "the text is not text");
  Expect(SetSays(trees, "a\xFF", 0, 6) == "the text is not text");
  Expect(SetSays(trees, "x", 1, 6) ==
         "seen is newer than the text area's latest edit");
  Expect(SetSays(trees, "ok", 0, 6) == "ok");
  Expect(SetSays(trees, "", 0, 6) == "ok");
}

// Covers: text-editor R10: an edit between a set's arrival and its commit
// makes it stale, and the edit stays.
void TestAnEditBetweenASetAndItsCommitMakesItStale() {
  SceneTrees trees = WithAnArea();
  Expect(SetsTo(trees, "set", 0));
  Expect(trees.ApplyAreaEdit(1, 5, RopeOf("typed")) == 1U);
  const CommitResult result = trees.Commit();
  const AreaAnswer *answer = AnswerOf(result, 5);
  Expect(answer != nullptr && answer->refusal == app::AreaRefusal::kStale);
  Expect(FlatOf(trees.Text(1, 5)) == "typed");
  Expect(PropsOf<AreaProps>(trees, 1, 5).serial == 1U);
  Expect(NodeOf(result, 1, 5) == nullptr || !NodeOf(result, 1, 5)->text);
}

// Covers: text-editor R10: a set that has seen the latest edit sets.
void TestASetThatHasSeenTheLatestEditSetsAndAnOlderOneIsStale() {
  SceneTrees trees = WithAnArea();
  Expect(trees.ApplyAreaEdit(1, 5, RopeOf("a")) == 1U);
  Expect(trees.ApplyAreaEdit(1, 5, RopeOf("ab")) == 2U);
  Expect(SetsTo(trees, "new", 2));
  Expect(AnswerOf(trees.Commit(), 5)->refusal == std::nullopt);
  Expect(FlatOf(trees.Text(1, 5)) == "new");
  Expect(SetsTo(trees, "older", 1));
  const CommitResult stale = trees.Commit();
  Expect(AnswerOf(stale, 5)->refusal == app::AreaRefusal::kStale);
  Expect(FlatOf(trees.Text(1, 5)) == "new");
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

// Covers: text-editor R10: the newest set of a transaction is the one decided.
void TestTheNewestSetOfATransactionIsTheOneDecided() {
  SceneTrees trees = WithAnArea();
  Expect(SetsTo(trees, "one", 0));
  Expect(SetsTo(trees, "two", 0));
  const CommitResult result = trees.Commit();
  Expect(FlatOf(trees.Text(1, 5)) == "two");
  Expect(result.areas.size() == 1U);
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

// Covers: text-editor R9: an edit's serial is the next, in both copies, and
// survives commits; a node that is no area has none.
void TestAnAreaEditTakesTheNextSerialAndSurvivesACommit() {
  SceneTrees trees = WithAnArea();
  Expect(trees.ApplyAreaEdit(1, 5, RopeOf("typed")) == 1U);
  Expect(Takes(trees, Add(1, 6, 0)));
  (void)trees.Commit();
  Expect(FlatOf(trees.Text(1, 5)) == "typed");
  Expect(trees.ApplyAreaEdit(1, 5, RopeOf("typed!")) == 2U);
  Expect(trees.ApplyAreaEdit(1, 6, RopeOf("x")) == std::nullopt);
  Expect(trees.ApplyAreaEdit(2, 5, RopeOf("x")) == std::nullopt);
  // The edit is in the pending copy too: a set that has seen it sets.
  Expect(SetsTo(trees, "set", 2));
  Expect(AnswerOf(trees.Commit(), 5)->refusal == std::nullopt);
}

void TestATransitionAndAnAnimationAreChangesOfTheNodeInUse() {
  SceneTrees trees = Shown();
  Expect(Says(trees, app::SetTransition{2, 0, app::Property::kFill, "10",
                                        app::Easing::kLinear}) ==
         "window 2 is not in use");
  Expect(Says(trees, app::SetTransition{1, 9, app::Property::kFill, "10",
                                        app::Easing::kLinear}) ==
         "node 9 is not in use");
  Expect(Says(trees, app::StopAnimation{1, 9, app::Property::kFill}) ==
         "node 9 is not in use");
  Expect(Says(trees, Animation(9, app::Property::kFill, "", "")) ==
         "node 9 is not in use");
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(
      Takes(trees, app::SetTransition{1, 5, app::Property::kFill,
                                      "motion.state", app::Easing::kEaseOut}));
  Expect(Says(trees, app::SetTransition{1, 5, app::Property::kFill, "10001",
                                        app::Easing::kLinear}) != "ok");
  // Nothing takes effect before the commit.
  Expect(Shown(trees, 1, 5).transitions.empty());
  (void)trees.Commit();
  Expect(Shown(trees, 1, 5).transitions.size() == 1);
  Expect(
      Shown(trees, 1, 5).transitions.at(app::Property::kFill).duration.name ==
      "motion.state");
  // A duration of 0 removes it.
  Expect(Takes(trees, app::SetTransition{1, 5, app::Property::kFill, "0",
                                         app::Easing::kLinear}));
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
  Expect(Takes(trees, app::StopAnimation{1, 5, app::Property::kOpacity}));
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
  Expect(Says(trees, app::StopAnimation{1, 5, app::Property::kFill}) ==
         "more than 4096 changes before a commit");
  (void)trees.Commit();
  Expect(Takes(trees, app::StopAnimation{1, 5, app::Property::kFill}));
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
      Expect(Takes(trees, app::SetTransition{1, node, property, "10",
                                             app::Easing::kLinear}));
      ++held;
    }
  }
  Expect(held == 256);
  // Replacing one adds none; another is over the limit.
  Expect(Takes(trees, app::SetTransition{1, 1, app::Property::kFill, "20",
                                         app::Easing::kLinear}));
  Expect(Says(trees, app::SetTransition{1, 2, app::Property::kOffset, "10",
                                        app::Easing::kLinear}) == "ok");
  Expect(Says(trees, Animation(52, app::Property::kOffset, "0 0", "1 1")) ==
         "more than 256 transitions and animations in a window");
  // Removing one makes room, and so does an animation that ended.
  Expect(Takes(trees, app::SetTransition{1, 1, app::Property::kFill, "0",
                                         app::Easing::kLinear}));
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
  app::CreateWindow window{1, "t", 200, 100, 64, 100, true};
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
  Expect(Takes(trees, app::SetTransition{1, 5, app::Property::kFill, "10",
                                         app::Easing::kLinear}));
  Expect(Takes(trees, app::SetTransition{1, 5, app::Property::kOpacity, "10",
                                         app::Easing::kLinear}));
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
  Expect(Takes(trees, app::StopAnimation{1, 5, app::Property::kFill}));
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
FromApp MenuOf(std::uint32_t menu, std::uint32_t item,
               const std::string &shortcut = "") {
  return app::SetMenu{
      menu, "Menu", {app::MenuItem{item, "Item", true, shortcut}}};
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
    const auto applied = trees.Apply(MenuOf(call, call + 1));
    Expect(applied.has_value() == (call < 8));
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

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAWindowIsSeenOnlyAfterTheCommitThatCreatesIt();
  TestACreatedWindowIsReportedWithItsTitleAndSizeAndHasItsRoot();
  TestAChangeIsSeenOnlyAfterTheCommit();
  TestATitleIsSeenOnlyAfterTheCommitAndOnlyWhenItChanged();
  TestATitleNeedsAWindowInUseAndANewWindowTakesIt();
  TestAButtonKeepsItsHoverEventsAndASurfaceItsAlpha();
  TestAnAppThatIsNotTheDesktopMakesNormalWindowsOnly();
  TestTheDesktopsWindowsKeepTheirKindAndPlace();
  TestOnlyOneBarOneDockAndTwoMenusAtATime();
  TestADesktopWindowOfNoSizeNeedsAnAnchorAndANormalOneNeedsItsMinimum();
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
  TestARemovedNodeTakesItsSubtreeAndFreesTheIds();
  TestAnAddedNodeIsReportedAsStructure();
  TestAMovedOrResizedNodeIsReportedAsLayout();
  TestANodeSetToItsOwnValuesOrChangedOnlyInItsRoleIsNotReported();
  TestAChangedFillIsReportedAsPaintAlone();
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
  TestARoleIsAnAccessibilityRoleOrEmpty();
  TestEveryStringValueIsParsedOnceAndABadOneIsAProblem();
  TestAFieldsTextIsAtMostItsMaxLengthWhenSeenIsTheLatestSerial();
  TestAnEditsSerialDecidesWhetherASetFieldSetsTheText();
  TestAnEditSurvivesACommitOfAnOtherChange();
  TestASwitchKeepsItsOnAndEnabledFromTheCommit();
  TestASwitchFollowsTheTreeRulesOfAField();
  TestASetSwitchNeedsANodeOfItsKind();
  TestAFlipsSerialDecidesWhetherASetSwitchSetsOn();
  TestASwitchWithNoFlipTakesASeenOfZeroAndNoOther();
  TestASliderKeepsItsRangeValueAndEnabledFromTheCommit();
  TestASliderFollowsTheTreeRulesOfAField();
  TestAThirtyThirdSliderInAWindowIsAProblem();
  TestASetSliderNeedsANodeOfItsKind();
  TestASlidesSerialDecidesWhetherASetSliderSetsTheValue();
  TestASliderWithNoChangeTakesASeenOfZeroAndNoOther();
  TestASliderNeedsMinBelowMaxAndClampsItsValue();
  TestANarrowedRangeClampsTheValueAnOlderSeenKeeps();
  TestASlideTakesTheNextSerialAndSurvivesACommit();
  TestAChangedSliderIsReportedAsPaintAlone();
  TestARegionKeepsItsTrackFromTheCommit();
  TestAScrollKeepsItsKeepCenterFromTheCommit();
  TestAFlipTakesTheNextSerialAndSurvivesACommit();
  TestAFlipIsInThePendingCopyToo();
  TestAChangedSwitchIsReportedAsPaintAlone();
  TestASwitchTakesTheCommonRules();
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
  TestASetNeedsAnAreaAndATextAndASeenNotNewer();
  TestAnEditBetweenASetAndItsCommitMakesItStale();
  TestASetThatHasSeenTheLatestEditSetsAndAnOlderOneIsStale();
  TestASetOfTheTextAlreadyHeldStillResets();
  TestTheNewestSetOfATransactionIsTheOneDecided();
  TestASetOfAnAreaRemovedBeforeTheCommitIsNotAnswered();
  TestDroppingThePendingChangesDropsAPendingSet();
  TestASetThatCannotBeHeldIsRefusedForMemory();
  TestThePendingAndCommittedTreesShareTheRope();
  TestAnAreaEditTakesTheNextSerialAndSurvivesACommit();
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
  TestASetMenuPastTheCountIsAProblemAndNeverMoreThanEightAreHeld();
  TestDroppingThePendingChangesDropsTheMenuCalls();
  return check_status();
}
