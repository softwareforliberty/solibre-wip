#include "scene_tree.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "drawing/geometry.h"
#include "protocol/app.h"

namespace solibre::display {
namespace {

using protocol::app::NodeKind;

constexpr std::size_t kMaxWindows = 8;
constexpr std::size_t kMaxNodes = 4096;
constexpr std::size_t kMaxChanges = 4096;
constexpr int kMaxDepth = 32;
constexpr int kMaxDevicePixels = 8192;
constexpr std::int64_t kMaxTotalDevicePixels = std::int64_t{64} * 1024 * 1024;
// A surface's rows are its width in bytes up to this much more apart.
constexpr std::uint32_t kMaxStridePadding = 256;
constexpr std::uint32_t kBytesPerPixel = 4;
constexpr std::uint32_t kMaxSurfaceSide = 2048;

std::unexpected<std::string> Problem(std::string text) {
  return std::unexpected(std::move(text));
}

std::string Number(std::uint32_t value) { return std::to_string(value); }

// The node's drawing: everything that shows, which role, label and the links
// to its parent and children don't.
// A node's place and size, from the message that sets them.
template <typename Message>
void Place(Node &node, const Message &m) {
  node.x = m.x;
  node.y = m.y;
  node.width = m.width;
  node.height = m.height;
}

// A node's role and label, from the message that sets them.
template <typename Message>
void Name(Node &node, const Message &m) {
  node.role = m.role;
  node.label = m.label;
}

bool SameDrawing(const Node &a, const Node &b) {
  const auto drawn = [](const Node &node) {
    return std::tie(node.kind, node.x, node.y, node.width, node.height,
                    node.fill, node.border, node.border_width, node.radius,
                    node.clip, node.text, node.font, node.colour, node.align,
                    node.pixels, node.pixel_width, node.pixel_height);
  };
  return drawn(a) == drawn(b);
}

// Whether a node's change moves or re-clips what lies below it.
bool ShiftsChildren(const Node &was, const Node &is) {
  const bool resized = was.width != is.width || was.height != is.height;
  return was.x != is.x || was.y != is.y || was.clip != is.clip ||
         ((was.clip || is.clip) && resized);
}

// The box of a node of a tree, or an empty one for a node that isn't there.
UnitRect BoxIn(const Tree &tree, NodeId id) {
  return tree.BoxOf(id).value_or(UnitRect{});
}

}  // namespace

Tree::Tree(int width, int height) : width_(width), height_(height) {
  Node root;
  root.width = width;
  root.height = height;
  nodes_.emplace(0, std::move(root));
}

const Node *Tree::Find(NodeId id) const {
  const auto found = nodes_.find(id);
  return found == nodes_.end() ? nullptr : &found->second;
}

Node *Tree::Mutable(NodeId id) {
  const auto found = nodes_.find(id);
  return found == nodes_.end() ? nullptr : &found->second;
}

std::optional<UnitRect> Tree::BoxOf(NodeId id) const {
  const Node *node = Find(id);
  if (node == nullptr) {
    return std::nullopt;
  }
  UnitRect box{0, 0, node->width, node->height};
  for (NodeId at = id; at != 0; at = Find(at)->parent) {
    box.x += Find(at)->x;
    box.y += Find(at)->y;
  }
  return box;
}

std::vector<NodeId> Tree::Subtree(NodeId id) const {
  std::vector<NodeId> found;
  if (Find(id) == nullptr) {
    return found;
  }
  found.push_back(id);
  for (std::size_t next = 0; next < found.size(); ++next) {
    const Node *node = Find(found.at(next));
    found.insert(found.end(), node->children.begin(), node->children.end());
  }
  return found;
}

int Tree::DepthOf(NodeId id) const {
  int depth = 0;
  for (const Node *node = Find(id); node != nullptr && id != 0;
       node = Find(id)) {
    id = node->parent;
    ++depth;
  }
  return depth;
}

// `hello`, `join` and `commit` are the session's and the worker's, not a
// change of a scene.
template <typename Other>
std::expected<void, std::string> SceneTrees::Handle(const Other & /*message*/) {
  return Problem("not a change of a scene");
}

std::expected<void, std::string> SceneTrees::Apply(
    const protocol::app::FromApp &message, const SurfacePixels &pixels) {
  if (changes_ >= kMaxChanges) {
    return Problem("more than 4096 changes before a commit");
  }
  const auto *surface = std::get_if<protocol::app::SetSurface>(&message);
  auto done = surface != nullptr
                  ? Handle(*surface, pixels)
                  : std::visit([this](const auto &one) { return Handle(one); },
                               message);
  if (done) {
    ++changes_;
  }
  return done;
}

std::int64_t SceneTrees::DevicePixelsOf(int width, int height) const {
  return std::int64_t{DevicePixels(width, scale_)} *
         DevicePixels(height, scale_);
}

void SceneTrees::DropPending() {
  pending_.clear();
  for (const auto &[id, window] : committed_) {
    pending_.emplace(id, Pending{window, false, {}});
  }
  changes_ = 0;
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::CreateWindow &message) {
  if (pending_.contains(message.window)) {
    return Problem("window " + Number(message.window) + " is in use");
  }
  if (pending_.size() >= kMaxWindows) {
    return Problem("more than 8 windows");
  }
  if (DevicePixels(message.width, scale_) > kMaxDevicePixels ||
      DevicePixels(message.height, scale_) > kMaxDevicePixels) {
    return Problem("window " + Number(message.window) +
                   " is more than 8192 device pixels across");
  }
  std::int64_t total = DevicePixelsOf(message.width, message.height);
  for (const auto &[id, window] : pending_) {
    total +=
        DevicePixelsOf(window.window.tree.Width(), window.window.tree.Height());
  }
  if (total > kMaxTotalDevicePixels) {
    return Problem("windows are more than 64 Mi device pixels in all");
  }
  pending_.emplace(
      message.window,
      Pending{{message.title, Tree(message.width, message.height)}, true, {}});
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::DestroyWindow &message) {
  if (pending_.erase(message.window) == 0) {
    return Problem("window " + Number(message.window) + " is not in use");
  }
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::NodeAdd &message) {
  const auto found = PendingOf(message.window);
  if (!found) {
    return Problem(found.error());
  }
  Pending &window = **found;
  Tree &tree = window.window.tree;
  if (message.node == 0 || tree.Find(message.node) != nullptr) {
    return Problem("node " + Number(message.node) + " is in use");
  }
  Node *parent = tree.Mutable(message.parent);
  if (parent == nullptr) {
    return Problem("node " + Number(message.parent) + " is not in use");
  }
  if (parent->kind != NodeKind::kBox) {
    return Problem("node " + Number(message.parent) + " is not a box");
  }
  if (tree.Size() >= kMaxNodes) {
    return Problem("more than 4096 nodes in window " + Number(message.window));
  }
  if (tree.DepthOf(message.parent) >= kMaxDepth) {
    return Problem("node " + Number(message.node) + " is deeper than 32");
  }
  parent->children.push_back(message.node);
  Node node;
  node.kind = message.kind;
  node.parent = message.parent;
  tree.nodes_.emplace(message.node, std::move(node));
  window.touched.insert({message.node, message.parent});
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::NodeRemove &message) {
  const auto pending = PendingOf(message.window);
  if (!pending) {
    return Problem(pending.error());
  }
  Tree &tree = (*pending)->window.tree;
  const Node *removed = tree.Find(message.node);
  if (message.node == 0 || removed == nullptr) {
    return Problem("node " + Number(message.node) + " is not in use");
  }
  const NodeId parent_id = removed->parent;
  std::erase(tree.Mutable(parent_id)->children, message.node);
  (*pending)->touched.insert(parent_id);
  for (const NodeId id : tree.Subtree(message.node)) {
    (*pending)->touched.insert(id);
    tree.nodes_.erase(id);
  }
  return {};
}

std::expected<SceneTrees::Pending *, std::string> SceneTrees::PendingOf(
    WindowId window) {
  const auto found = pending_.find(window);
  if (found == pending_.end()) {
    return Problem("window " + Number(window) + " is not in use");
  }
  return &found->second;
}

std::expected<Node *, std::string> SceneTrees::Target(WindowId window,
                                                      NodeId node,
                                                      NodeKind kind) {
  const auto pending = PendingOf(window);
  if (!pending) {
    return Problem(pending.error());
  }
  Node *target = (*pending)->window.tree.Mutable(node);
  if (target == nullptr) {
    return Problem("node " + Number(node) + " is not in use");
  }
  if (target->kind != kind) {
    return Problem("node " + Number(node) + " is of another kind");
  }
  (*pending)->touched.insert(node);
  return target;
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetBox &m) {
  auto target = Target(m.window, m.node, NodeKind::kBox);
  if (!target) {
    return Problem(target.error());
  }
  Node &node = **target;
  // The root's box is the content box, whatever the app says.
  if (m.node != 0) {
    Place(node, m);
  }
  Name(node, m);
  node.fill = m.fill;
  node.border = m.border;
  node.border_width = m.border_width;
  node.radius = m.radius;
  node.clip = m.clip;
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetText &m) {
  auto target = Target(m.window, m.node, NodeKind::kText);
  if (!target) {
    return Problem(target.error());
  }
  Node &node = **target;
  Place(node, m);
  Name(node, m);
  node.text = m.text;
  node.font = m.font;
  node.colour = m.colour;
  node.align = m.align;
  return {};
}

namespace {

// What is wrong with a surface's size and stride, when something is.
std::optional<std::string> SurfaceShapeProblem(
    const protocol::app::SetSurface &m) {
  if (m.pixel_width < 1 || m.pixel_width > kMaxSurfaceSide ||
      m.pixel_height < 1 || m.pixel_height > kMaxSurfaceSide) {
    return "surface is not from 1 by 1 to 2048 by 2048 pixels";
  }
  const std::uint32_t row = m.pixel_width * kBytesPerPixel;
  if (m.stride < row || m.stride > row + kMaxStridePadding ||
      m.stride % kBytesPerPixel != 0) {
    return "surface stride " + Number(m.stride) +
           " is not a multiple of 4 from its width in bytes to 256 more";
  }
  return std::nullopt;
}

// What is wrong with a surface, when something is.
std::optional<std::string> SurfaceProblem(const protocol::app::SetSurface &m,
                                          const SurfacePixels &pixels) {
  if (auto problem = SurfaceShapeProblem(m)) {
    return problem;
  }
  const std::uint32_t row = m.pixel_width * kBytesPerPixel;
  const std::uint64_t needed =
      (static_cast<std::uint64_t>(m.pixel_height - 1) * m.stride) + row;
  if (m.pixels.bytes < needed) {
    return "surface pixels are fewer than its size says";
  }
  const std::size_t count =
      static_cast<std::size_t>(m.pixel_width) * m.pixel_height;
  if (pixels == nullptr || pixels->size() != count) {
    return "surface pixels were not read";
  }
  return std::nullopt;
}

}  // namespace

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetSurface &m, const SurfacePixels &pixels) {
  if (const auto problem = SurfaceProblem(m, pixels)) {
    return Problem(*problem);
  }
  auto target = Target(m.window, m.node, NodeKind::kSurface);
  if (!target) {
    return Problem(target.error());
  }
  Node &node = **target;
  Place(node, m);
  Name(node, m);
  node.pixels = pixels;
  node.pixel_width = static_cast<int>(m.pixel_width);
  node.pixel_height = static_cast<int>(m.pixel_height);
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetRegion &m) {
  auto target = Target(m.window, m.node, NodeKind::kRegion);
  if (!target) {
    return Problem(target.error());
  }
  Node &node = **target;
  Place(node, m);
  Name(node, m);
  return {};
}

