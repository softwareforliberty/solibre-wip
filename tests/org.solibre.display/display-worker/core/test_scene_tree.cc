// Covers: scene-workers R24, R32, R60
//
// The scene trees: the rules of Tree rules and the counts of Limits, the
// pending and committed copies, and what a commit says changed.
#include "core/scene_tree.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../support/check.h"
#include "../../expect.h"
#include "drawing/geometry.h"
#include "protocol/app.h"

// The numbers are the spec's limits and the cases' boxes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::ChangedWindow;
using solibre::display::CommitResult;
using solibre::display::NewWindow;
using solibre::display::Node;
using solibre::display::NodeChange;
using solibre::display::PixelRect;
using solibre::display::SceneTrees;
using solibre::display::SurfacePixels;
using solibre::display::UnitRect;
using solibre::display::Window;
using solibre::display::protocol::app::FromApp;
using solibre::display::protocol::app::NodeKind;
using solibre::display::testing::Expect;
namespace app = solibre::display::protocol::app;

// One of the app's messages, with the fields a case cares about.
FromApp Create(std::uint32_t window, int width = 100, int height = 80,
               std::string title = "t") {
  return app::CreateWindow{window, std::move(title), width, height};
}
FromApp Destroy(std::uint32_t window) { return app::DestroyWindow{window}; }
FromApp Add(std::uint32_t window, std::uint32_t node, std::uint32_t parent,
            NodeKind kind = NodeKind::kBox) {
  return app::NodeAdd{window, node, parent, kind};
}
FromApp Remove(std::uint32_t window, std::uint32_t node) {
  return app::NodeRemove{window, node};
}
app::SetBox Box(std::uint32_t window, std::uint32_t node, int x, int y, int w,
                int h, bool clip = false) {
  app::SetBox box;
  box.window = window;
  box.node = node;
  box.x = x;
  box.y = y;
  box.width = w;
  box.height = h;
  box.clip = clip;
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

// Where a node was and where it is, in a commit's result: empty boxes for a
// node it doesn't report, so a case reads them without a branch.
UnitRect WasBox(const CommitResult &result, std::uint32_t window,
                std::uint32_t node) {
  const NodeChange *change = NodeOf(result, window, node);
  return change == nullptr ? UnitRect{} : change->old_box;
}
UnitRect IsBox(const CommitResult &result, std::uint32_t window,
               std::uint32_t node) {
  const NodeChange *change = NodeOf(result, window, node);
  return change == nullptr ? UnitRect{} : change->new_box;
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

// A set-surface message of the given pixel size and stride, which carries
// `bytes` bytes.
FromApp Surface(std::uint32_t node, std::uint32_t pixel_width,
                std::uint32_t pixel_height, std::uint32_t stride,
                std::uint32_t bytes) {
  app::SetSurface message;
  message.window = 1;
  message.node = node;
  message.width = 10;
  message.height = 10;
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
  Expect(Takes(trees, app::SetText{1, 6, 1, 2, 3, 4, "", "", "t", "", "",
                                   app::TextAlign::kStart}));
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
  const Window &shown = *trees.Committed(7);
  Expect(shown.title == "Notes");
  Expect(shown.tree.Width() == 120);
  Expect(shown.tree.Height() == 90);
  // Node 0 is the content box, and the only node.
  Expect(shown.tree.Size() == 1);
  Expect(shown.tree.BoxOf(0) == (UnitRect{0, 0, 120, 90}));
}

void TestAChangeIsSeenOnlyAfterTheCommit() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(Takes(trees, Box(1, 5, 1, 2, 30, 40)));
  Expect(!Has(trees, 1, 5));
  (void)trees.Commit();
  Expect(Has(trees, 1, 5));
  Expect(Shown(trees, 1, 5).width == 30);
  Expect(Shown(trees, 1, 5).parent == 0);
  Expect(Shown(trees, 1, 0).children.size() == 1);
}

void TestAWindowIdInUseOrAnAppsNinthWindowIsAProblem() {
  SceneTrees trees(1);
  Expect(Takes(trees, Create(1)));
  Expect(Says(trees, Create(1)) == "window 1 is in use");
  for (std::uint32_t id = 2; id <= 8; ++id) {
    Expect(Takes(trees, Create(id)));
  }
  Expect(Says(trees, Create(9)) == "more than 8 windows");
  // A destroyed one makes room.
  Expect(Takes(trees, Destroy(3)));
  Expect(Takes(trees, Create(9)));
  Expect(Says(trees, Create(3)) == "more than 8 windows");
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

void TestANodeThatMovesToAnotherParentChangesWhateverItsOwnProperties() {
  SceneTrees trees(1);
  Expect(Takes(trees, Create(1)));
  Expect(Takes(trees, Add(1, 1, 0)));
  Expect(Takes(trees, Box(1, 1, 0, 0, 30, 30)));
  Expect(Takes(trees, Add(1, 2, 0)));
  Expect(Takes(trees, Box(1, 2, 50, 40, 20, 20)));
  Expect(Takes(trees, Add(1, 5, 1)));
  Expect(Takes(trees, Box(1, 5, 0, 0, 10, 10)));
  (void)trees.Commit();
  // The same node, with the same properties, under the other box.
  Expect(Takes(trees, Remove(1, 5)));
  Expect(Takes(trees, Add(1, 5, 2)));
  Expect(Takes(trees, Box(1, 5, 0, 0, 10, 10)));
  const CommitResult result = trees.Commit();
  const NodeChange *change = NodeOf(result, 1, 5);
  Expect(change != nullptr);
  if (change != nullptr) {
    Expect(change->old_box == (UnitRect{0, 0, 10, 10}));
    Expect(change->new_box == (UnitRect{50, 40, 10, 10}));
  }
}

// Both parents have the same box, the node is the first child of each and
// draws the same: only its parent differs, which is a change all the same.
void TestANodeThatMovesToAParentWithTheSameBoxChangesByItsParentAlone() {
  SceneTrees trees(1);
  Expect(Takes(trees, Create(1)));
  Expect(Takes(trees, Add(1, 1, 0)));
  Expect(Takes(trees, Box(1, 1, 0, 0, 30, 30)));
  Expect(Takes(trees, Add(1, 2, 0)));
  Expect(Takes(trees, Box(1, 2, 0, 0, 30, 30)));
  Expect(Takes(trees, Add(1, 5, 1)));
  Expect(Takes(trees, Box(1, 5, 0, 0, 10, 10)));
  (void)trees.Commit();
  Expect(Takes(trees, Remove(1, 5)));
  Expect(Takes(trees, Add(1, 5, 2)));
  Expect(Takes(trees, Box(1, 5, 0, 0, 10, 10)));
  const CommitResult result = trees.Commit();
  const NodeChange *change = NodeOf(result, 1, 5);
  Expect(change != nullptr);
  if (change != nullptr) {
    Expect(change->old_box == change->new_box);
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
  Expect(Shown(trees, 1, 0).width == 200);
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
  Expect(Says(trees, Add(1, 8, 7)) == "node 7 is not a box");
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
  Expect(Says(trees, Add(1, 4096, 0)) == "more than 4096 nodes in window 1");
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
  Expect(Says(trees, Add(1, 33, 32)) == "node 33 is deeper than 32");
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
  first.x = 3;
  first.width = 50;
  first.role = "r";
  first.font = "font.body";
  first.align = app::TextAlign::kCentre;
  Expect(Takes(trees, first));
  Expect(Takes(trees, Text(1, 5, "second")));
  (void)trees.Commit();
  Expect(Shown(trees, 1, 5).text == "second");
  Expect(Shown(trees, 1, 5).x == 0);
  Expect(Shown(trees, 1, 5).width == 0);
  Expect(Shown(trees, 1, 5).role.empty());
  Expect(Shown(trees, 1, 5).font.empty());
  Expect(Shown(trees, 1, 5).align == app::TextAlign::kStart);
}

void TestARootBoxKeepsTheContentBoxWhateverTheAppSets() {
  SceneTrees trees = Shown();
  app::SetBox root = Box(1, 0, 7, 8, 9, 10, true);
  root.fill = "window";
  Expect(Takes(trees, root));
  (void)trees.Commit();
  Expect(Shown(trees, 1, 0).fill == "window");
  Expect(Shown(trees, 1, 0).clip);
  Expect(Shown(trees, 1, 0).x == 0);
  Expect(Shown(trees, 1, 0).y == 0);
  Expect(Shown(trees, 1, 0).width == 100);
  Expect(Shown(trees, 1, 0).height == 80);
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
  Expect(Shown(trees, 1, 5).pixel_width == 3);
  Expect(Shown(trees, 1, 5).pixel_height == 2);
  Expect(Shown(trees, 1, 5).pixels != nullptr);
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

void TestAnAddedNodeIsReportedWithItsAbsoluteBox() {
  SceneTrees trees = WithABox();
  Expect(Takes(trees, Add(1, 6, 5, NodeKind::kText)));
  const CommitResult result = trees.Commit();
  // The window was shown already, so its nodes are reported; the root, whose
  // own drawing is the same, is not.
  Expect(result.created.empty());
  Expect(result.changed.size() == 1);
  Expect(NodesChanged(result, 1) == 2);
  Expect(WasBox(result, 1, 5).Empty());
  Expect(IsBox(result, 1, 5) == (UnitRect{10, 20, 50, 40}));
  // A node with no size yet sits at its parent's offset.
  Expect(IsBox(result, 1, 6) == (UnitRect{10, 20, 0, 0}));
}

void TestAMovedNodeIsReportedWhereItWasAndWhereItIs() {
  SceneTrees trees = WithABox();
  Expect(Takes(trees, Add(1, 6, 5, NodeKind::kText)));
  (void)trees.Commit();
  // The text node is at its parent's offset plus its own.
  Expect(Takes(trees, app::SetText{1, 6, 3, 4, 20, 10, "", "", "x", "", "",
                                   app::TextAlign::kStart}));
  const CommitResult result = trees.Commit();
  Expect(WasBox(result, 1, 6) == (UnitRect{10, 20, 0, 0}));
  Expect(IsBox(result, 1, 6) == (UnitRect{13, 24, 20, 10}));
}

void TestANodeSetToItsOwnValuesOrChangedOnlyInItsRoleIsNotReported() {
  SceneTrees trees = WithABox();
  (void)trees.Commit();
  Expect(Takes(trees, Box(1, 5, 10, 20, 50, 40)));
  app::SetBox relabelled = Box(1, 5, 10, 20, 50, 40);
  relabelled.role = "button";
  relabelled.label = "OK";
  Expect(Takes(trees, relabelled));
  Expect(trees.Commit().changed.empty());
}

void TestAChangedFillIsReportedWithTheSameBoxTwice() {
  SceneTrees trees = WithABox();
  (void)trees.Commit();
  app::SetBox filled = Box(1, 5, 10, 20, 50, 40);
  filled.fill = "accent";
  Expect(Takes(trees, filled));
  const CommitResult result = trees.Commit();
  Expect(NodesChanged(result, 1) == 1);
  Expect(WasBox(result, 1, 5) == (UnitRect{10, 20, 50, 40}));
  Expect(IsBox(result, 1, 5) == (UnitRect{10, 20, 50, 40}));
}

void TestARemovedNodeIsReportedWithItsOldBoxAndEverythingBelowIt() {
  SceneTrees trees = WithABox();
  Expect(Takes(trees, Add(1, 6, 5)));
  Expect(Takes(trees, Box(1, 6, 1, 2, 3, 4)));
  (void)trees.Commit();
  Expect(Takes(trees, Remove(1, 5)));
  const CommitResult result = trees.Commit();
  Expect(WasBox(result, 1, 5) == (UnitRect{10, 20, 50, 40}));
  Expect(IsBox(result, 1, 5).Empty());
  Expect(WasBox(result, 1, 6) == (UnitRect{11, 22, 3, 4}));
  Expect(IsBox(result, 1, 6).Empty());
  // The root's children changed, but its drawing did not.
  Expect(NodeOf(result, 1, 0) == nullptr);
}

void TestANodeAddedAndRemovedInOneTransactionIsNotReported() {
  SceneTrees trees = Shown();
  Expect(Takes(trees, Add(1, 5, 0)));
  Expect(Takes(trees, Remove(1, 5)));
  Expect(trees.Commit().changed.empty());
}

void TestARemovedAndAddedNodeOfAnotherKindIsReportedWithBothBoxes() {
  SceneTrees trees = WithABox();
  (void)trees.Commit();
  Expect(Takes(trees, Remove(1, 5)));
  Expect(Takes(trees, Add(1, 5, 0, NodeKind::kText)));
  Expect(Takes(trees, app::SetText{1, 5, 60, 5, 8, 9, "", "", "t", "", "",
                                   app::TextAlign::kStart}));
  const CommitResult result = trees.Commit();
  Expect(WasBox(result, 1, 5) == (UnitRect{10, 20, 50, 40}));
  Expect(IsBox(result, 1, 5) == (UnitRect{60, 5, 8, 9}));
  Expect(Shown(trees, 1, 5).kind == NodeKind::kText);
}

void TestMovingABoxReportsEverythingBelowItAtItsOldAndNewPlace() {
  SceneTrees trees = WithABoxHoldingAText();
  Expect(Takes(trees, Box(1, 5, 30, 20, 50, 40)));
  const CommitResult result = trees.Commit();
  Expect(NodesChanged(result, 1) == 2);
  Expect(WasBox(result, 1, 6) == (UnitRect{11, 22, 3, 4}));
  Expect(IsBox(result, 1, 6) == (UnitRect{31, 22, 3, 4}));
}

void TestAClipChangeReportsTheSubtreesBoxes() {
  SceneTrees trees = WithABoxHoldingAText();
  Expect(Takes(trees, Box(1, 5, 10, 20, 50, 40, true)));
  const CommitResult result = trees.Commit();
  Expect(NodesChanged(result, 1) == 2);
  Expect(WasBox(result, 1, 6) == (UnitRect{11, 22, 3, 4}));
  Expect(IsBox(result, 1, 6) == (UnitRect{11, 22, 3, 4}));
}

void TestResizingAPlainBoxReportsOnlyItself() {
  SceneTrees trees = WithABoxHoldingAText();
  Expect(Takes(trees, Box(1, 5, 10, 20, 70, 40)));
  Expect(NodesChanged(trees.Commit(), 1) == 1);
}

void TestResizingAClippingBoxReportsTheSubtree() {
  SceneTrees trees = WithABoxHoldingAText();
  Expect(Takes(trees, Box(1, 5, 10, 20, 50, 40, true)));
  (void)trees.Commit();
  Expect(Takes(trees, Box(1, 5, 10, 20, 90, 40, true)));
  Expect(NodesChanged(trees.Commit(), 1) == 2);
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

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAWindowIsSeenOnlyAfterTheCommitThatCreatesIt();
  TestACreatedWindowIsReportedWithItsTitleAndSizeAndHasItsRoot();
  TestAChangeIsSeenOnlyAfterTheCommit();
  TestAWindowIdInUseOrAnAppsNinthWindowIsAProblem();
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
  TestAnAddedNodeIsReportedWithItsAbsoluteBox();
  TestAMovedNodeIsReportedWhereItWasAndWhereItIs();
  TestANodeSetToItsOwnValuesOrChangedOnlyInItsRoleIsNotReported();
  TestAChangedFillIsReportedWithTheSameBoxTwice();
  TestARemovedNodeIsReportedWithItsOldBoxAndEverythingBelowIt();
  TestANodeAddedAndRemovedInOneTransactionIsNotReported();
  TestARemovedAndAddedNodeOfAnotherKindIsReportedWithBothBoxes();
  TestMovingABoxReportsEverythingBelowItAtItsOldAndNewPlace();
  TestAClipChangeReportsTheSubtreesBoxes();
  TestResizingAPlainBoxReportsOnlyItself();
  TestResizingAClippingBoxReportsTheSubtree();
  TestAChangeBelowABoxLeavesItsParentAndSiblingsAlone();
  TestASurfaceChangesWithItsPixelsAndNotWithTheSameOnes();
  TestEachCommitReportsTheWindowsItCreatedByAscendingId();
  TestEachCommitReportsOnlyTheWindowsItChangedByAscendingId();
  TestAMessageThatIsNoChangeOfASceneIsAProblem();
  return check_status();
}
