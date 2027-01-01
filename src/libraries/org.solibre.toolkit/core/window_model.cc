#include "window_model.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "area_out.h"
#include "events.h"
#include "field_model.h"
#include "grid_copy.h"
#include "item_batches.h"
#include "node_state.h"
#include "ports.h"
#include "protocol/app.h"
#include "scene/limits.h"
#include "scene/rules.h"
#include "values.h"

namespace solibre::toolkit::detail {
namespace {

namespace app = display::protocol::app;
namespace scene = display::scene;

// A message with a window and a node to name.
template <typename Call>
concept NamesItsNode = requires(Call &call, std::uint32_t id) {
  call.window = id;
  call.node = id;
};
using Result = std::expected<void, Error>;

// The messages a node costs when it joins a window: its add and its set.
constexpr std::size_t kMessagesPerNode = 2;

// The properties of a window's root: a box with the role of the window, a
// column that stretches its content across the window.
Properties RootProperties() {
  Properties properties;
  properties.item.role = "window";
  properties.direction = app::Direction::kColumn;
  properties.align_items = app::Align::kStretch;
  return properties;
}

// The kind of node of an input control, or of a box for any other.
app::NodeKind InputNodeKindOf(scene::Kind kind) {
  switch (kind) {
    case scene::Kind::kTextArea:
      return app::NodeKind::kTextArea;
    case scene::Kind::kSwitch:
      return app::NodeKind::kSwitch;
    case scene::Kind::kChoice:
      return app::NodeKind::kChoice;
    case scene::Kind::kDivider:
      return app::NodeKind::kDivider;
    case scene::Kind::kGrid:
      return app::NodeKind::kGrid;
    default:  // A box.
      return app::NodeKind::kBox;
  }
}

app::NodeKind NodeKindOf(scene::Kind kind) {
  switch (kind) {
    case scene::Kind::kButton:
      return app::NodeKind::kButton;
    case scene::Kind::kScroll:
      return app::NodeKind::kScroll;
    case scene::Kind::kList:
      return app::NodeKind::kList;
    case scene::Kind::kText:
      return app::NodeKind::kText;
    case scene::Kind::kField:
      return app::NodeKind::kField;
    case scene::Kind::kSurface:
      return app::NodeKind::kSurface;
    case scene::Kind::kRegion:
      return app::NodeKind::kRegion;
    default:
      return InputNodeKindOf(kind);
  }
}

// The names of the texts linked to the node in its window, joined by a space
// in the order they were linked (toolkit-polish R18), cut at the label's
// limit on a code point boundary; none when there are no such texts.
std::optional<std::string> LinkedName(const NodeState &node) {
  std::string joined;
  for (const NodeState *label : node.Labels()) {
    if (label->Window() != node.Window() || label->Props().text.empty()) {
      continue;
    }
    joined += joined.empty() ? "" : " ";
    joined += label->Props().text;
  }
  if (joined.empty()) {
    return std::nullopt;
  }
  return LabelFor(joined);
}

// The common start of a node's `set-` message.
template <typename Set>
Set SetOf(std::uint32_t window, const NodeState &node) {
  Set set;
  set.window = window;
  set.node = node.Id();
  set.item = node.Props().item;
  if (!node.Props().custom_label) {
    if (std::optional<std::string> name = LinkedName(node)) {
      set.item.label = *std::move(name);
    }
  }
  return set;
}

// The flexbox properties a box and a button share.
template <typename Set>
void TakeFlex(Set &set, const Properties &properties) {
  set.container = properties.container;
  set.direction = properties.direction;
  set.justify = properties.justify;
  set.align = properties.align_items;
  set.gap = properties.gap;
}

app::SetText TextOf(std::uint32_t window, const NodeState &node) {
  const Properties &p = node.Props();
  auto set = SetOf<app::SetText>(window, node);
  set.text = p.text;
  set.font = p.font;
  set.colour = p.colour;
  set.align = p.align;
  set.wrap = p.wrap;
  set.max_lines = p.max_lines;
  set.overflow = p.overflow;
  const NodeState *control = node.LabelFor();
  set.label_for = control != nullptr && control->Window() == node.Window()
                      ? static_cast<std::int32_t>(control->Id())
                      : -1;
  return set;
}

app::SetTextArea TextAreaOf(std::uint32_t window, const NodeState &node) {
  const Properties &p = node.Props();
  auto set = SetOf<app::SetTextArea>(window, node);
  set.container = p.container;
  set.font = p.font;
  set.colour = p.colour;
  return set;
}

// A surface's record goes out with its pixels, or without them where the
// worker keeps the ones it holds, whose size is `held`; a surface with none
// sends nothing.
void PushSurface(std::uint32_t window, const NodeState &node,
                 std::optional<scene::PixelSize> held,
                 std::vector<Outbound> &out) {
  const Properties &p = node.Props();
  if (!p.pixels) {
    return;
  }
  auto set = SetOf<app::SetSurfaceOut>(window, node);
  set.pixel_width = p.pixel_width;
  set.pixel_height = p.pixel_height;
  set.alpha = p.alpha;
  set.stride = p.pixel_width * scene::kBytesPerPixel;
  set.pixels = {.fd = -1, .bytes = 0};
  if (scene::KeepsPixels(held,
                         {.width = p.pixel_width, .height = p.pixel_height})) {
    out.push_back({.message = std::move(set), .pixels = nullptr});
    return;
  }
  set.pixels.bytes = std::uint64_t{set.stride} * p.pixel_height;
  out.push_back({.message = std::move(set), .pixels = p.pixels});
}

// An area's text, whole, as the `set` that carries it and the memory it is in.
template <typename Text>
void PushAreaText(std::uint32_t window, const NodeState &node, Text &text,
                  std::vector<Outbound> &out) {
  out.push_back(
      {app::SetAreaTextOut{window, node.Id(),
                           app::BorrowedMemfd{-1, text.bytes}, text.serial},
       std::move(text.memory)});
}

app::SetGrid GridOf(std::uint32_t window, const NodeState &node) {
  const Properties &p = node.Props();
  auto set = SetOf<app::SetGrid>(window, node);
  set.container = p.container;
  set.rows = p.rows;
  set.columns = p.columns;
  const NodeState *linked = node.LinkedField();
  set.linked_field = linked != nullptr && linked->Window() == node.Window() &&
                             linked->Id() != 0
                         ? static_cast<std::int32_t>(linked->Id())
                         : -1;
  return set;
}

app::CellKind CellKindOf(CellKind kind) {
  switch (kind) {
    case CellKind::kEnd:
      return app::CellKind::kEnd;
    case CellKind::kNumber:
      return app::CellKind::kNumber;
    case CellKind::kStart:
      break;
  }
  return app::CellKind::kStart;
}

// A set of a group as the `set-cells` that carries it.
app::SetCells SetCellsOf(std::uint32_t window, std::uint32_t node,
                         std::span<const GroupCell> set) {
  app::SetCells message;
  message.window = window;
  message.node = node;
  message.cells.reserve(set.size());
  for (const GroupCell &cell : set) {
    message.cells.push_back(
        {.row = cell.cell.row,
         .column = cell.cell.column,
         .kind = CellKindOf(cell.kind),
         .bytes = static_cast<std::uint32_t>(cell.text.Size())});
    cell.text.ForEachChunk(
        0, cell.text.Size(),
        [&message](std::string_view chunk) { message.texts.append(chunk); });
  }
  return message;
}

app::SetField FieldOf(std::uint32_t window, const NodeState &node) {
  const Properties &p = node.Props();
  auto set = SetOf<app::SetField>(window, node);
  set.container = p.container;
  set.text = p.text;
  set.placeholder = p.placeholder;
  set.font = p.font;
  set.colour = p.colour;
  set.max_length = p.max_length;
  set.first_focus = p.first_focus;
  return set;
}

// A field's whole text with its caret and anchor, as its model holds them.
app::SetFieldText FieldTextOf(std::uint32_t window, const NodeState &node) {
  const FieldModel &model = *node.Model();
  return app::SetFieldText{.window = window,
                           .node = node.Id(),
                           .text = model.text,
                           .caret = model.caret,
                           .anchor = model.anchor};
}

// A motion message for the node, with its window and id.
Message MotionFor(const MotionMessage &motion, std::uint32_t window,
                  const NodeState &node) {
  return std::visit(
      [&](auto message) -> Message {
        message.window = window;
        message.node = node.Id();
        return message;
      },
      motion);
}

// How many levels the subtree has below its root.
int Height(const NodeState &root) {
  int height = 0;
  std::vector<std::pair<const NodeState *, int>> pending{{&root, 0}};
  while (!pending.empty()) {
    const auto [node, level] = pending.back();
    pending.pop_back();
    height = std::max(height, level);
    for (const NodeState *child : node->Children()) {
      pending.emplace_back(child, level + 1);
    }
  }
  return height;
}

int DepthOf(const NodeState &node) {
  int depth = 0;
  for (const NodeState *at = node.Parent(); at != nullptr; at = at->Parent()) {
    ++depth;
  }
  return depth;
}

// The app interface's kind of window.
app::WindowKind ProtocolKindOf(WindowKind kind) {
  switch (kind) {
    case WindowKind::kNormal:
      return app::WindowKind::kNormal;
    case WindowKind::kBar:
      return app::WindowKind::kBar;
    case WindowKind::kDock:
      return app::WindowKind::kDock;
    case WindowKind::kPanel:
      return app::WindowKind::kPanel;
    case WindowKind::kMenu:
      break;
  }
  return app::WindowKind::kMenu;
}

// Whether `value` is within the bounds of a field of the app interface.
template <typename Bounds>
bool InBounds(const Bounds &bounds, int value) {
  return value >= bounds.min && value <= bounds.max;
}

// What the toolkit answers for each rule of the scene a call breaks.
struct Mapping {
  scene::Rule rule;
  Error error;
};

constexpr std::array<Mapping, 45> kMappings{{
    {.rule = scene::Rule::kTooManyChanges, .error = Error::kTooManyChanges},
    {.rule = scene::Rule::kTooManyWindows, .error = Error::kTooManyWindows},
    {.rule = scene::Rule::kWindowTooWide, .error = Error::kWindowTooWide},
    {.rule = scene::Rule::kTooManyDevicePixels,
     .error = Error::kTooManyDevicePixels},
    {.rule = scene::Rule::kMinimumOutOfRange,
     .error = Error::kMinimumOutOfRange},
    {.rule = scene::Rule::kTooManyNodes, .error = Error::kTooManyNodes},
    {.rule = scene::Rule::kTooDeep, .error = Error::kTooDeep},
    {.rule = scene::Rule::kParentHoldsNothing,
     .error = Error::kParentHoldsNothing},
    {.rule = scene::Rule::kControlUnderButton,
     .error = Error::kControlUnderButton},
    {.rule = scene::Rule::kScrollHoldsOne, .error = Error::kScrollHoldsOne},
    {.rule = scene::Rule::kRowOutOfRange, .error = Error::kRowOutOfRange},
    {.rule = scene::Rule::kRowHeld, .error = Error::kRowHeld},
    {.rule = scene::Rule::kRowsBelowChild, .error = Error::kRowsBelowChild},
    {.rule = scene::Rule::kBeforeNotAChild, .error = Error::kBeforeNotAChild},
    {.rule = scene::Rule::kBeforeUnderList, .error = Error::kBeforeUnderList},
    {.rule = scene::Rule::kMaximumBelowMinimum,
     .error = Error::kMaximumBelowMinimum},
    {.rule = scene::Rule::kFieldTextTooLong, .error = Error::kFieldTextTooLong},
    {.rule = scene::Rule::kTextTooLong, .error = Error::kTextTooLong},
    {.rule = scene::Rule::kWindowTextTooLong,
     .error = Error::kWindowTextTooLong},
    {.rule = scene::Rule::kTooManyMotions, .error = Error::kTooManyMotions},
    {.rule = scene::Rule::kTooManyTextAreas, .error = Error::kTooManyTextAreas},
    {.rule = scene::Rule::kUnknownRole, .error = Error::kUnknownRole},
    {.rule = scene::Rule::kTooManyMenus, .error = Error::kTooManyMenus},
    {.rule = scene::Rule::kMenuTitleInvalid, .error = Error::kMenuTitleInvalid},
    {.rule = scene::Rule::kMenuItemInvalid, .error = Error::kMenuItemInvalid},
    {.rule = scene::Rule::kMenuItemRepeated, .error = Error::kMenuItemRepeated},
    {.rule = scene::Rule::kShortcutInvalid, .error = Error::kShortcutInvalid},
    {.rule = scene::Rule::kShortcutRepeated, .error = Error::kShortcutRepeated},
    {.rule = scene::Rule::kWindowTooSmall, .error = Error::kWindowTooSmall},
    {.rule = scene::Rule::kTooManyGrids, .error = Error::kLimit},
    // The toolkit's own calls never break these: a window kind, an owner, an
    // anchor or a pop-up it builds right. They answer as a range does
    // (toolkit-parts, Errors).
    {.rule = scene::Rule::kPanelFromDesktop, .error = Error::kOutOfRange},
    {.rule = scene::Rule::kPopUpFromDesktop, .error = Error::kOutOfRange},
    {.rule = scene::Rule::kOwnerFromDesktop, .error = Error::kOutOfRange},
    {.rule = scene::Rule::kOwnerNotAWindow, .error = Error::kOutOfRange},
    {.rule = scene::Rule::kAnchorNotANode, .error = Error::kOutOfRange},
    {.rule = scene::Rule::kPopUpTreeMessage, .error = Error::kOutOfRange},
    {.rule = scene::Rule::kMenuHasNoItems, .error = Error::kOutOfRange},
    {.rule = scene::Rule::kItemsOnlyForMenu, .error = Error::kOutOfRange},
    {.rule = scene::Rule::kTabTitleInvalid, .error = Error::kOutOfRange},
    // The showcase's widgets answer each as a range does (Limits: each
    // outside its range gives `kOutOfRange`).
    {.rule = scene::Rule::kTooltipInvalid, .error = Error::kOutOfRange},
    {.rule = scene::Rule::kDividerPaneNotASibling, .error = Error::kOutOfRange},
    {.rule = scene::Rule::kDividerRangeInverted, .error = Error::kOutOfRange},
    {.rule = scene::Rule::kFocusStopOutsideBox, .error = Error::kOutOfRange},
    {.rule = scene::Rule::kRadioMixed, .error = Error::kOutOfRange},
    {.rule = scene::Rule::kCheckedNotCheckable, .error = Error::kOutOfRange},
}};
static_assert(kMappings.size() == static_cast<std::size_t>(scene::Rule::kCount),
              "a rule of the scene has no error of the toolkit's");

}  // namespace

Error ErrorFor(scene::Rule rule) {
  const auto *const found = std::ranges::find(kMappings, rule, &Mapping::rule);
  return found == kMappings.end() ? Error::kOutOfRange : found->error;
}

Result Mapped(const scene::Check &check) {
  if (!check) {
    return std::unexpected(ErrorFor(check.error()));
  }
  return {};
}

Result PendingChanges::Room(std::size_t more) const {
  return Mapped(scene::CheckChanges(count_ + more - 1));
}

WindowModel::WindowModel(std::uint32_t id, WindowSpec spec,
                         WindowEvents *events, PendingChanges &pending)
    : id_(id),
      spec_(std::move(spec)),
      size_(spec_.size),
      events_(events),
      pending_(&pending),
      root_(scene::Kind::kBox, RootProperties(), nullptr) {
  root_.window_ = this;
  nodes_.emplace(0, &root_);
  dirty_.insert(0);
  root_.props_dirty_ = true;
  counts_.nodes = 1;
  // The window's creation and its root's set.
  pending_->Add(kMessagesPerNode);
}

WindowModel::~WindowModel() {
  for (const auto &[id, node] : nodes_) {
    node->window_ = nullptr;
    node->id_ = 0;
  }
}

// The worker rounds a side to the nearest device pixel.
constexpr double kRounding = 0.5;

std::int64_t WindowModel::DevicePixelsAt(Size size, double scale) {
  const auto side = [scale](int units) {
    return static_cast<std::int64_t>(std::floor((units * scale) + kRounding));
  };
  return side(size.width) * side(size.height);
}

Result WindowModel::CheckWindow(const WindowSpec &spec, std::size_t windows,
                                std::size_t of_kind, std::int64_t pixels,
                                double scale) {
  if (const auto room = Mapped(scene::CheckWindowCount(windows)); !room) {
    return room;
  }
  if (const auto room = Mapped(scene::CheckTotalDevicePixels(
          pixels + DevicePixelsAt(spec.size, scale)));
      !room) {
    return room;
  }
  if (spec.title.empty() || spec.title.size() > app::kCreateWindowTitle.max) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (spec.size.width > app::kCreateWindowWidth.max ||
      spec.size.height > app::kCreateWindowHeight.max) {
    return std::unexpected(Error::kWindowTooWide);
  }
  if (spec.kind == WindowKind::kNormal || spec.kind == WindowKind::kPanel) {
    return Mapped(scene::CheckWindowMinimum(spec.minimum.width,
                                            spec.minimum.height,
                                            spec.size.width, spec.size.height));
  }
  return CheckDesktopWindow(spec, of_kind);
}

// The desktop's windows: its limit on each kind, a place on the screen, and
// the floor of the kind, which a menu fitted to its content, sized 0, has
// none of.
Result WindowModel::CheckDesktopWindow(const WindowSpec &spec,
                                       std::size_t of_kind) {
  const std::size_t most = spec.kind == WindowKind::kMenu ? 3 : 1;
  if (of_kind >= most) {
    return std::unexpected(Error::kTooManyDesktopWindows);
  }
  if (!InBounds(app::kCreateWindowX, spec.at.x) ||
      !InBounds(app::kCreateWindowY, spec.at.y)) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (spec.kind == WindowKind::kMenu) {
    return {};
  }
  return Mapped(scene::CheckWindowSize(
      spec.kind == WindowKind::kBar ? scene::WindowKind::kBar
                                    : scene::WindowKind::kDock,
      spec.size.width, spec.size.height, spec.minimum.width));
}

Result WindowModel::SetTitle(std::string title) {
  if (title.empty() || title.size() > app::kSetTitleTitle.max) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (title == spec_.title) {
    return {};
  }
  // A window not yet sent takes its latest title in its creation, and a title
  // already waiting is one message however often it changes.
  const bool sends = created_ && !title_dirty_;
  if (sends) {
    if (const auto room = CheckRoom(1); !room) {
      return room;
    }
    pending_->Add(1);
    title_dirty_ = true;
  }
  spec_.title = std::move(title);
  return {};
}

NodeState *WindowModel::Find(std::uint32_t node) const {
  const auto found = nodes_.find(node);
  return found == nodes_.end() ? nullptr : found->second;
}

NodeState *WindowModel::GridOwning(const NodeState &field) const {
  const auto owner = std::ranges::find_if(nodes_, [&](const auto &entry) {
    return entry.second->OwnsField(field);
  });
  return owner == nodes_.end() ? nullptr : owner->second;
}

bool WindowModel::Dirty() const {
  return !created_ || title_dirty_ || !removed_.empty() || !dirty_.empty() ||
         focus_.has_value() || !focus_moves_.empty() || !scrolls_.empty() ||
         !scroll_tos_.empty();
}

std::uint32_t WindowModel::TakeId() {
  if (free_.empty()) {
    return next_id_++;
  }
  const std::uint32_t id = *free_.begin();
  free_.erase(free_.begin());
  return id;
}

scene::WindowCounts WindowModel::CountsWithout(const NodeState *leaving) const {
  scene::WindowCounts counts = counts_;
  if (leaving != nullptr) {
    for (const NodeState *node : leaving->Subtree()) {
      --counts.nodes;
      counts.text_bytes -= node->counted_text_;
      counts.motions -= node->motions_.size();
      counts.grids -= node->NodeKind() == scene::Kind::kGrid ? 1 : 0;
    }
  }
  return counts;
}

namespace {

// What a subtree adds to a window: its nodes, text bytes and motions.
struct Added {
  std::size_t nodes;
  std::size_t text;
  std::size_t motions;
  std::size_t grids;
};

// Whether a window holding `counts` takes the subtree under `parent`, which
// adds `added`, within the limits of nodes, depth, text and motions.
Result CheckJoinLimits(const scene::WindowCounts &counts,
                       const NodeState &parent, const NodeState &subtree,
                       const Added &added) {
  if (const auto fits =
          Mapped(scene::CheckNodeCount(counts.nodes + added.nodes - 1));
      !fits) {
    return fits;
  }
  if (const auto fits =
          Mapped(scene::CheckDepth(DepthOf(parent) + Height(subtree)));
      !fits) {
    return fits;
  }
  if (const auto fits = Mapped(counts.CheckText(added.text)); !fits) {
    return fits;
  }
  if (added.grids > 0) {
    scene::WindowCounts after = counts;
    after.grids += added.grids - 1;
    if (const auto fits = Mapped(after.CheckGrid()); !fits) {
      return fits;
    }
  }
  if (added.motions > 0) {
    scene::WindowCounts after = counts;
    after.motions += added.motions - 1;
    return Mapped(after.CheckMotion());
  }
  return {};
}

}  // namespace

Result WindowModel::CheckJoin(const NodeState &parent, const NodeState &subtree,
                              const NodeState *leaving) const {
  std::size_t size = 0;
  std::size_t text = 0;
  std::size_t motions = 0;
  std::size_t sets = 0;
  std::size_t grids = 0;
  for (const NodeState *node : subtree.Subtree()) {
    grids += node->NodeKind() == scene::Kind::kGrid ? 1 : 0;
    // A record built outside a window is tested whole as it joins one.
    if (const auto record = CheckRecord(node->NodeKind(), node->Props());
        !record) {
      return record;
    }
    ++size;
    text += TextBytesOf(node->NodeKind(), node->Props());
    motions += node->motions_.size();
    sets += node->Area() != nullptr && node->Area()->HasUnsent() ? 1 : 0;
  }
  if (const auto fits = CheckJoinLimits(
          CountsWithout(leaving), parent, subtree,
          {.nodes = size, .text = text, .motions = motions, .grids = grids});
      !fits) {
    return fits;
  }
  // The leaving subtree's one `node-remove` is sent in the same transaction.
  const std::size_t removal = leaving != nullptr && leaving->announced_ ? 1 : 0;
  return pending_->Room(size * kMessagesPerNode + motions + sets + removal);
}

void WindowModel::Join(NodeState &subtree) {
  for (NodeState *node : subtree.Subtree()) {
    node->window_ = this;
    node->id_ = TakeId();
    node->announced_ = false;
    node->props_dirty_ = true;
    node->motions_out_.clear();
    node->counted_text_ = TextBytesOf(node->NodeKind(), node->Props());
    nodes_.emplace(node->id_, node);
    dirty_.insert(node->id_);
    ++counts_.nodes;
    counts_.text_bytes += node->counted_text_;
    counts_.motions += node->motions_.size();
    counts_.grids += node->NodeKind() == scene::Kind::kGrid ? 1 : 0;
    const bool text_unsent =
        node->Area() != nullptr && node->Area()->HasUnsent();
    pending_->Add(
        kMessagesPerNode + node->motions_.size() + (text_unsent ? 1 : 0),
        node->counted_changes_);
  }
  // The nodes that now share this window with a node they are linked to
  // send their records again, for the link and the name it gives.
  RecordAll(PartnersOf(subtree));
}

std::vector<NodeState *> WindowModel::PartnersOf(NodeState &subtree) {
  std::vector<NodeState *> partners;
  for (const NodeState *node : subtree.Subtree()) {
    partners.insert(partners.end(), node->Labels().begin(),
                    node->Labels().end());
    if (node->LabelFor() != nullptr) {
      partners.push_back(node->LabelFor());
    }
  }
  return partners;
}

void WindowModel::RecordAll(const std::vector<NodeState *> &nodes) {
  for (NodeState *node : nodes) {
    if (node->window_ == this) {
      RecordChanged(*node);
    }
  }
}

void WindowModel::TellLeft(const NodeState &node) const {
  if (events_ == nullptr) {
    return;
  }
  if (node.NodeKind() == scene::Kind::kField ||
      node.NodeKind() == scene::Kind::kTextArea) {
    events_->FieldLeft(node.id_);
  }
  if (node.Props().pointer_buttons != 0) {
    events_->BoxLeft(node.id_);
  }
}

void WindowModel::ForgetRequests(std::uint32_t id) {
  // A new node may take the id, so what names it must not outlive it.
  const auto drop_if = [this](bool gone, CountedChanges &counted) {
    if (gone) {
      pending_->Drop(counted);
    }
    return gone;
  };
  std::erase_if(focus_moves_, [&](auto &move) {
    return drop_if(move.first == id || move.second.option == id,
                   move.second.counted);
  });
  std::erase_if(scrolls_, [&](auto &scroll) {
    return drop_if(scroll.first == id, scroll.second.counted);
  });
  std::erase_if(scroll_tos_, [&](auto &scroll) {
    return drop_if(scroll.first == id || scroll.second.to == id,
                   scroll.second.counted);
  });
  if (focus_ && drop_if(focus_->field == id, focus_->counted)) {
    focus_.reset();
  }
}

void WindowModel::Leave(NodeState &subtree) {
  const bool known = subtree.announced_;
  const std::uint32_t root_id = subtree.id_;
  const std::vector<NodeState *> partners = PartnersOf(subtree);
  for (NodeState *node : subtree.Subtree()) {
    nodes_.erase(node->id_);
    dirty_.erase(node->id_);
    ForgetRequests(node->id_);
    TellLeft(*node);
    --counts_.nodes;
    counts_.text_bytes -= node->counted_text_;
    counts_.motions -= node->motions_.size();
    counts_.grids -= node->NodeKind() == scene::Kind::kGrid ? 1 : 0;
    // An id the worker was told of is its own until the removal is sent.
    if (node->announced_) {
      release_after_flush_.push_back(node->id_);
    } else {
      free_.insert(node->id_);
    }
    // A node that has left sends nothing of itself, so what it counted toward
    // this turn's changes no longer counts.
    pending_->Drop(node->counted_changes_);
    node->window_ = nullptr;
    node->id_ = 0;
    node->announced_ = false;
    node->props_dirty_ = false;
    node->motions_out_.clear();
    node->counted_text_ = 0;
  }
  if (known) {
    removed_.push_back(root_id);
    pending_->Add(1);
  }
  // What is linked to a node that left, and stays, no longer names it.
  RecordAll(partners);
}

Result WindowModel::CheckChange(const NodeState &node,
                                std::size_t text_bytes) const {
  const std::size_t added =
      text_bytes > node.counted_text_ ? text_bytes - node.counted_text_ : 0;
  if (const auto fits = Mapped(counts_.CheckText(added)); !fits) {
    return fits;
  }
  if (node.RecordRoom() > 0) {
    return pending_->Room(1);
  }
  return {};
}

void WindowModel::Recount(NodeState &node, std::size_t text_bytes) {
  counts_.text_bytes = counts_.text_bytes - node.counted_text_ + text_bytes;
  node.counted_text_ = text_bytes;
}

void WindowModel::RecordChanged(NodeState &node) {
  if (node.RecordRoom() > 0) {
    pending_->Add(1, node.counted_changes_);
  }
  node.props_dirty_ = true;
  dirty_.insert(node.id_);
}

void WindowModel::FieldTextQueued(NodeState &node) {
  if (node.announced_ && !node.field_text_out_) {
    pending_->Add(1, node.counted_changes_);
  }
  node.field_text_out_ = true;
  dirty_.insert(node.id_);
}

void WindowModel::AreaOutQueued(NodeState &node) {
  pending_->Add(1, node.counted_changes_);
  dirty_.insert(node.id_);
}

void WindowModel::AreaQueued(NodeState &node) {
  pending_->Add(1, node.counted_changes_);
  dirty_.insert(node.id_);
}

Result WindowModel::CheckMotion(const NodeState &node,
                                std::size_t motions_after) const {
  if (motions_after > node.motions_.size()) {
    scene::WindowCounts after = counts_;
    after.motions += motions_after - node.motions_.size() - 1;
    if (const auto fits = Mapped(after.CheckMotion()); !fits) {
      return fits;
    }
  }
  return node.announced_ ? pending_->Room(1) : Result{};
}

void WindowModel::MotionChanged(NodeState &node, std::size_t before,
                                bool queued) {
  counts_.motions = counts_.motions - before + node.motions_.size();
  if (queued) {
    pending_->Add(1, node.counted_changes_);
    dirty_.insert(node.id_);
  }
}

std::optional<scene::PixelSize> WindowModel::HeldPixelsOf(
    const NodeState &node) {
  if (!node.announced_ || node.sent_pixels_ != node.props_.pixels) {
    return std::nullopt;
  }
  return node.sent_size_;
}

void WindowModel::NotePixelsSent(NodeState &node) {
  const Properties &p = node.Props();
  node.sent_pixels_ = p.pixels;
  node.sent_size_ = {.width = p.pixel_width, .height = p.pixel_height};
}

std::uint32_t WindowModel::BeforeOf(const NodeState &node) {
  const NodeState *parent = node.Parent();
  if (parent->NodeKind() == scene::Kind::kList) {
    return 0;
  }
  const auto &siblings = parent->Children();
  const auto after = std::ranges::find(siblings, &node);
  for (auto next = std::next(after); next != siblings.end(); ++next) {
    if ((*next)->announced_) {
      return (*next)->id_;
    }
  }
  return 0;
}

namespace {

// A text area, a grid, a switch, or else a box, as its `set-` message.
void DescribeInput(std::uint32_t window, const NodeState &node,
                   std::vector<Outbound> &out) {
  const Properties &p = node.Props();
  switch (node.NodeKind()) {
    case scene::Kind::kTextArea:
      out.push_back({.message = TextAreaOf(window, node), .pixels = nullptr});
      break;
    case scene::Kind::kGrid:
      out.push_back({.message = GridOf(window, node), .pixels = nullptr});
      break;
    case scene::Kind::kChoice: {
      auto set = SetOf<app::SetChoice>(window, node);
      TakeFlex(set, p);
      set.shape = p.choice_shape;
      set.state = p.choice_state;
      out.push_back({.message = std::move(set), .pixels = nullptr});
      break;
    }
    case scene::Kind::kDivider: {
      auto set = SetOf<app::SetDivider>(window, node);
      set.pane = p.divider_pane != nullptr ? p.divider_pane->Id() : 0;
      set.width = p.divider_width;
      set.min = p.divider_min;
      set.max = p.divider_max;
      out.push_back({.message = std::move(set), .pixels = nullptr});
      break;
    }
    case scene::Kind::kSwitch: {
      auto set = SetOf<app::SetSwitch>(window, node);
      set.on = p.on;
      out.push_back({.message = std::move(set), .pixels = nullptr});
      break;
    }
    default: {  // A box.
      auto set = SetOf<app::SetBox>(window, node);
      TakeFlex(set, p);
      set.hidden = p.hidden;
      set.report_size = p.report_size;
      set.pointer_buttons = p.pointer_buttons;
      set.keep_drags = p.keep_drags;
      set.focusable = p.focusable;
      set.takes_ring = p.takes_ring;
      set.focus_stop = p.focus_stop != nullptr
                           ? static_cast<std::int32_t>(p.focus_stop->Id())
                           : -1;
      out.push_back({.message = std::move(set), .pixels = nullptr});
      break;
    }
  }
}

}  // namespace

bool WindowModel::StopIsLate(const NodeState &node) {
  const NodeState *stop = node.Props().focus_stop;
  return stop != nullptr && !stop->announced_;
}

void WindowModel::EmitLateStops(std::vector<Outbound> &out) {
  for (const NodeState *node : late_stops_) {
    DescribeKind(*node, out);
  }
  late_stops_.clear();
}

void WindowModel::Describe(const NodeState &node,
                           std::vector<Outbound> &out) const {
  const std::size_t first = out.size();
  DescribeKind(node, out);
  if (StopIsLate(node) && first < out.size()) {
    if (auto *box = std::get_if<app::SetBox>(&out.at(first).message)) {
      box->focus_stop = -1;
    }
  }
  const Properties &p = node.Props();
  if (p.tooltip_ever) {
    app::SetTooltip tip;
    tip.window = id_;
    tip.node = node.Id();
    tip.text = p.tooltip;
    tip.beside = p.tooltip_beside != nullptr
                     ? static_cast<std::int32_t>(p.tooltip_beside->Id())
                     : -1;
    out.push_back({.message = std::move(tip), .pixels = nullptr});
  }
}

void WindowModel::DescribeKind(const NodeState &node,
                               std::vector<Outbound> &out) const {
  const Properties &p = node.Props();
  switch (node.NodeKind()) {
    case scene::Kind::kButton: {
      auto set = SetOf<app::SetButton>(id_, node);
      TakeFlex(set, p);
      set.hover_events = p.hover_events;
      out.push_back({.message = std::move(set), .pixels = nullptr});
      break;
    }
    case scene::Kind::kScroll: {
      auto set = SetOf<app::SetScroll>(id_, node);
      set.container = p.container;
      set.axes = p.axes;
      set.keep_center = p.keep_center;
      out.push_back({.message = std::move(set), .pixels = nullptr});
      break;
    }
    case scene::Kind::kList: {
      auto set = SetOf<app::SetList>(id_, node);
      set.container = p.container;
      set.rows = p.rows;
      set.row_height = p.row_height;
      out.push_back({.message = std::move(set), .pixels = nullptr});
      break;
    }
    case scene::Kind::kText:
      out.push_back({.message = TextOf(id_, node), .pixels = nullptr});
      break;
    case scene::Kind::kField:
      out.push_back({.message = FieldOf(id_, node), .pixels = nullptr});
      break;
    case scene::Kind::kSurface:
      PushSurface(id_, node, HeldPixelsOf(node), out);
      break;
    case scene::Kind::kRegion:
      out.push_back(
          {.message = SetOf<app::SetRegion>(id_, node), .pixels = nullptr});
      break;
    default:
      DescribeInput(id_, node, out);
      break;
  }
}

void WindowModel::Emit(NodeState &node, std::vector<Outbound> &out) {
  if (node.announced_) {
    if (node.props_dirty_) {
      if (StopIsLate(node)) {
        late_stops_.push_back(&node);
      }
      Describe(node, out);
      NotePixelsSent(node);
    }
    if (node.field_text_out_) {
      out.push_back({.message = FieldTextOf(id_, node), .pixels = nullptr});
      node.field_text_out_ = false;
    }
    EmitAreaSet(node, out);
    EmitAreaOut(node, out);
    EmitGrid(node, out);
    for (const MotionMessage &motion : node.motions_out_) {
      out.push_back(
          {.message = MotionFor(motion, id_, node), .pixels = nullptr});
    }
  } else {
    if (node.id_ != 0) {
      out.push_back(
          {.message = app::NodeAdd{.window = id_,
                                   .node = node.id_,
                                   .parent = node.Parent()->Id(),
                                   .kind = NodeKindOf(node.NodeKind()),
                                   .row = node.row_,
                                   .before = BeforeOf(node)},
           .pixels = nullptr});
    }
    if (StopIsLate(node)) {
      late_stops_.push_back(&node);
    }
    EmitAll(node, out);
  }
  node.props_dirty_ = false;
  node.motions_out_.clear();
}

// The node's record and its motions as they stand, once it is announced.
void WindowModel::EmitAll(NodeState &node, std::vector<Outbound> &out) {
  Describe(node, out);
  NotePixelsSent(node);
  // The record sends a field's text whole.
  node.field_text_out_ = false;
  // The copy, sealed whole, already holds the edits of an area's text.
  node.area_out_.clear();
  EmitAreaCopy(node, out);
  EmitAreaSet(node, out);
  EmitGridCopy(node, out);
  EmitGrid(node, out);
  for (const MotionMessage &motion : node.motions_) {
    out.push_back({.message = MotionFor(motion, id_, node), .pixels = nullptr});
  }
  node.announced_ = true;
}

void WindowModel::EmitAreaCopy(NodeState &node, std::vector<Outbound> &out) {
  AreaCopy *area = node.Area();
  if (area == nullptr || memory_ == nullptr) {
    return;
  }
  auto replayed = area->Replay(*memory_);
  if (!replayed) {
    text_lost_ = true;
    return;
  }
  if (auto &set = *replayed) {
    PushAreaText(id_, node, *set, out);
  }
}

void WindowModel::EmitGridCopy(NodeState &node,
                               std::vector<Outbound> &out) const {
  GridCopy *grid = node.Grid();
  if (grid == nullptr) {
    return;
  }
  // The worker knows none of the cells, calls or events of the old session;
  // a node not announced yet has no old session, and keeps the app's calls.
  grid->Replay();
  if (node.announced_) {
    node.GridCalls().clear();
    node.Heard().serial = 0;
  }
  const Cell selected = node.Heard().selected;
  if (selected != Cell{.row = 0, .column = 0} && node.GridCalls().empty()) {
    out.push_back({.message = app::SelectCell{.window = id_,
                                              .node = node.Id(),
                                              .row = selected.row,
                                              .column = selected.column},
                   .pixels = nullptr});
  }
}

// The grid's changed cells as a group of `set-cells`, then its calls.
void WindowModel::EmitGrid(NodeState &node, std::vector<Outbound> &out) {
  GridCopy *grid = node.Grid();
  if (grid == nullptr) {
    return;
  }
  node.grid_queued_ = false;
  const auto group = grid->TakeGroup();
  if (!group) {
    // Nothing goes, and the cells stay changed for the next group; the loop
    // tells the app once the flush is over.
    refused_grids_.push_back(node.Id());
  } else {
    const std::optional<CellGroup> &taken = *group;
    for (std::size_t set = 0; taken.has_value() && set < taken->SetCount();
         ++set) {
      out.push_back(
          {.message = SetCellsOf(id_, node.Id(), taken->SetCells(set)),
           .pixels = nullptr});
    }
  }
  for (Message &call : node.GridCalls()) {
    // Each call a grid queues names its window and node, which it didn't know.
    std::visit(
        [&](auto &message) {
          if constexpr (NamesItsNode<decltype(message)>) {
            message.window = id_;
            message.node = node.Id();
          }
        },
        call);
    out.push_back({.message = std::move(call), .pixels = nullptr});
  }
  node.GridCalls().clear();
}

void WindowModel::EmitAreaSet(NodeState &node,
                              std::vector<Outbound> &out) const {
  AreaCopy *area = node.Area();
  if (area == nullptr) {
    return;
  }
  if (auto set = area->TakeToSend()) {
    PushAreaText(id_, node, *set, out);
  }
}

void WindowModel::EmitAreaOut(NodeState &node, std::vector<Outbound> &out) {
  for (AreaOut &one : node.area_out_) {
    if (!one.change) {
      out.push_back({.message = app::SetCaret{.window = id_,
                                              .node = node.Id(),
                                              .caret = one.caret,
                                              .anchor = one.anchor},
                     .pixels = nullptr});
      continue;
    }
    app::ChangeAreaTextOut change{.window = id_,
                                  .node = node.Id(),
                                  .serial = one.serial,
                                  .after = one.after,
                                  .start = one.start,
                                  .end = one.end,
                                  .text = "",
                                  .text_memfd = {.fd = -1, .bytes = 0},
                                  .caret = one.caret,
                                  .anchor = one.anchor};
    std::shared_ptr<const SealedPixels> memory;
    if (one.text.size() <= scene::kMaxAreaEditInlineBytes) {
      change.text = std::move(one.text);
    } else {
      auto sealed = memory_ == nullptr ? std::unexpected(Error::kNoMemory)
                                       : memory_->Seal(one.text);
      if (!sealed) {
        text_lost_ = true;
        continue;
      }
      change.text_memfd =
          app::BorrowedMemfd{.fd = -1, .bytes = sealed->mapped.bytes.size()};
      memory = std::move(sealed->memory);
    }
    out.push_back({.message = std::move(change), .pixels = std::move(memory)});
  }
  node.area_out_.clear();
}

std::vector<Outbound> WindowModel::Flush() {
  std::vector<Outbound> out;
  if (!Dirty()) {
    return out;
  }
  if (!created_) {
    AppendCreation(out);
    created_ = true;
  }
  if (title_dirty_) {
    out.push_back(
        {.message = app::SetTitle{.window = id_, .title = spec_.title},
         .pixels = nullptr});
    title_dirty_ = false;
  }
  for (const std::uint32_t node : removed_) {
    out.push_back({.message = app::NodeRemove{.window = id_, .node = node},
                   .pixels = nullptr});
  }
  removed_.clear();
  // A menu window's scene is the worker's, built from its items (R27): the
  // toolkit sends no node message of it.
  if (!dirty_.empty() && spec_.items.empty()) {
    for (NodeState *node : Walk()) {
      if (dirty_.contains(node->id_)) {
        Emit(*node, out);
      }
    }
    EmitLateStops(out);
  }
  dirty_.clear();
  EmitRequests(out);
  free_.insert(release_after_flush_.begin(), release_after_flush_.end());
  release_after_flush_.clear();
  return out;
}

void WindowModel::RequestFocusOf(std::optional<std::uint32_t> field) {
  if (!focus_) {
    if (!CheckRoom(1)) {
      return;
    }
    pending_->Add(1, focus_.emplace().counted);
  }
  focus_->field = field;
}

void WindowModel::RequestFocus(const NodeState &field) {
  RequestFocusOf(field.id_);
}

void WindowModel::RequestClearFocus() { RequestFocusOf(std::nullopt); }

void WindowModel::MoveFocusWithin(const NodeState &group,
                                  const NodeState &option, bool reveal) {
  // Never refused, so no room is checked: the change it follows is made.
  const auto [at, added] = focus_moves_.try_emplace(group.id_);
  at->second.option = option.id_;
  at->second.reveal = reveal;
  if (added) {
    pending_->Add(1, at->second.counted);
  }
}

// Each group's move, which the worker makes only if the focus is still in the
// group.
void WindowModel::EmitFocusMoves(std::vector<Outbound> &out) {
  for (const auto &[group, move] : focus_moves_) {
    out.push_back(
        {.message = app::FocusField{.window = id_,
                                    .node = move.option,
                                    .within = static_cast<std::int32_t>(group),
                                    .reveal = move.reveal},
         .pixels = nullptr});
  }
  focus_moves_.clear();
}

std::expected<void, Error> WindowModel::RequestScrollOf(
    std::map<std::uint32_t, Scroll> &scrolls, std::uint32_t view,
    std::uint32_t to) {
  auto at = scrolls.find(view);
  if (at == scrolls.end()) {
    if (const auto room = CheckRoom(1); !room) {
      return room;
    }
    at = scrolls.try_emplace(view).first;
    pending_->Add(1, at->second.counted);
  }
  at->second.to = to;
  return {};
}

std::expected<void, Error> WindowModel::RequestScroll(const NodeState &list,
                                                      std::uint32_t row) {
  return RequestScrollOf(scrolls_, list.id_, row);
}

std::expected<void, Error> WindowModel::RequestScrollTo(
    const NodeState &scroll, const NodeState &target) {
  return RequestScrollOf(scroll_tos_, scroll.id_, target.id_);
}

// The focus request or the groups' moves, and the scrolls, go after the nodes'
// messages, which make the nodes they name. A field that is gone or disabled by
// now takes no focus, and a list that holds no such row is not scrolled. A
// request or clear that is sent decides where the focus ends, so no group moves
// it then (controls-state-in-app-part-1 R12).
void WindowModel::EmitRequests(std::vector<Outbound> &out) {
  bool decided = false;
  if (focus_) {
    const NodeState *field = focus_->field ? Find(*focus_->field) : nullptr;
    if (!focus_->field) {
      out.push_back({.message = app::ClearFocus{id_}, .pixels = nullptr});
      decided = true;
    } else if (field != nullptr && field->EnabledInWindow()) {
      out.push_back(
          {.message = app::FocusField{.window = id_, .node = field->Id()},
           .pixels = nullptr});
      decided = true;
    }
  }
  focus_.reset();
  if (decided) {
    focus_moves_.clear();
  }
  EmitFocusMoves(out);
  EmitScrolls(out);
}

// The turn's scrolls: each list to a row it holds, each scroll view to a node
// it still holds.
void WindowModel::EmitScrolls(std::vector<Outbound> &out) {
  for (const auto &[id, scroll] : scrolls_) {
    const std::uint32_t row = scroll.to;
    const NodeState *list = Find(id);
    if (list != nullptr && row < list->Props().rows) {
      out.push_back(
          {.message = app::ScrollToRow{.window = id_, .node = id, .row = row},
           .pixels = nullptr});
    }
  }
  scrolls_.clear();
  for (const auto &[id, scroll] : scroll_tos_) {
    const std::uint32_t target = scroll.to;
    if (Find(id) != nullptr && Find(target) != nullptr) {
      out.push_back(
          {.message =
               app::ScrollTo{.window = id_, .node = id, .target = target},
           .pixels = nullptr});
    }
  }
  scroll_tos_.clear();
}

std::vector<Outbound> WindowModel::Replay() {
  std::vector<Outbound> out;
  AppendCreation(out);
  created_ = true;
  title_dirty_ = false;
  removed_.clear();
  dirty_.clear();
  // The new worker knows none of what the old one was told, removed nodes
  // included, so their ids go free.
  free_.insert(release_after_flush_.begin(), release_after_flush_.end());
  release_after_flush_.clear();
  // The new worker holds no node yet, so a box's Tab stop is late until its
  // own node is sent.
  for (NodeState *node : Walk()) {
    node->announced_ = false;
  }
  for (NodeState *node : Walk()) {
    if (!spec_.items.empty()) {
      continue;
    }
    if (node->id_ != 0) {
      out.push_back(
          {.message = app::NodeAdd{.window = id_,
                                   .node = node->id_,
                                   .parent = node->Parent()->Id(),
                                   .kind = NodeKindOf(node->NodeKind()),
                                   .row = node->row_,
                                   .before = 0},
           .pixels = nullptr});
    }
    if (StopIsLate(*node)) {
      late_stops_.push_back(node);
    }
    EmitAll(*node, out);
    node->props_dirty_ = false;
    node->motions_out_.clear();
  }
  EmitLateStops(out);
  // What the turn asked of focus and scrolling goes with the whole window.
  EmitRequests(out);
  return out;
}

app::CreateWindow WindowModel::Creation() const {
  return app::CreateWindow{
      .window = id_,
      .title = spec_.title,
      .width = size_.width,
      .height = size_.height,
      .min_width = spec_.minimum.width,
      .min_height = spec_.minimum.height,
      .resizable = spec_.resizable,
      .kind = ProtocolKindOf(spec_.kind),
      .x = spec_.at.x,
      .y = spec_.at.y,
      .anchor = spec_.anchor,
      .buttons = spec_.buttons,
      .owner = spec_.owner ? static_cast<std::int32_t>(*spec_.owner) : -1,
      .count = static_cast<std::uint32_t>(spec_.items.size()),
      .submenu_window = spec_.submenu_window
                            ? static_cast<std::int32_t>(*spec_.submenu_window)
                            : -1};
}

void WindowModel::AppendCreation(std::vector<Outbound> &out) const {
  out.push_back({.message = Message{Creation()}, .pixels = nullptr});
  if (!spec_.items.empty()) {
    AppendItemBatches(ListOf::kWindow, id_, spec_.items, out);
  }
  for (const SubmenuList &submenu : spec_.submenus) {
    AppendItemBatches(ListOf::kWindow, id_, submenu.items, out, submenu.item);
  }
}

std::expected<SubmenuPlace, Error> AddSubmenu(
    WindowSpec &spec, std::size_t at, std::span<const SubmenuEntry> entries,
    std::uint32_t &next) {
  if (at >= spec.items.size() || entries.empty()) {
    return std::unexpected(Error::kOutOfRange);
  }
  app::MenuItem &holder = spec.items.at(at);
  if (holder.item == 0 || holder.submenu) {
    return std::unexpected(Error::kOutOfRange);
  }
  holder.submenu = true;
  const SubmenuPlace place{.at = at, .first = next, .count = entries.size()};
  SubmenuList list{.item = holder.item, .items = {}};
  for (const SubmenuEntry &entry : entries) {
    list.items.push_back({.item = entry.title.empty() ? 0 : next,
                          .title = entry.title,
                          .enabled = entry.enabled,
                          .shortcut = entry.shortcut});
    ++next;
  }
  spec.submenus.push_back(std::move(list));
  return place;
}

Message WindowModel::Destroy() const { return app::DestroyWindow{id_}; }

}  // namespace solibre::toolkit::detail