namespace {

// The nodes below each touched node whose change moves or re-clips what lies
// below it, in the old tree and the new.
std::set<NodeId> ShiftedBelow(const Tree &was, const Tree &is,
                              const std::set<NodeId> &touched) {
  std::set<NodeId> forced;
  for (const NodeId id : touched) {
    const Node *before = was.Find(id);
    const Node *after = is.Find(id);
    if (before == nullptr || after == nullptr ||
        !ShiftsChildren(*before, *after)) {
      continue;
    }
    for (const Tree *tree : {&was, &is}) {
      for (const NodeId below : tree->Subtree(id)) {
        forced.insert(below);
      }
    }
  }
  return forced;
}

// A node's place among its parent's children, which is its stacking.
std::ptrdiff_t IndexIn(const Tree &tree, const Node &node, NodeId id) {
  const Node *parent = id == 0 ? nullptr : tree.Find(node.parent);
  return parent == nullptr ? 0
                           : std::ranges::find(parent->children, id) -
                                 parent->children.begin();
}

// Whether a node that is in one tree or both differs, a forced one always. A
// node that has another parent, another place among its siblings or another
// box on the window has changed whatever its own properties say.
bool Changed(const Tree &was, const Tree &is, NodeId id, bool forced) {
  const Node *before = was.Find(id);
  const Node *after = is.Find(id);
  if (before == nullptr && after == nullptr) {
    return false;
  }
  return before == nullptr || after == nullptr || forced ||
         !SameDrawing(*before, *after) || before->parent != after->parent ||
         BoxIn(was, id) != BoxIn(is, id) ||
         IndexIn(was, *before, id) != IndexIn(is, *after, id);
}

// What changed in the nodes a window's pending tree touched, against its
// committed tree: a node's own old and new boxes, and for a change that moves
// or re-clips what lies below it, the boxes of everything below it too.
std::vector<NodeChange> ChangesOf(const Tree &was, const Tree &is,
                                  const std::set<NodeId> &touched) {
  const std::set<NodeId> forced = ShiftedBelow(was, is, touched);
  std::set<NodeId> ids = touched;
  ids.insert(forced.begin(), forced.end());
  std::vector<NodeChange> changes;
  for (const NodeId id : ids) {
    if (Changed(was, is, id, forced.contains(id))) {
      changes.push_back({id, BoxIn(was, id), BoxIn(is, id)});
    }
  }
  return changes;
}

}  // namespace

