// The worker's scene trees: one tree per window with a pending copy that the
// app's messages change and a committed copy that is drawn (R24), the rules
// of [Tree rules] and the counts of [Limits]. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SCENE_TREE_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SCENE_TREE_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "drawing/geometry.h"
#include "protocol/app.h"

namespace solibre::display {

using WindowId = std::uint32_t;
using NodeId = std::uint32_t;

/// A box in logical units, from a window's content box's top-left.
using UnitRect = PixelRect;

/// A surface's pixels, `pixel_width` by `pixel_height` with no padding, which
/// the worker copied out of the app's memfd.
using SurfacePixels = std::shared_ptr<const std::vector<std::uint32_t>>;

/// A node of any kind. Only the properties of its kind are used; the rest stay
/// at their starting values ([Scene nodes]).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the tree's owner and the drawing read.
struct Node {
  protocol::app::NodeKind kind = protocol::app::NodeKind::kBox;
  NodeId parent = 0;
  /// Relative to the parent's top-left.
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
  std::string role;
  std::string label;
  // A box.
  std::string fill;
  std::string border;
  std::uint8_t border_width = 0;
  std::string radius;
  bool clip = false;
  // Text.
  std::string text;
  std::string font;
  std::string colour;
  protocol::app::TextAlign align = protocol::app::TextAlign::kStart;
  // A surface.
  SurfacePixels pixels;
  int pixel_width = 0;
  int pixel_height = 0;
  /// A box's children, in drawing order.
  std::vector<NodeId> children;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The nodes of one window. Node 0, the content box, is always there.
class Tree {
 public:
  Tree(int width, int height);

  [[nodiscard]] int Width() const { return width_; }
  [[nodiscard]] int Height() const { return height_; }
  [[nodiscard]] std::size_t Size() const { return nodes_.size(); }
  [[nodiscard]] const Node *Find(NodeId id) const;
  /// The node's box in logical units from the content box's top-left, with
  /// its ancestors' offsets added; nothing for a node that isn't there.
  [[nodiscard]] std::optional<UnitRect> BoxOf(NodeId id) const;
  /// The node and every node below it, parents before children.
  [[nodiscard]] std::vector<NodeId> Subtree(NodeId id) const;
  /// How far below node 0 the node is: 0 for node 0, 1 for its children.
  [[nodiscard]] int DepthOf(NodeId id) const;

 private:
  friend class SceneTrees;

  Node *Mutable(NodeId id);

  int width_;
  int height_;
  std::map<NodeId, Node> nodes_;
};

/// A window as the app made it.
struct Window {
  std::string title;
  Tree tree;
};

/// What a commit changed in one node: where it was and where it is, absolute in
/// logical units; an empty box for a node that wasn't or isn't there.
struct NodeChange {
  NodeId node = 0;
  UnitRect old_box;
  UnitRect new_box;
};

/// A window the commit shows for the first time.
struct NewWindow {
  WindowId id = 0;
  std::string title;
  int width = 0;
  int height = 0;
};

/// The nodes of a window already shown that the commit changed.
struct ChangedWindow {
  WindowId id = 0;
  std::vector<NodeChange> nodes;
};

/// What `Commit` made visible, by ascending window id. A window destroyed and
/// created again in one transaction is in both `destroyed` and `created`.
struct CommitResult {
  std::vector<WindowId> destroyed;
  std::vector<NewWindow> created;
  std::vector<ChangedWindow> changed;
};

/// The windows' trees, pending and committed.
class SceneTrees {
 public:
  /// The scale that `create-window`'s device-pixel limit is checked at.
  explicit SceneTrees(double scale) : scale_(scale) {}

  /// Sets the scale the next `create-window` is checked at.
  void SetScale(double scale) { scale_ = scale; }

  /// Applies one of the app's scene messages to the pending trees, giving
  /// the problem when it breaks a rule of Tree rules or Limits, which is a
  /// protocol error, and changing nothing. `pixels` are a `set-surface`'s,
  /// copied out of its memfd.
  [[nodiscard]] std::expected<void, std::string> Apply(
      const protocol::app::FromApp &message, const SurfacePixels &pixels = {});

  /// Throws away every pending change, and every window created since the
  /// last commit: the pending trees are the committed ones again.
  void DropPending();

  /// Makes every pending change visible and says what changed.
  [[nodiscard]] CommitResult Commit();

  /// The committed window, or nothing.
  [[nodiscard]] const Window *Committed(WindowId id) const;

 private:
  /// A window being changed: its tree, whether it was created since the
  /// last commit, and the nodes touched since.
  struct Pending {
    Window window;
    bool fresh = false;
    std::set<NodeId> touched;
  };

  /// What each of the app's messages does to the pending trees.
  std::expected<void, std::string> Handle(
      const protocol::app::CreateWindow &message);
  std::expected<void, std::string> Handle(
      const protocol::app::DestroyWindow &message);
  std::expected<void, std::string> Handle(
      const protocol::app::NodeAdd &message);
  std::expected<void, std::string> Handle(
      const protocol::app::NodeRemove &message);
  std::expected<void, std::string> Handle(const protocol::app::SetBox &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetText &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetRegion &message);
  std::expected<void, std::string> Handle(
      const protocol::app::SetSurface &message, const SurfacePixels &pixels);
  template <typename Other>
  std::expected<void, std::string> Handle(const Other &message);

  /// The pending window with that id.
  std::expected<Pending *, std::string> PendingOf(WindowId window);

  /// The pending node of that kind, marked touched.
  std::expected<Node *, std::string> Target(WindowId window, NodeId node,
                                            protocol::app::NodeKind kind);

  /// A window's size in device pixels at the scale.
  [[nodiscard]] std::int64_t DevicePixelsOf(int width, int height) const;

  double scale_;
  /// Changes applied since the last commit.
  std::size_t changes_ = 0;
  std::map<WindowId, Pending> pending_;
  std::map<WindowId, Window> committed_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SCENE_TREE_H_