CommitResult SceneTrees::Commit() {
  CommitResult result;
  for (const auto &[id, window] : committed_) {
    const auto found = pending_.find(id);
    if (found == pending_.end() || found->second.fresh) {
      result.destroyed.push_back(id);
    }
  }
  for (auto &[id, pending] : pending_) {
    if (pending.fresh) {
      result.created.push_back({id, pending.window.title,
                                pending.window.tree.Width(),
                                pending.window.tree.Height()});
      committed_.insert_or_assign(id, pending.window);
      continue;
    }
    Tree &shown = committed_.at(id).tree;
    std::vector<NodeChange> changes =
        ChangesOf(shown, pending.window.tree, pending.touched);
    for (const NodeId node : pending.touched) {
      if (const Node *now = pending.window.tree.Find(node)) {
        shown.nodes_.insert_or_assign(node, *now);
      } else {
        shown.nodes_.erase(node);
      }
    }
    if (!changes.empty()) {
      result.changed.push_back({id, std::move(changes)});
    }
  }
  std::erase_if(committed_, [&](const auto &entry) {
    return !pending_.contains(entry.first);
  });
  for (auto &[id, pending] : pending_) {
    pending.fresh = false;
    pending.touched.clear();
  }
  changes_ = 0;
  return result;
}

const Window *SceneTrees::Committed(WindowId id) const {
  const auto found = committed_.find(id);
  return found == committed_.end() ? nullptr : &found->second;
}

}  // namespace solibre::display
