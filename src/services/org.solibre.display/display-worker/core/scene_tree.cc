#include "scene_tree.h"

// jscpd:ignore-start (each file names the standard headers it uses)
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
// jscpd:ignore-end

#include "drawing/geometry.h"
#include "drawn_text.h"
#include "grid_cells.h"
#include "menu_list.h"
#include "pop_up_menu.h"
#include "protocol/app.h"
#include "scene/grid_geometry.h"
#include "scene/limits.h"
#include "scene/menus.h"
#include "scene/rules.h"
#include "scene/text_check.h"
#include "scene/text_rope.h"
#include "scene/values.h"

namespace solibre::display {
namespace {

using protocol::app::NodeKind;
using protocol::app::Property;

using scene::kBytesPerPixel;
using scene::kMaxStridePadding;
using scene::kMaxSurfaceSide;

std::unexpected<std::string> Problem(std::string text) {
  return std::unexpected(std::move(text));
}

// The problem of a rule the scene's rules say was broken, in their words.
std::unexpected<std::string> Broke(scene::Rule rule) {
  return Problem(std::string(scene::Describe(rule)));
}

std::string Number(std::uint32_t value) { return std::to_string(value); }

// The scene rules' name for a kind of node.
scene::Kind RuleKind(NodeKind kind) {
  static constexpr std::array<std::pair<NodeKind, scene::Kind>, 12> kKinds{{
      {NodeKind::kDivider, scene::Kind::kDivider},
      {NodeKind::kText, scene::Kind::kText},
      {NodeKind::kSurface, scene::Kind::kSurface},
      {NodeKind::kRegion, scene::Kind::kRegion},
      {NodeKind::kButton, scene::Kind::kButton},
      {NodeKind::kField, scene::Kind::kField},
      {NodeKind::kScroll, scene::Kind::kScroll},
      {NodeKind::kList, scene::Kind::kList},
      {NodeKind::kTextArea, scene::Kind::kTextArea},
      {NodeKind::kSwitch, scene::Kind::kSwitch},
      {NodeKind::kChoice, scene::Kind::kChoice},
      {NodeKind::kGrid, scene::Kind::kGrid},
  }};
  const auto *found =
      std::ranges::find(kKinds, kind, &std::pair<NodeKind, scene::Kind>::first);
  return found == kKinds.end() ? scene::Kind::kBox : found->second;  // A box.
}

// Whether a node above `id`, which is in the tree, is a button.
bool IsUnderButton(const Tree &tree, NodeId id) {
  while (id != 0) {
    id = tree.Find(id)->parent;
    if (tree.Find(id)->kind == NodeKind::kButton) {
      return true;
    }
  }
  return false;
}

// A grid with every property at its starting value, its table and group made
// through `allocator`.
GridProps StartingGrid(scene::RopeAllocator &allocator) {
  GridProps grid;
  grid.cells = std::make_shared<GridCells>(allocator);
  grid.group = std::make_shared<GridGroup>(allocator);
  return grid;
}

// The starting properties of the kinds that edit, scroll or choose.
Props StartingControl(NodeKind kind, scene::RopeAllocator &allocator) {
  switch (kind) {
    case NodeKind::kField:
      return FieldProps{};
    case NodeKind::kScroll:
      return ScrollProps{};
    case NodeKind::kList:
      return ListProps{};
    case NodeKind::kTextArea:
      return AreaProps{};
    case NodeKind::kSwitch:
      return SwitchProps{};
    case NodeKind::kChoice:
      return ChoiceProps{};
    case NodeKind::kDivider:
      return DividerProps{};
    case NodeKind::kGrid:
      return StartingGrid(allocator);
    default:  // A box.
      return BoxProps{};
  }
}

// A node of that kind with every property at its starting value.
Props StartingProps(NodeKind kind, scene::RopeAllocator &allocator) {
  switch (kind) {
    case NodeKind::kText:
      return TextProps{};
    case NodeKind::kSurface:
      return SurfaceProps{};
    case NodeKind::kRegion:
      return RegionProps{};
    case NodeKind::kButton:
      return ButtonProps{};
    default:
      return StartingControl(kind, allocator);
  }
}

// An offset, parsed; an empty one is the property's default, 0.
std::expected<scene::Offset, std::string> ParseOffsetOrDefault(
    const std::string &text, const char *property) {
  if (text.empty()) {
    return scene::Offset{};
  }
  auto parsed = scene::ParseOffset(text);
  if (!parsed) {
    return Problem(std::string(property) + ": " + parsed.error());
  }
  return *parsed;
}

// The item's properties, parsed, or the problem with them.
std::expected<Item, std::string> ParseItem(const protocol::app::Item &wire) {
  if (const auto role = scene::CheckRole(wire.role); !role) {
    return Broke(role.error());
  }
  const scene::ItemBounds bounds{.min_width = wire.min_width,
                                 .max_width = wire.max_width,
                                 .min_height = wire.min_height,
                                 .max_height = wire.max_height};
  if (const auto fits = scene::CheckItem(bounds); !fits) {
    return Broke(fits.error());
  }
  auto offset_x = ParseOffsetOrDefault(wire.offset_x, "offset-x");
  if (!offset_x) {
    return Problem(offset_x.error());
  }
  auto offset_y = ParseOffsetOrDefault(wire.offset_y, "offset-y");
  if (!offset_y) {
    return Problem(offset_y.error());
  }
  Item item;
  item.role = wire.role;
  item.label = wire.label;
  item.opacity = wire.opacity;
  item.offset_x = *offset_x;
  item.offset_y = *offset_y;
  item.x = wire.x;
  item.y = wire.y;
  item.width = wire.width;
  item.height = wire.height;
  item.min_width = wire.min_width;
  item.min_height = wire.min_height;
  item.max_width = wire.max_width;
  item.max_height = wire.max_height;
  item.grow = wire.grow;
  item.shrink = wire.shrink;
  item.align_self = wire.align_self;
  item.enabled = wire.enabled;
  item.selection_focus = wire.selection_focus;
  item.focus_ring = wire.focus_ring;
  item.overlay = wire.overlay;
  return item;
}

// A spacing, parsed, or the problem with it, named for the property; an empty
// one is the property's default, 0.
std::expected<scene::Quantity, std::string> ParseSpace(const std::string &text,
                                                       const char *property) {
  if (text.empty()) {
    return scene::Quantity{};
  }
  auto parsed = scene::ParseSpacing(text);
  if (!parsed) {
    return Problem(std::string(property) + ": " + parsed.error());
  }
  return *parsed;
}

// Whether a bit of a wire flag set is on: bit 0 is the least significant.
bool HasBit(std::uint8_t flags, unsigned bit) {
  return ((flags >> bit) & 1U) != 0;
}

// The bit of each corner in `radius-corners` and of each edge in
// `border-edges`, as the protocol (app.kdl) says and the toolkit's `sides.cc`
// encodes them.
inline constexpr unsigned kTopLeftBit = 0;
inline constexpr unsigned kTopRightBit = 1;
inline constexpr unsigned kBottomRightBit = 2;
inline constexpr unsigned kBottomLeftBit = 3;
inline constexpr unsigned kTopBit = 0;
inline constexpr unsigned kRightBit = 1;
inline constexpr unsigned kBottomBit = 2;
inline constexpr unsigned kLeftBit = 3;

// A container's properties, parsed, or the problem with them.
std::expected<Container, std::string> ParseContainer(
    const protocol::app::Container &wire) {
  Container container;
  container.fill = wire.fill;
  container.border = wire.border;
  container.border_width = wire.border_width;
  container.radius = wire.radius;
  container.clip = wire.clip;
  container.radius_corners = {
      .top_left = HasBit(wire.radius_corners, kTopLeftBit),
      .top_right = HasBit(wire.radius_corners, kTopRightBit),
      .bottom_right = HasBit(wire.radius_corners, kBottomRightBit),
      .bottom_left = HasBit(wire.radius_corners, kBottomLeftBit)};
  container.border_edges = {.top = HasBit(wire.border_edges, kTopBit),
                            .right = HasBit(wire.border_edges, kRightBit),
                            .bottom = HasBit(wire.border_edges, kBottomBit),
                            .left = HasBit(wire.border_edges, kLeftBit)};
  const std::array<std::pair<const std::string *, scene::Quantity *>, 4> sides{
      {{&wire.padding_top, &container.padding.top},
       {&wire.padding_right, &container.padding.right},
       {&wire.padding_bottom, &container.padding.bottom},
       {&wire.padding_left, &container.padding.left}}};
  for (const auto &[text, into] : sides) {
    auto parsed = ParseSpace(*text, "padding");
    if (!parsed) {
      return Problem(parsed.error());
    }
    *into = *parsed;
  }
  return container;
}

// A box's or button's flexible layout, parsed, or the problem with it.
template <typename Message>
std::expected<Flex, std::string> ParseFlex(const Message &m) {
  auto gap = ParseSpace(m.gap, "gap");
  if (!gap) {
    return Problem(gap.error());
  }
  return Flex{m.direction, m.justify, m.align, *gap};
}

// The bytes of text a node holds, which a window's limit counts.
std::size_t TextBytesOf(const Node &node) {
  if (const auto *text = std::get_if<TextProps>(&node.props)) {
    return text->text.size();
  }
  if (const auto *field = std::get_if<FieldProps>(&node.props)) {
    return field->text.size() + field->placeholder.size();
  }
  return 0;
}

std::size_t MotionsOf(const Node &node) {
  return node.transitions.size() + node.animations.size();
}

// What a window's tree holds, which each change is checked against.
scene::WindowCounts CountsOf(const Tree &tree) {
  scene::WindowCounts counts;
  counts.nodes = tree.Size();
  for (const NodeId id : tree.Ids()) {
    const Node &node = *tree.Find(id);
    counts.text_bytes += TextBytesOf(node);
    counts.motions += MotionsOf(node);
    counts.text_areas += node.kind == NodeKind::kTextArea ? 1 : 0;
    counts.grids += node.kind == NodeKind::kGrid ? 1 : 0;
  }
  return counts;
}

// Changes a count by a size that was and a size that is.
void Replace(std::size_t &count, std::size_t was, std::size_t is) {
  count = count - was + is;
}

// A size that grows: how many bytes more.
std::size_t Added(std::size_t was, std::size_t is) {
  return is > was ? is - was : 0;
}

}  // namespace

const Container *ContainerOf(const Node &node) {
  const Container *container = nullptr;
  std::visit(
      [&](const auto &props) {
        if constexpr (requires { props.container; }) {
          container = &props.container;
        }
      },
      node.props);
  return container;
}

bool IsFrame(NodeId id, const Node &node) {
  return id == 0 || node.kind == NodeKind::kScroll ||
         node.kind == NodeKind::kList;
}

Tree::Tree(int width, int height) : width_(width), height_(height) {
  nodes_.emplace(0, Node{});
}

const Node *Tree::Find(NodeId id) const {
  const auto found = nodes_.find(id);
  return found == nodes_.end() ? nullptr : &found->second;
}

Node *Tree::Mutable(NodeId id) {
  const auto found = nodes_.find(id);
  return found == nodes_.end() ? nullptr : &found->second;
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

std::vector<NodeId> Tree::Ids() const {
  std::vector<NodeId> ids;
  ids.reserve(nodes_.size());
  for (const auto &entry : nodes_) {
    ids.push_back(entry.first);
  }
  return ids;
}

// `hello`, `join` and `commit` are the session's and the worker's, not a
// change of a scene.
template <typename Other>
std::expected<void, std::string> SceneTrees::Handle(const Other & /*message*/) {
  return Problem("not a change of a scene");
}

// NOLINTNEXTLINE(misc-no-recursion): a menu window's build applies messages
std::expected<void, std::string> SceneTrees::Apply(
    const protocol::app::FromApp &message, const SurfacePixels &pixels,
    const MappedText &text) {
  // A list's batches and end are no change of their own (R42).
  if (const auto *batch = std::get_if<protocol::app::MenuItems>(&message)) {
    return Handle(*batch);
  }
  if (const auto *end = std::get_if<protocol::app::MenuItemsEnd>(&message)) {
    return Handle(*end);
  }
  if (const auto room = scene::CheckChanges(changes_); !room) {
    return Broke(room.error());
  }
  const auto *surface = std::get_if<protocol::app::SetSurface>(&message);
  const auto *set = std::get_if<protocol::app::SetAreaText>(&message);
  const auto *change = std::get_if<protocol::app::ChangeAreaText>(&message);
  std::expected<void, std::string> done;
  if (surface != nullptr) {
    done = Handle(*surface, pixels);
  } else if (set != nullptr) {
    done = Handle(*set, text);
  } else if (change != nullptr) {
    done = Handle(*change, text);
  } else {
    done = std::visit([this](const auto &one) { return Handle(one); }, message);
  }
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
  // A group kept for the commit is the transaction's, which is dropped.
  for (auto &[id, window] : committed_) {
    for (const NodeId node : window.tree.Ids()) {
      if (const auto *grid =
              std::get_if<GridProps>(&window.tree.Mutable(node)->props)) {
        grid->group->Clear();
      }
    }
  }
  for (const auto &[id, window] : committed_) {
    pending_.emplace(id, Pending{.window = window,
                                 .fresh = false,
                                 .touched = {},
                                 .removed = {},
                                 .motion_sent = {},
                                 .counts = CountsOf(window.tree),
                                 .focus = {},
                                 .scrolls = {},
                                 .moves = {}});
  }
  pending_menus_ = menus_;
  gathering_.Drop();
  held_menu_.reset();
  held_window_.reset();
  changes_ = 0;
}

// The begin of a menu's list: the entries follow as `menu-items` and the
// menu is set at `menu-items-end` (R42).
std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetMenu &message) {
  if (message.menu >= scene::kMaxMenus) {
    return Broke(scene::Rule::kTooManyMenus);
  }
  if (auto begun = gathering_.Begin(kMenuBarList, message.menu, message.count);
      !begun) {
    return begun;
  }
  held_menu_ = message;
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::MenuItems &message) {
  // A submenu's list has no begin: its first batch begins it.
  if (message.list != 0 && !gathering_.Gathering()) {
    if (auto begun = gathering_.Begin(message.kind, message.target,
                                      message.count, message.list);
        !begun) {
      return begun;
    }
  }
  return gathering_.Add(message);
}

// Holds `items` as the submenu of the item `end.list` of the menu window
// `end.target`, which a submenu list follows.
std::expected<void, std::string> SceneTrees::SetWindowSubmenu(
    const protocol::app::MenuItemsEnd &end,
    std::optional<std::vector<scene::MenuItemSpec>> items) {
  const auto menu = built_menus_.find(end.target);
  if (menu == built_menus_.end()) {
    return Problem("a submenu's list is of no menu window that is made");
  }
  if (!items) {
    return {};
  }
  if (!menu->second.SetSubmenu(end.list, *std::move(items))) {
    return Problem("menu-items-end names item " + Number(end.list) +
                   ", which opens no submenu");
  }
  return {};
}

// Holds `items` as the submenu of the item `end.list` of the pending menu
// `end.target`; none when the memory couldn't hold the list, so the last one
// shown stays.
std::expected<void, std::string> SceneTrees::SetSubmenu(
    const protocol::app::MenuItemsEnd &end,
    std::optional<std::vector<scene::MenuItemSpec>> items) {
  if (end.kind == kMenuWindowList) {
    return SetWindowSubmenu(end, std::move(items));
  }
  if (end.kind != kMenuBarList || end.target >= pending_menus_.Menus().size()) {
    return Problem("a submenu's list is of no menu that is set");
  }
  std::vector<scene::MenuItemSpec> list;
  if (items.has_value()) {
    list = *std::move(items);
  } else {
    // The memory couldn't hold the list: the entries last shown stay (R42).
    const scene::MenuItemSpec *shown = menus_.Find(end.list);
    if (shown != nullptr && shown->is_submenu) {
      list = shown->submenu;
    }
  }
  if (!pending_menus_.SetSubmenu(end.target, end.list, std::move(list))) {
    return Problem("menu-items-end names item " + Number(end.list) +
                   ", which opens no submenu");
  }
  return {};
}

// NOLINTNEXTLINE(misc-no-recursion): the end of a window's list builds it
std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::MenuItemsEnd &message) {
  if (message.list != 0 && !gathering_.Gathering()) {
    // A submenu with no item has no batch: its end alone is the list.
    if (auto begun =
            gathering_.Begin(message.kind, message.target, 0, message.list);
        !begun) {
      return begun;
    }
  }
  auto list = gathering_.End(message);
  if (!list) {
    return std::unexpected(std::move(list.error()));
  }
  if (message.list != 0) {
    return SetSubmenu(message, *std::move(list));
  }
  const auto menu = std::exchange(held_menu_, std::nullopt);
  const auto window = std::exchange(held_window_, std::nullopt);
  if (!*list) {
    // The memory can't hold it, so the last list shown stays.
    return {};
  }
  // Held when `!*list` was false above.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  auto items = std::move(**list);
  if (menu) {
    if (!pending_menus_.Set(
            menu->menu,
            scene::MenuSpec{.title = menu->title, .items = std::move(items)})) {
      return Problem("set-menu " + Number(menu->menu) +
                     " is past the menus of the app");
    }
    return {};
  }
  if (!window) {
    return {};
  }
  return Create(*window, std::move(items));
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::RemoveMenu &message) {
  pending_menus_.RemoveFrom(message.menu);
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetApp &message) {
  pending_menus_.SetSettings(message.settings);
  return {};
}

std::expected<void, std::string> SceneTrees::CheckPendingMenus() {
  if (gathering_.Gathering()) {
    // A list left open at the commit is never made (R42).
    DropPending();
    return Problem("a list of menu items is still open at the commit");
  }
  const auto checked = scene::CheckMenus(pending_menus_);
  if (!checked) {
    pending_menus_ = menus_;
    return Broke(checked.error());
  }
  return {};
}

namespace {

// Whether the kind is one of the desktop's: a `bar`, a `dock` or a `menu`.
// R27: a `menu` window has its items, and no other window has any; they are
// the rules of a pop-up's.
std::optional<std::string> ItemsProblem(
    const protocol::app::CreateWindow &m,
    const std::vector<scene::MenuItemSpec> &items) {
  const bool is_menu = m.kind == protocol::app::WindowKind::kMenu;
  const auto has_items = scene::CheckWindowHasItems(
      is_menu ? scene::WindowKind::kMenu : scene::WindowKind::kNormal,
      !items.empty());
  if (!has_items) {
    return std::string(scene::Describe(has_items.error()));
  }
  if (items.empty()) {
    return std::nullopt;
  }
  if (const auto checked = scene::CheckMenuWindowItems(items); !checked) {
    return std::string(scene::Describe(checked.error()));
  }
  return std::nullopt;
}

bool IsDesktopKind(protocol::app::WindowKind kind) {
  using protocol::app::WindowKind;
  return kind == WindowKind::kBar || kind == WindowKind::kDock ||
         kind == WindowKind::kMenu;
}

}  // namespace

// A menu window's items come after it, as a list: it is made at the list's
// end (R42). Any other window is made at once.
std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::CreateWindow &message) {
  if (message.kind != protocol::app::WindowKind::kMenu) {
    if (message.count != 0) {
      const auto has_items =
          scene::CheckWindowHasItems(scene::WindowKind::kNormal, true);
      return Problem(std::string(scene::Describe(has_items.error())));
    }
    return Create(message, {});
  }
  if (auto begun =
          gathering_.Begin(kMenuWindowList, message.window, message.count);
      !begun) {
    return begun;
  }
  held_window_ = message;
  return {};
}

// R43: a menu window's room runs from its top, the bar's bottom for an
// anchored menu, to the screen's bottom.
void SceneTrees::FitToScreen(PopUpMenu &menu,
                             const protocol::app::CreateWindow &message) const {
  constexpr int kBarBottom = 28;
  if (screen_height_ > 0) {
    menu.Fit(screen_height_ - (message.anchor >= 0 ? kBarBottom : message.y));
  }
}

namespace {

// The window the message's menu opens its submenu in, or 0 for none.
WindowId SubmenuWindowOf(const protocol::app::CreateWindow &message) {
  return message.submenu_window < 0
             ? 0
             : static_cast<WindowId>(message.submenu_window);
}

}  // namespace

// NOLINTNEXTLINE(misc-no-recursion): a menu window's build applies messages
std::expected<void, std::string> SceneTrees::Create(
    const protocol::app::CreateWindow &message,
    std::vector<scene::MenuItemSpec> items) {
  if (pending_.contains(message.window)) {
    return Problem("window " + Number(message.window) + " is in use");
  }
  if (const auto room = scene::CheckWindowCount(pending_.size()); !room) {
    return Broke(room.error());
  }
  if (const auto problem = OptionsProblem(message, items)) {
    return Problem(*problem);
  }
  if (const auto problem = SizeProblem(message)) {
    return Problem(*problem);
  }
  if (!scene::CheckDevicePixelsAcross(DevicePixels(message.width, scale_)) ||
      !scene::CheckDevicePixelsAcross(DevicePixels(message.height, scale_))) {
    return Problem("window " + Number(message.window) +
                   " is more than 8192 device pixels across");
  }
  std::int64_t total = DevicePixelsOf(message.width, message.height);
  for (const auto &[id, window] : pending_) {
    total +=
        DevicePixelsOf(window.window.tree.Width(), window.window.tree.Height());
  }
  if (const auto room = scene::CheckTotalDevicePixels(total); !room) {
    return Broke(room.error());
  }
  Window window{.title = message.title,
                .tree = Tree(message.width, message.height),
                .min_width = message.min_width,
                .min_height = message.min_height,
                .resizable = message.resizable,
                .kind = message.kind,
                .x = message.x,
                .y = message.y,
                .anchor = message.anchor,
                .buttons = message.buttons,
                .owner = OwnerOf(message)};
  window.built = !items.empty();
  window.submenu_window = SubmenuWindowOf(message);
  const scene::WindowCounts counts = CountsOf(window.tree);
  pending_.emplace(message.window, Pending{.window = std::move(window),
                                           .fresh = true,
                                           .touched = {},
                                           .removed = {},
                                           .motion_sent = {},
                                           .counts = counts,
                                           .focus = {},
                                           .scrolls = {},
                                           .moves = {}});
  if (items.empty()) {
    return {};
  }
  // Checked in `OptionsProblem`, so the menu is made.
  auto menu = PopUpMenu::MakeMenuWindow(std::move(items));
  FitToScreen(*menu, message);
  return BuildMenu(message.window, *std::move(menu));
}

// Applies the messages that build a menu's tree, which are the worker's own.
// NOLINTNEXTLINE(misc-no-recursion): they are applied by `Apply`
std::expected<void, std::string> SceneTrees::BuildMenu(WindowId window,
                                                       PopUpMenu menu) {
  building_ = true;
  // The menu's messages are the worker's, not changes the app made.
  const std::size_t changes = changes_;
  std::expected<void, std::string> built;
  for (const protocol::app::FromApp &message : menu.Build(window)) {
    built = Apply(message);
    if (!built) {
      break;
    }
  }
  building_ = false;
  changes_ = changes;
  if (built) {
    built_menus_.insert_or_assign(window, std::move(menu));
  }
  return built;
}

// A desktop window's own rules, or a normal or panel window's minimum.
std::optional<std::string> SceneTrees::SizeProblem(
    const protocol::app::CreateWindow &message) const {
  if (IsDesktopKind(message.kind)) {
    if (const auto problem = DesktopWindowProblem(message)) {
      return problem;
    }
    return std::nullopt;
  }
  if (const auto fits = scene::CheckWindowMinimum(
          message.min_width, message.min_height, message.width, message.height);
      !fits) {
    return std::string(scene::Describe(fits.error()));
  }
  return std::nullopt;
}

// A window's owner, or 0 for none.
WindowId SceneTrees::OwnerOf(const protocol::app::CreateWindow &m) {
  return m.owner < 0 ? 0 : static_cast<WindowId>(m.owner);
}

// R14: a panel window is not the desktop's, and an owner is the sender's own
// shown normal window, and not the desktop's.
std::optional<std::string> SceneTrees::OptionsProblem(
    const protocol::app::CreateWindow &m,
    const std::vector<scene::MenuItemSpec> &items) const {
  using protocol::app::WindowKind;
  const bool from_desktop = role_ != nullptr && role_->Desktop();
  if (m.kind == WindowKind::kPanel) {
    if (const auto fits = scene::CheckPanelFrom(from_desktop); !fits) {
      return std::string(scene::Describe(fits.error()));
    }
  }
  if (const auto problem = ItemsProblem(m, items)) {
    return problem;
  }
  if (m.owner < 0) {
    return std::nullopt;
  }
  const WindowId owner = OwnerOf(m);
  const auto shown = committed_.find(owner);
  const bool is_shown_normal_window =
      shown != committed_.end() && pending_.contains(owner) &&
      shown->second.kind == WindowKind::kNormal && !shown->second.pop_up;
  if (const auto fits = scene::CheckOwner(from_desktop, is_shown_normal_window);
      !fits) {
    return std::string(scene::Describe(fits.error()));
  }
  return std::nullopt;
}

std::optional<std::string> SceneTrees::DesktopWindowProblem(
    const protocol::app::CreateWindow &m) const {
  using protocol::app::WindowKind;
  if (role_ == nullptr || !role_->Desktop()) {
    return "a desktop window from an app that is not the desktop";
  }
  const auto count = std::ranges::count_if(pending_, [&m](const auto &entry) {
    return entry.second.window.kind == m.kind;
  });
  // A menu, its submenu and a menu of the dock's own: three (R36).
  if (count >= (m.kind == WindowKind::kMenu ? 3 : 1)) {
    return "more desktop windows of its kind than the limit";
  }
  if (m.anchor >= 0) {
    return AnchorProblem(m);
  }
  if (m.width == 0 || m.height == 0) {
    return "a desktop window of no size and no anchor";
  }
  return std::nullopt;
}

std::optional<std::string> SceneTrees::AnchorProblem(
    const protocol::app::CreateWindow &m) const {
  using protocol::app::WindowKind;
  if (m.kind != WindowKind::kMenu || m.width != 0 || m.height != 0) {
    return "an anchor on a window that is not a fitted menu";
  }
  const auto bar = std::ranges::find_if(committed_, [](const auto &entry) {
    return entry.second.kind == WindowKind::kBar;
  });
  if (bar == committed_.end() || m.anchor == 0 ||
      bar->second.tree.Find(static_cast<NodeId>(m.anchor)) == nullptr) {
    return "an anchor that is no node of the bar";
  }
  return std::nullopt;
}

void SceneTrees::Fit(WindowId id, int x, int y, int width, int height) {
  const auto fit = [&](Window &window) {
    window.x = x;
    window.y = y;
    window.tree.width_ = width;
    window.tree.height_ = height;
  };
  if (const auto found = committed_.find(id); found != committed_.end()) {
    fit(found->second);
  }
  if (const auto found = pending_.find(id); found != pending_.end()) {
    fit(found->second.window);
  }
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::DestroyWindow &message) {
  if (pending_.erase(message.window) == 0) {
    return Problem("window " + Number(message.window) + " is not in use");
  }
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetTitle &message) {
  const auto found = PendingOf(message.window);
  if (!found) {
    return Problem(found.error());
  }
  (*found)->window.title = message.title;
  return {};
}

namespace {

// Whether the window may hold one more node of the kind, for the kinds with a
// limit of their own.
std::expected<void, scene::Rule> CheckKindCount(
    const scene::WindowCounts &counts, NodeKind kind) {
  if (kind == NodeKind::kTextArea) {
    return counts.CheckTextArea();
  }
  if (kind == NodeKind::kGrid) {
    return counts.CheckGrid();
  }
  return {};
}

// Counts a node of the kind added.
void CountKind(scene::WindowCounts &counts, NodeKind kind) {
  counts.text_areas += kind == NodeKind::kTextArea ? 1 : 0;
  counts.grids += kind == NodeKind::kGrid ? 1 : 0;
}

}  // namespace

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
  window.counts.nodes = tree.Size();
  const scene::Kind parent_kind = RuleKind(parent->kind);
  auto place = parent->children.end();
  if (message.before != 0) {
    place = std::ranges::find(parent->children, message.before);
  }
  const bool is_child = place != parent->children.end();
  std::expected<void, scene::Rule> allowed =
      scene::CheckChild(parent_kind, RuleKind(message.kind),
                        parent->children.size())
          .and_then([&] { return window.counts.CheckNode(); })
          .and_then(
              [&] { return scene::CheckDepth(tree.DepthOf(message.parent)); })
          .and_then([&] {
            return scene::CheckBefore(message.before, parent_kind, is_child);
          })
          .and_then(
              [&] { return CheckKindCount(window.counts, message.kind); });
  if (const auto *list = std::get_if<ListProps>(&parent->props)) {
    const bool held = std::ranges::any_of(parent->children, [&](NodeId id) {
      return tree.Find(id)->row == message.row;
    });
    allowed = allowed.and_then(
        [&] { return scene::CheckRow(message.row, list->rows, held); });
  }
  if (!allowed) {
    return Broke(allowed.error());
  }
  parent->children.insert(place, message.node);
  Node node;
  node.kind = message.kind;
  node.parent = message.parent;
  node.row = message.row;
  node.props = StartingProps(message.kind, *allocator_);
  tree.nodes_.emplace(message.node, std::move(node));
  window.touched.insert({message.node, message.parent});
  window.counts.nodes = tree.Size();
  CountKind(window.counts, message.kind);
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
  scene::WindowCounts &counts = (*pending)->counts;
  for (const NodeId id : tree.Subtree(message.node)) {
    (*pending)->touched.insert(id);
    (*pending)->removed.insert(id);
    counts.text_bytes -= TextBytesOf(*tree.Find(id));
    counts.motions -= MotionsOf(*tree.Find(id));
    counts.text_areas -= tree.Find(id)->kind == NodeKind::kTextArea ? 1 : 0;
    counts.grids -= tree.Find(id)->kind == NodeKind::kGrid ? 1 : 0;
    tree.nodes_.erase(id);
  }
  counts.nodes = tree.Size();
  return {};
}

std::expected<SceneTrees::Pending *, std::string> SceneTrees::PendingOf(
    WindowId window) {
  const auto found = pending_.find(window);
  if (found == pending_.end()) {
    return Problem("window " + Number(window) + " is not in use");
  }
  if (found->second.window.built && !building_) {
    return Broke(scene::Rule::kPopUpTreeMessage);
  }
  return &found->second;
}

std::expected<void, std::string> SceneTrees::ChargeText(WindowId window,
                                                        const Node &node,
                                                        std::size_t after) {
  scene::WindowCounts &counts = (*PendingOf(window))->counts;
  const std::size_t before = TextBytesOf(node);
  if (const auto room = counts.CheckText(Added(before, after)); !room) {
    return Broke(room.error());
  }
  Replace(counts.text_bytes, before, after);
  return {};
}

std::expected<Node *, std::string> SceneTrees::TargetAny(WindowId window,
                                                         NodeId node) {
  const auto pending = PendingOf(window);
  if (!pending) {
    return Problem(pending.error());
  }
  Node *target = (*pending)->window.tree.Mutable(node);
  if (target == nullptr) {
    return Problem("node " + Number(node) + " is not in use");
  }
  (*pending)->touched.insert(node);
  return target;
}

std::expected<Node *, std::string> SceneTrees::Target(WindowId window,
                                                      NodeId node,
                                                      NodeKind kind) {
  const auto target = TargetAny(window, node);
  if (target && (*target)->kind != kind) {
    return Problem("node " + Number(node) + " is of another kind");
  }
  return target;
}

std::expected<AreaProps *, std::string> SceneTrees::AreaTarget(WindowId window,
                                                               NodeId node) {
  const auto target = Target(window, node, NodeKind::kTextArea);
  if (!target) {
    return Problem(target.error());
  }
  return &std::get<AreaProps>((*target)->props);
}

namespace {

// What every container kind's set takes: the item and the container, parsed.
struct Common {
  Item item;
  Container container;
};

template <typename Message>
std::expected<Common, std::string> ParseCommon(const Message &m) {
  auto item = ParseItem(m.item);
  if (!item) {
    return Problem(item.error());
  }
  auto container = ParseContainer(m.container);
  if (!container) {
    return Problem(container.error());
  }
  return Common{*std::move(item), *std::move(container)};
}

}  // namespace

namespace {

// Sets a container node's item and its properties, which `make` builds from
// the container and the flex the message holds.
template <typename Message, typename Make>
std::expected<void, std::string> SetFlexNode(Node &target, const Message &m,
                                             Make make) {
  auto common = ParseCommon(m);
  if (!common) {
    return Problem(common.error());
  }
  auto flex = ParseFlex(m);
  if (!flex) {
    return Problem(flex.error());
  }
  target.item = std::move(common->item);
  target.props = make(std::move(common->container), *flex);
  return {};
}

// Sets a node's item from the message's, alone.
std::expected<void, std::string> SetItem(Node &target,
                                         const protocol::app::Item &raw) {
  auto item = ParseItem(raw);
  if (!item) {
    return Problem(item.error());
  }
  target.item = *std::move(item);
  return {};
}

}  // namespace

bool IsBelow(const Tree &tree, NodeId node, NodeId box) {
  const Node *found = tree.Find(node);
  while (found != nullptr && node != 0) {
    if (found->parent == box) {
      return true;
    }
    node = found->parent;
    found = tree.Find(node);
  }
  return false;
}

bool IsHidden(const Node &node) {
  const auto *box = std::get_if<BoxProps>(&node.props);
  return box != nullptr && box->hidden;
}

bool IsHiddenIn(const Tree &tree, NodeId id) {
  const Node *node = tree.Find(id);
  while (node != nullptr) {
    if (IsHidden(*node)) {
      return true;
    }
    if (id == 0) {
      break;
    }
    id = node->parent;
    node = tree.Find(id);
  }
  return false;
}

bool OwnEnabled(const Node &node) { return node.item.enabled; }

bool IsEnabledIn(const Tree &tree, NodeId id) {
  const Node *node = tree.Find(id);
  if (node == nullptr) {
    return false;
  }
  while (node != nullptr) {
    if (!OwnEnabled(*node)) {
      return false;
    }
    if (id == 0) {
      break;
    }
    id = node->parent;
    node = tree.Find(id);
  }
  return true;
}

std::optional<NodeId> LinkedControl(const Tree &tree, NodeId label) {
  const Node *node = tree.Find(label);
  const auto *text =
      node == nullptr ? nullptr : std::get_if<TextProps>(&node->props);
  if (text == nullptr || text->label_for < 0) {
    return std::nullopt;
  }
  const auto control = static_cast<NodeId>(text->label_for);
  const Node *named = tree.Find(control);
  if (named == nullptr || named->kind == NodeKind::kText) {
    return std::nullopt;
  }
  return control;
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetBox &m) {
  auto target = Target(m.window, m.node, NodeKind::kBox);
  if (!target) {
    return Problem(target.error());
  }
  const Tree &tree = (*PendingOf(m.window))->window.tree;
  if (const auto stop = scene::CheckFocusStop(
          m.focus_stop,
          IsBelow(tree, static_cast<NodeId>(m.focus_stop), m.node));
      !stop) {
    return Broke(stop.error());
  }
  if (const auto placed = scene::CheckPointerBox(
          IsUnderButton(tree, m.node), m.pointer_buttons, m.focusable);
      !placed) {
    return Broke(placed.error());
  }
  return SetFlexNode(**target, m, [&m](Container container, const Flex &flex) {
    return BoxProps{.container = std::move(container),
                    .flex = flex,
                    .hidden = m.hidden,
                    .focus_stop = m.focus_stop,
                    .report_size = m.report_size,
                    .pointer_buttons = m.pointer_buttons,
                    .keep_drags = m.keep_drags,
                    .focusable = m.focusable,
                    .takes_ring = m.takes_ring};
  });
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetButton &m) {
  auto target = Target(m.window, m.node, NodeKind::kButton);
  if (!target) {
    return Problem(target.error());
  }
  return SetFlexNode(**target, m, [&m](Container container, const Flex &flex) {
    return ButtonProps{.container = std::move(container),
                       .flex = flex,
                       .hover_events = m.hover_events};
  });
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetScroll &m) {
  auto target = Target(m.window, m.node, NodeKind::kScroll);
  if (!target) {
    return Problem(target.error());
  }
  auto common = ParseCommon(m);
  if (!common) {
    return Problem(common.error());
  }
  (*target)->item = std::move(common->item);
  (*target)->props = ScrollProps{.container = std::move(common->container),
                                 .axes = m.axes,
                                 .keep_center = m.keep_center};
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetList &m) {
  auto target = Target(m.window, m.node, NodeKind::kList);
  if (!target) {
    return Problem(target.error());
  }
  auto common = ParseCommon(m);
  if (!common) {
    return Problem(common.error());
  }
  const Tree &tree = (*PendingOf(m.window))->window.tree;
  std::optional<std::uint32_t> highest;
  for (const NodeId id : (*target)->children) {
    const std::uint32_t row = tree.Find(id)->row;
    highest = highest ? std::max(*highest, row) : row;
  }
  if (const auto above = scene::CheckRowsAgainst(m.rows, highest); !above) {
    return Broke(above.error());
  }
  (*target)->item = std::move(common->item);
  (*target)->props = ListProps{.container = std::move(common->container),
                               .rows = m.rows,
                               .row_height = m.row_height};
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetText &m) {
  auto target = Target(m.window, m.node, NodeKind::kText);
  if (!target) {
    return Problem(target.error());
  }
  auto item = ParseItem(m.item);
  if (!item) {
    return Problem(item.error());
  }
  if (const auto fits = scene::CheckText(m.text); !fits) {
    return Broke(fits.error());
  }
  scene::WindowCounts &counts = (*PendingOf(m.window))->counts;
  const std::size_t was = TextBytesOf(**target);
  if (const auto room = counts.CheckText(Added(was, m.text.size())); !room) {
    return Broke(room.error());
  }
  Replace(counts.text_bytes, was, m.text.size());
  (*target)->item = *std::move(item);
  (*target)->props = TextProps{.text = m.text,
                               .font = m.font,
                               .colour = m.colour,
                               .align = m.align,
                               .wrap = m.wrap,
                               .max_lines = m.max_lines,
                               .overflow = m.overflow,
                               .label_for = m.label_for};
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetField &m) {
  auto target = Target(m.window, m.node, NodeKind::kField);
  if (!target) {
    return Problem(target.error());
  }
  auto common = ParseCommon(m);
  if (!common) {
    return Problem(common.error());
  }
  const FieldProps &was = std::get<FieldProps>((*target)->props);
  if (const auto fits = scene::CheckFieldText(m.text, m.max_length); !fits) {
    return Broke(fits.error());
  }
  FieldProps field{.container = std::move(common->container),
                   .text = m.text,
                   .placeholder = m.placeholder,
                   .font = m.font,
                   .colour = m.colour,
                   .max_length = m.max_length,
                   .first_focus = m.first_focus};
  // A text this set changes puts the caret at its end, as the app's set does;
  // the toolkit's `set-field-text` that follows may say otherwise.
  const bool changes_text = field.text != was.text;
  field.caret = changes_text ? field.text.size() : was.caret;
  field.anchor = changes_text ? field.text.size() : was.anchor;
  if (const auto room = ChargeText(
          m.window, **target, field.text.size() + field.placeholder.size());
      !room) {
    return room;
  }
  (*target)->item = std::move(common->item);
  (*target)->props = std::move(field);
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetFieldText &m) {
  const auto target = Target(m.window, m.node, NodeKind::kField);
  if (!target) {
    return Problem(target.error());
  }
  DrawnText checked;
  if (const auto taken = checked.SetFieldText(m.text, m.caret, m.anchor);
      !taken) {
    return Problem(taken.error().reason);
  }
  auto &field = std::get<FieldProps>((*target)->props);
  if (const auto fits = scene::CheckFieldText(m.text, field.max_length);
      !fits) {
    return Broke(fits.error());
  }
  if (const auto room = ChargeText(m.window, **target,
                                   m.text.size() + field.placeholder.size());
      !room) {
    return room;
  }
  field.text = m.text;
  field.caret = static_cast<std::size_t>(m.caret);
  field.anchor = static_cast<std::size_t>(m.anchor);
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::FocusField &m) {
  const auto target = TargetAny(m.window, m.node);
  if (!target) {
    return Problem(target.error());
  }
  const auto *box = std::get_if<BoxProps>(&(*target)->props);
  if (!scene::IsControl(RuleKind((*target)->kind)) &&
      (box == nullptr || !box->focusable)) {
    return Problem("node " + Number(m.node) + " is of another kind");
  }
  Pending &pending = **PendingOf(m.window);
  if (m.within < 0) {
    pending.focus = m.node;
    return {};
  }
  const auto within = static_cast<NodeId>(m.within);
  if (pending.window.tree.Find(within) == nullptr) {
    return Problem("node " + Number(within) + " is not in use");
  }
  if (!IsBelow(pending.window.tree, m.node, within)) {
    return Problem("node " + Number(m.node) + " is not inside node " +
                   Number(within));
  }
  pending.moves.push_back({.window = m.window,
                           .within = within,
                           .node = m.node,
                           .reveal = m.reveal});
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::ClearFocus &m) {
  const auto pending = PendingOf(m.window);
  if (!pending) {
    return Problem(pending.error());
  }
  (*pending)->focus = std::optional<NodeId>{};
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::ScrollToRow &m) {
  const auto target = Target(m.window, m.node, NodeKind::kList);
  if (!target) {
    return Problem(target.error());
  }
  (*PendingOf(m.window))
      ->scrolls.insert_or_assign(m.node, ScrollRequest{.window = m.window,
                                                       .node = m.node,
                                                       .row = m.row,
                                                       .target = std::nullopt});
  return {};
}

// R12: a node inside a scroll to bring to its top; the last request of each
// scroll in a commit stands.
std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::ScrollTo &m) {
  const auto target = Target(m.window, m.node, NodeKind::kScroll);
  if (!target) {
    return Problem(target.error());
  }
  Pending &pending = **PendingOf(m.window);
  if (!IsBelow(pending.window.tree, m.target, m.node)) {
    return Problem("node " + Number(m.target) + " is not inside the scroll");
  }
  pending.scrolls.insert_or_assign(
      m.node,
      ScrollRequest{
          .window = m.window, .node = m.node, .row = 0, .target = m.target});
  return {};
}

// R47: a node's tooltip of any kind of node; no text removes it.
std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetTooltip &m) {
  const auto target = TargetAny(m.window, m.node);
  if (!target) {
    return Problem(target.error());
  }
  if (const auto text = scene::CheckTooltip(m.text); !text) {
    return Broke(text.error());
  }
  if (m.text.empty()) {
    (*target)->tooltip.reset();
  } else {
    (*target)->tooltip = TooltipText{.text = m.text, .beside = m.beside};
  }
  return {};
}

// R9: a divider and the pane beside it, a box of the same parent, whose width
// it sets within its range. A set that hasn't seen the latest drag keeps the
// worker's width.
std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetDivider &m) {
  auto target = Target(m.window, m.node, NodeKind::kDivider);
  if (!target) {
    return Problem(target.error());
  }
  auto item = ParseItem(m.item);
  if (!item) {
    return Problem(item.error());
  }
  const Tree &tree = (*PendingOf(m.window))->window.tree;
  const Node *pane =
      m.pane == 0 || m.pane == m.node ? nullptr : tree.Find(m.pane);
  const bool sibling_box = pane != nullptr && pane->kind == NodeKind::kBox &&
                           pane->parent == (*target)->parent;
  if (const auto fits = scene::CheckDivider(sibling_box, m.min, m.max); !fits) {
    return Broke(fits.error());
  }
  const DividerProps was = std::get<DividerProps>((*target)->props);
  if (m.seen > was.serial) {
    return Problem("seen is newer than the divider's latest change");
  }
  const int width = m.seen == was.serial ? m.width : was.width;
  (*target)->item = *std::move(item);
  (*target)->props = DividerProps{.pane = m.pane,
                                  .width = std::clamp(width, m.min, m.max),
                                  .min = m.min,
                                  .max = m.max,
                                  .serial = was.serial};
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetSwitch &m) {
  auto target = Target(m.window, m.node, NodeKind::kSwitch);
  if (!target) {
    return Problem(target.error());
  }
  auto item = ParseItem(m.item);
  if (!item) {
    return Problem(item.error());
  }
  const SwitchProps &was = std::get<SwitchProps>((*target)->props);
  if (m.seen > was.serial) {
    return Problem("seen is newer than the switch's latest flip");
  }
  // An older `seen` keeps `on`: the app hasn't seen the flips since.
  const bool sets_on = m.seen == was.serial;
  (*target)->item = *std::move(item);
  (*target)->props =
      SwitchProps{.on = sets_on ? m.on : was.on, .serial = was.serial};
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetChoice &m) {
  auto target = Target(m.window, m.node, NodeKind::kChoice);
  if (!target) {
    return Problem(target.error());
  }
  if (const auto state =
          scene::CheckChoice(static_cast<scene::ChoiceShape>(m.shape),
                             static_cast<scene::ChoiceState>(m.state));
      !state) {
    return Broke(state.error());
  }
  const ChoiceProps was = std::get<ChoiceProps>((*target)->props);
  if (m.seen > was.serial) {
    return Problem("seen is newer than the choice's latest change");
  }
  // An older `seen` keeps the state: the app hasn't seen the changes since.
  const protocol::app::ChoiceState state =
      m.seen == was.serial ? m.state : was.state;
  return SetFlexNode(**target, m, [&](Container container, const Flex &flex) {
    return ChoiceProps{.container = std::move(container),
                       .flex = flex,
                       .shape = m.shape,
                       .state = state,
                       .serial = was.serial};
  });
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetTextArea &m) {
  auto target = Target(m.window, m.node, NodeKind::kTextArea);
  if (!target) {
    return Problem(target.error());
  }
  auto common = ParseCommon(m);
  if (!common) {
    return Problem(common.error());
  }
  // The look is replaced; the text, its serial and a set waiting stay.
  AreaProps area = std::get<AreaProps>((*target)->props);
  // A text area is always clipped (Scene nodes).
  common->container.clip = true;
  area.container = std::move(common->container);
  area.font = m.font;
  area.colour = m.colour;
  (*target)->item = std::move(common->item);
  (*target)->props = std::move(area);
  return {};
}

namespace {

std::string CellName(std::uint32_t row, std::uint32_t column) {
  return Number(row) + ", " + Number(column);
}

// What is wrong with the cell for a grid of this size, when something is.
std::optional<std::string> CellProblem(const GridProps &grid, std::uint32_t row,
                                       std::uint32_t column) {
  if (row >= grid.rows || column >= grid.columns) {
    return "cell " + CellName(row, column) + " is outside the grid";
  }
  return std::nullopt;
}

// What is wrong with the cells of a set: each is in the grid, the texts are
// the cells' bytes, each text is a text, and each number a finite one.
std::optional<std::string> CellsProblem(const GridProps &grid,
                                        const protocol::app::SetCells &m) {
  std::uint64_t bytes = 0;
  for (const protocol::app::GridCell &cell : m.cells) {
    if (auto problem = CellProblem(grid, cell.row, cell.column)) {
      return problem;
    }
    bytes += cell.bytes;
  }
  if (bytes != m.texts.size()) {
    return "the texts are not the cells' bytes";
  }
  std::size_t at = 0;
  for (const protocol::app::GridCell &cell : m.cells) {
    const std::string_view text =
        std::string_view(m.texts).substr(at, cell.bytes);
    at += cell.bytes;
    if (!scene::IsText(text)) {
      return "the text of cell " + CellName(cell.row, cell.column) +
             " is not text";
    }
    if (cell.kind == protocol::app::CellKind::kNumber && !IsNumberText(text)) {
      return "the number of cell " + CellName(cell.row, cell.column) +
             " is not a finite number";
    }
  }
  return std::nullopt;
}

}  // namespace

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetGrid &m) {
  auto target = Target(m.window, m.node, NodeKind::kGrid);
  if (!target) {
    return Problem(target.error());
  }
  auto common = ParseCommon(m);
  if (!common) {
    return Problem(common.error());
  }
  if (m.linked_field >= 0) {
    if (const auto problem =
            FieldProblem(m.window, static_cast<NodeId>(m.linked_field))) {
      return Problem(*problem);
    }
  }
  GridProps grid = std::get<GridProps>((*target)->props);
  // A grid is always clipped (Scene nodes).
  common->container.clip = true;
  grid.container = std::move(common->container);
  grid.linked_field = m.linked_field;
  // A smaller size drops the group's cells past it now, and the table's at
  // the commit.
  grid.group->DropPast(m.rows, m.columns);
  grid.cut_rows = std::min(grid.cut_rows, m.rows);
  grid.cut_columns = std::min(grid.cut_columns, m.columns);
  grid.rows = m.rows;
  grid.columns = m.columns;
  (*target)->item = std::move(common->item);
  (*target)->props = std::move(grid);
  return {};
}

std::optional<std::string> SceneTrees::FieldProblem(WindowId window,
                                                    NodeId node) {
  const auto pending = PendingOf(window);
  if (!pending) {
    return pending.error();
  }
  const Node *found = (*pending)->window.tree.Find(node);
  if (found == nullptr) {
    return "node " + Number(node) + " is not in use";
  }
  if (!scene::IsGridField(RuleKind(found->kind))) {
    return "node " + Number(node) + " is not a field";
  }
  return std::nullopt;
}

template <typename Use>
std::expected<void, std::string> SceneTrees::WithGrid(WindowId window,
                                                      NodeId node, Use use) {
  auto target = Target(window, node, NodeKind::kGrid);
  if (!target) {
    return Problem(target.error());
  }
  return use(std::get<GridProps>((*target)->props));
}

namespace {

std::expected<void, std::string> KeepCells(GridProps &grid,
                                           const protocol::app::SetCells &m) {
  if (const auto problem = CellsProblem(grid, m)) {
    return Problem(*problem);
  }
  // A set that can't be kept marks the group refused; the commit answers it.
  std::size_t at = 0;
  for (const protocol::app::GridCell &cell : m.cells) {
    static_cast<void>(grid.group->Add(
        {.row = cell.row,
         .column = cell.column,
         .kind = cell.kind,
         .text = std::string_view(m.texts).substr(at, cell.bytes)}));
    at += cell.bytes;
  }
  grid.set_received = true;
  return {};
}

}  // namespace

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetCells &m) {
  return WithGrid(m.window, m.node,
                  [&](GridProps &grid) { return KeepCells(grid, m); });
}

namespace {

// Keeps the app's call on a cell of the grid, in order.
std::expected<void, std::string> KeepCall(GridProps &grid, GridCall call) {
  if (const auto problem = CellProblem(grid, call.cell.row, call.cell.column)) {
    return Problem(*problem);
  }
  grid.calls.push_back(std::move(call));
  return {};
}

}  // namespace

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SelectCell &m) {
  return WithGrid(m.window, m.node, [&](GridProps &grid) {
    return KeepCall(grid, {.kind = GridCall::Kind::kSelect,
                           .cell = {.row = m.row, .column = m.column},
                           .field = 0,
                           .text = {}});
  });
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::OpenEdit &m) {
  return WithGrid(m.window, m.node, [&](GridProps &grid) {
    const auto problem = FieldProblem(m.window, m.field);
    if (problem) {
      return std::expected<void, std::string>(Problem(*problem));
    }
    if (!scene::IsText(m.text)) {
      return std::expected<void, std::string>(Problem("the text is not text"));
    }
    return KeepCall(grid, {.kind = GridCall::Kind::kOpen,
                           .cell = {.row = m.row, .column = m.column},
                           .field = m.field,
                           .text = m.text});
  });
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::EndEdit &m) {
  return WithGrid(m.window, m.node,
                  [](GridProps &grid) -> std::expected<void, std::string> {
                    GridCall end;
                    end.kind = GridCall::Kind::kEnd;
                    grid.calls.push_back(std::move(end));
                    return {};
                  });
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::GridDrawPending &m) {
  return WithGrid(m.window, m.node,
                  [&](GridProps &grid) -> std::expected<void, std::string> {
                    if (!scene::IsText(m.text)) {
                      return Problem("the text is not text");
                    }
                    GridCall call;
                    call.kind = GridCall::Kind::kPending;
                    call.text = m.text;
                    call.present = m.present;
                    call.by_typing = m.by_typing;
                    call.in_linked_field = m.in_linked_field;
                    grid.calls.push_back(std::move(call));
                    return {};
                  });
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::GridDrawCommit &m) {
  return WithGrid(m.window, m.node, [&](GridProps &grid) {
    if (!scene::IsText(m.text)) {
      return std::expected<void, std::string>(Problem("the text is not text"));
    }
    GridCall call;
    call.kind = GridCall::Kind::kCommit;
    call.cell = {.row = m.row, .column = m.column};
    call.text = m.text;
    call.after_input = m.after_input;
    return KeepCall(grid, std::move(call));
  });
}

void SceneTrees::DecideGrids(CommitResult &result) {
  for (auto &[id, pending] : pending_) {
    for (const NodeId node : pending.touched) {
      Node *found = pending.window.tree.Mutable(node);
      auto *grid =
          found == nullptr ? nullptr : std::get_if<GridProps>(&found->props);
      if (grid == nullptr) {
        continue;
      }
      std::optional<GridAnswer> answer = DecideGrid(*grid);
      if (answer) {
        answer->window = id;
        answer->node = node;
        result.grids.push_back(*std::move(answer));
      }
    }
  }
}

std::optional<GridAnswer> SceneTrees::DecideGrid(GridProps &grid) {
  constexpr std::uint32_t kNoCut = std::numeric_limits<std::uint32_t>::max();
  const bool cut = grid.cut_rows != kNoCut || grid.cut_columns != kNoCut;
  if (!cut && !grid.set_received && grid.calls.empty()) {
    return std::nullopt;
  }
  const bool tells = grid.set_received || !grid.calls.empty();
  GridAnswer answer;
  // The table is cut to the smallest size of the transaction before the group
  // is applied, so no cell past a shrink survives it.
  grid.cells->Resize(grid.cut_rows, grid.cut_columns);
  if (grid.set_received) {
    std::vector<scene::CellPos> cells = grid.group->Cells();
    if (grid.cells->Apply(*grid.group)) {
      answer.set = GridSet::kSet;
      answer.cells = std::move(cells);
      ++grid.sets;
    } else {
      answer.set = GridSet::kRefused;
    }
  }
  grid.group->Clear();
  grid.set_received = false;
  grid.cut_rows = kNoCut;
  grid.cut_columns = kNoCut;
  answer.calls = std::move(grid.calls);
  grid.calls.clear();
  if (!tells) {
    return std::nullopt;
  }
  return answer;
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetAreaText &m, const MappedText &text) {
  const auto target = AreaTarget(m.window, m.node);
  if (!target) {
    return Problem(target.error());
  }
  AreaProps &area = **target;
  if (!scene::IsText(text.bytes)) {
    return Problem("the text is not text");
  }
  // The text is held at once, so the changes that follow in the transaction
  // are made on it; the worker never refuses it as stale (file-tracking R40).
  SetAnswer answer{.serial = m.serial, .refusal = std::nullopt};
  if (auto rope =
          scene::TextRope::FromMapping(text.keeper, text.bytes, *allocator_)) {
    area.text = *std::move(rope);
    ++area.sets;
    area.serial = m.serial;
    // A set text has the caret at its start (text-editor R10).
    area.caret = 0;
    area.anchor = 0;
  } else {
    answer.refusal = protocol::app::AreaRefusal::kMemory;
  }
  area.answers.push_back(answer);
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::ChangeAreaText &m, const MappedText &text) {
  const auto target = AreaTarget(m.window, m.node);
  if (!target) {
    return Problem(target.error());
  }
  if (!scene::IsText(m.text) || !scene::IsText(text.bytes)) {
    return Problem("the text is not text");
  }
  AreaProps &area = **target;
  DrawnText drawn(area.text, area.serial, area.caret, area.anchor);
  const std::string_view inserted = text.bytes.empty() ? m.text : text.bytes;
  const auto done =
      drawn.ChangeAreaText(m.serial, m.after, m.start, m.end, inserted, m.caret,
                           m.anchor, *allocator_);
  if (!done) {
    return Problem(done.error().reason);
  }
  if (*done == DrawnText::Outcome::kNoMemory) {
    area.answers.push_back(
        {.serial = m.serial, .refusal = protocol::app::AreaRefusal::kMemory});
  } else if (*done == DrawnText::Outcome::kApplied) {
    area.text = drawn.Text();
    area.serial = drawn.Serial();
    area.caret = drawn.Caret();
    area.anchor = drawn.Anchor();
  }
  return {};
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetCaret &m) {
  const auto target = AreaTarget(m.window, m.node);
  if (!target) {
    return Problem(target.error());
  }
  AreaProps &area = **target;
  DrawnText drawn(area.text, area.serial, area.caret, area.anchor);
  if (const auto done = drawn.SetCaret(m.caret, m.anchor); !done) {
    return Problem(done.error().reason);
  }
  area.caret = drawn.Caret();
  area.anchor = drawn.Anchor();
  return {};
}

void SceneTrees::DecideSets(CommitResult &result) {
  for (auto &[id, pending] : pending_) {
    for (const NodeId node : pending.touched) {
      Node *found = pending.window.tree.Mutable(node);
      auto *area =
          found == nullptr ? nullptr : std::get_if<AreaProps>(&found->props);
      if (area == nullptr) {
        continue;
      }
      for (const SetAnswer &answer : std::exchange(area->answers, {})) {
        result.areas.push_back({.window = id,
                                .node = node,
                                .serial = answer.serial,
                                .refusal = answer.refusal});
      }
    }
  }
}

const scene::TextRope &SceneTrees::Text(WindowId window, NodeId node) const {
  static const scene::TextRope kNothing;
  const auto shown = committed_.find(window);
  const Node *found =
      shown == committed_.end() ? nullptr : shown->second.tree.Find(node);
  const auto *area =
      found == nullptr ? nullptr : std::get_if<AreaProps>(&found->props);
  return area == nullptr ? kNothing : area->text;
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetRegion &m) {
  auto target = Target(m.window, m.node, NodeKind::kRegion);
  if (!target) {
    return Problem(target.error());
  }
  return SetItem(**target, m.item);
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
  if (m.pixels.bytes == 0) {
    return std::nullopt;  // left out: the node says whether it may be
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

// The size of the pixels a surface holds, when it holds any.
std::optional<scene::PixelSize> HeldSize(const SurfaceProps *surface) {
  if (surface == nullptr || surface->pixels == nullptr) {
    return std::nullopt;
  }
  return scene::PixelSize{
      .width = static_cast<std::uint32_t>(surface->pixel_width),
      .height = static_cast<std::uint32_t>(surface->pixel_height)};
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
  SurfacePixels shown = pixels;
  if (m.pixels.bytes == 0) {
    const auto *held = std::get_if<SurfaceProps>(&(*target)->props);
    if (!scene::KeepsPixels(HeldSize(held), {.width = m.pixel_width,
                                             .height = m.pixel_height})) {
      return Problem("surface holds no pixels of this size to keep");
    }
    shown = held->pixels;
  }
  if (auto set = SetItem(**target, m.item); !set) {
    return set;
  }
  (*target)->props =
      SurfaceProps{.pixels = shown,
                   .pixel_width = static_cast<int>(m.pixel_width),
                   .pixel_height = static_cast<int>(m.pixel_height),
                   .alpha = m.alpha};
  return {};
}

namespace {

// Puts `value` at `key` in a map that counts toward a window's motions, or
// takes it out when `remove`. It gives the problem when the window has no room
// for one more.
template <typename Map, typename Value>
std::expected<void, std::string> Keep(Map &map, Property key, Value value,
                                      bool remove,
                                      scene::WindowCounts &counts) {
  const auto found = map.find(key);
  if (remove) {
    if (found != map.end()) {
      map.erase(found);
      --counts.motions;
    }
    return {};
  }
  if (found != map.end()) {
    found->second = std::move(value);
    return {};
  }
  if (const auto room = counts.CheckMotion(); !room) {
    return Broke(room.error());
  }
  map.emplace(key, std::move(value));
  ++counts.motions;
  return {};
}

// What kind of value a property takes.
scene::AnimatedKind AnimatedKindOf(Property property) {
  switch (property) {
    case Property::kOpacity:
      return scene::AnimatedKind::kOpacity;
    case Property::kOffset:
      return scene::AnimatedKind::kOffsets;
    case Property::kFill:
    case Property::kBorder:
    case Property::kColour:
      break;
  }
  return scene::AnimatedKind::kColour;
}

// A duration's text, parsed.
std::expected<scene::Quantity, std::string> ParseDurationOf(
    const std::string &text) {
  auto duration = scene::ParseDuration(text);
  if (!duration) {
    return Problem("duration: " + duration.error());
  }
  return *std::move(duration);
}

// An animation's two ends, parsed.
std::expected<std::pair<scene::AnimatedValue, scene::AnimatedValue>,
              std::string>
ParseEnds(const protocol::app::Animate &m) {
  const scene::AnimatedKind kind = AnimatedKindOf(m.property);
  auto from = scene::ParseAnimated(kind, m.from);
  if (!from) {
    return Problem("from: " + from.error());
  }
  auto to = scene::ParseAnimated(kind, m.to);
  if (!to) {
    return Problem("to: " + to.error());
  }
  return std::pair{*std::move(from), *std::move(to)};
}

}  // namespace

std::expected<void, std::string> SceneTrees::TargetAndDuration(
    WindowId window, NodeId node, const std::string &text,
    const WithDuration &then) {
  auto target = TargetAny(window, node);
  if (!target) {
    return Problem(target.error());
  }
  auto duration = ParseDurationOf(text);
  if (!duration) {
    return Problem(duration.error());
  }
  return then(**target, *duration);
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::SetTransition &m) {
  return TargetAndDuration(
      m.window, m.node, m.duration,
      [&](Node &target, const scene::Quantity &duration) {
        const bool remove = !duration.IsName() && duration.number == 0;
        return Keep(target.transitions, m.property,
                    Transition{.duration = duration, .easing = m.easing},
                    remove, (*PendingOf(m.window))->counts);
      });
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::Animate &m) {
  return TargetAndDuration(
      m.window, m.node, m.duration,
      [&](Node &target,
          const scene::Quantity &duration) -> std::expected<void, std::string> {
        auto ends = ParseEnds(m);
        if (!ends) {
          return Problem(ends.error());
        }
        (*PendingOf(m.window))->motion_sent.insert({m.node, m.property});
        return Keep(target.animations, m.property,
                    Animation{.from = std::move(ends->first),
                              .to = std::move(ends->second),
                              .duration = duration,
                              .easing = m.easing,
                              .repeat = m.repeat,
                              .alternate = m.alternate},
                    false, (*PendingOf(m.window))->counts);
      });
}

std::expected<void, std::string> SceneTrees::Handle(
    const protocol::app::StopAnimation &m) {
  auto target = TargetAny(m.window, m.node);
  if (!target) {
    return Problem(target.error());
  }
  (*PendingOf(m.window))->motion_sent.insert({m.node, m.property});
  return Keep((*target)->animations, m.property, Animation{}, true,
              (*PendingOf(m.window))->counts);
}

void SceneTrees::EndAnimation(WindowId window, NodeId node,
                              protocol::app::Property property) {
  // The animation that ended, as the committed tree held it.
  std::optional<Animation> ended;
  if (const auto shown = committed_.find(window); shown != committed_.end()) {
    if (Node *found = shown->second.tree.Mutable(node)) {
      if (const auto held = found->animations.find(property);
          held != found->animations.end()) {
        ended = held->second;
        found->animations.erase(held);
      }
    }
  }
  // The app's pending copy drops it too, unless the app sent an `animate` or
  // a `stop-animation` for it since the last commit, equal or not.
  if (const auto pending = pending_.find(window); pending != pending_.end()) {
    if (Node *found = pending->second.window.tree.Mutable(node);
        found != nullptr &&
        !pending->second.motion_sent.contains({node, property})) {
      if (const auto held = found->animations.find(property);
          held != found->animations.end() && ended && held->second == *ended) {
        found->animations.erase(held);
        --pending->second.counts.motions;
      }
    }
  }
}

std::vector<NodeId> RadioGroupOf(const Tree &tree, NodeId id) {
  const Node *node = tree.Find(id);
  const Node *parent = node == nullptr ? nullptr : tree.Find(node->parent);
  if (parent == nullptr || id == 0) {
    return {};
  }
  std::vector<scene::Sibling> siblings;
  std::size_t index = 0;
  for (const NodeId child : parent->children) {
    const Node *found = tree.Find(child);
    const auto *props = std::get_if<ChoiceProps>(&found->props);
    siblings.push_back(
        {.kind = RuleKind(found->kind),
         .shape = props != nullptr
                      ? static_cast<scene::ChoiceShape>(props->shape)
                      : scene::ChoiceShape::kBox});
    if (child == id) {
      index = siblings.size() - 1;
    }
  }
  std::vector<NodeId> group;
  for (const std::size_t at : scene::RadioGroup(siblings, index)) {
    group.push_back(parent->children.at(at));
  }
  return group;
}

namespace {

// The state a choice goes to when it is pressed: a radio option on, a box
// turned over, mixed going on.
protocol::app::ChoiceState NextState(const ChoiceProps &choice) {
  using protocol::app::ChoiceState;
  if (choice.shape == protocol::app::ChoiceShape::kRadio) {
    return ChoiceState::kOn;
  }
  return choice.state == ChoiceState::kOn ? ChoiceState::kOff
                                          : ChoiceState::kOn;
}

// The choice a press changes, or null: an enabled one, and not a radio option
// that is on already.
const ChoiceProps *Changeable(const Tree &tree, NodeId id) {
  const Node *found = tree.Find(id);
  const auto *choice =
      found == nullptr ? nullptr : std::get_if<ChoiceProps>(&found->props);
  const bool is_on_radio =
      choice != nullptr &&
      choice->shape == protocol::app::ChoiceShape::kRadio &&
      choice->state == protocol::app::ChoiceState::kOn;
  return choice == nullptr || !IsEnabledIn(tree, id) || is_on_radio ? nullptr
                                                                    : choice;
}

// The newest serial among a choice and its radio group's options.
std::uint32_t LatestSerial(const Tree &tree, const ChoiceProps &choice,
                           const std::vector<NodeId> &group) {
  std::uint32_t latest = choice.serial;
  for (const NodeId member : group) {
    latest = std::max(latest,
                      std::get<ChoiceProps>(tree.Find(member)->props).serial);
  }
  return latest;
}

}  // namespace

std::optional<ChoiceChange> SceneTrees::Choose(WindowId window, NodeId node) {
  const auto shown = committed_.find(window);
  if (shown == committed_.end()) {
    return std::nullopt;
  }
  Tree &tree = shown->second.tree;
  const ChoiceProps *choice = Changeable(tree, node);
  if (choice == nullptr) {
    return std::nullopt;
  }
  // The nodes the change reaches: the option alone, or its radio group, which
  // shares one serial.
  const std::vector<NodeId> group = RadioGroupOf(tree, node);
  const ChoiceChange change{.serial = LatestSerial(tree, *choice, group) + 1,
                            .state = NextState(*choice)};
  // The new serial and state in a tree, the group's other options off.
  const auto apply = [&](Tree &copy) {
    const auto set = [&](NodeId id, protocol::app::ChoiceState state) {
      Node *member = copy.Mutable(id);
      auto *props = member == nullptr
                        ? nullptr
                        : std::get_if<ChoiceProps>(&member->props);
      if (props != nullptr) {
        props->serial = change.serial;
        props->state = state;
      }
    };
    set(node, change.state);
    for (const NodeId other : group) {
      if (other != node) {
        set(other, protocol::app::ChoiceState::kOff);
      }
    }
  };
  apply(tree);
  if (const auto pending = pending_.find(window); pending != pending_.end()) {
    apply(pending->second.window.tree);
  }
  return change;
}

// R9: the worker's move of a divider, in the committed copy and the pending
// one, so that a commit never loses it.
std::optional<DividerChange> SceneTrees::Divide(WindowId window, NodeId node,
                                                int width) {
  const auto shown = committed_.find(window);
  if (shown == committed_.end()) {
    return std::nullopt;
  }
  Node *found = shown->second.tree.Mutable(node);
  const auto *divider =
      found == nullptr ? nullptr : std::get_if<DividerProps>(&found->props);
  if (divider == nullptr || !IsEnabledIn(shown->second.tree, node)) {
    return std::nullopt;
  }
  const DividerChange change{
      .serial = divider->serial + 1,
      .width = std::clamp(width, divider->min, divider->max)};
  const auto apply = [&](Tree &tree) {
    Node *copy = tree.Mutable(node);
    auto *props =
        copy == nullptr ? nullptr : std::get_if<DividerProps>(&copy->props);
    if (props != nullptr) {
      props->serial = change.serial;
      props->width = change.width;
    }
  };
  apply(shown->second.tree);
  if (const auto pending = pending_.find(window); pending != pending_.end()) {
    apply(pending->second.window.tree);
  }
  return change;
}

std::optional<std::uint32_t> SceneTrees::Flip(WindowId window, NodeId node) {
  // The switch a tree's node is, when it is one.
  const auto switch_of = [](Tree &tree, NodeId id) -> SwitchProps * {
    Node *found = tree.Mutable(id);
    return found == nullptr ? nullptr : std::get_if<SwitchProps>(&found->props);
  };
  const auto shown = committed_.find(window);
  if (shown == committed_.end()) {
    return std::nullopt;
  }
  SwitchProps *flipping = switch_of(shown->second.tree, node);
  if (flipping == nullptr) {
    return std::nullopt;
  }
  ++flipping->serial;
  flipping->on = !flipping->on;
  const std::uint32_t serial = flipping->serial;
  if (const auto pending = pending_.find(window); pending != pending_.end()) {
    if (SwitchProps *copy = switch_of(pending->second.window.tree, node)) {
      copy->serial = serial;
      copy->on = flipping->on;
    }
  }
  return serial;
}

namespace {

// A node's place among its parent's children, which is its stacking.
std::ptrdiff_t IndexIn(const Tree &tree, const Node &node, NodeId id) {
  const Node *parent = id == 0 ? nullptr : tree.Find(node.parent);
  return parent == nullptr ? 0
                           : std::ranges::find(parent->children, id) -
                                 parent->children.begin();
}

// The parts of a node that move or size it, or what it holds.
struct LayoutKey {
  Item item;
  std::optional<Padding> padding;
  std::optional<Flex> flex;
  std::uint32_t rows = 0;
  /// A grid's columns.
  std::uint32_t columns = 0;
  int row_height = 0;
  int pixel_width = 0;
  int pixel_height = 0;
  /// A divider's pane and the width it gives it.
  NodeId pane = 0;
  int pane_width = 0;
  protocol::app::TextWrap wrap = protocol::app::TextWrap::kNone;
  std::uint16_t max_lines = 0;
  protocol::app::Overflow overflow = protocol::app::Overflow::kClip;
  /// Which ways a scroll scrolls, which sets how wide its content is.
  protocol::app::ScrollAxes axes = protocol::app::ScrollAxes::kVertical;
  /// A box that is hidden takes no room.
  bool hidden = false;
  friend bool operator==(const LayoutKey &, const LayoutKey &) = default;
};

// The parts of a node that only change how it looks.
struct PaintKey {
  std::uint8_t opacity = 0;
  std::optional<Container> container;
  bool enabled = false;
  bool selection_focus = false;
  bool focus_ring = true;
  bool on = false;
  bool hover_events = false;
  /// A box's pointer and focus properties.
  std::uint8_t pointer_buttons = 0;
  protocol::app::KeepDrags keep_drags = protocol::app::KeepDrags::kNewest;
  bool focusable = false;
  bool takes_ring = false;
  /// A choice's look and state.
  protocol::app::ChoiceShape shape = protocol::app::ChoiceShape::kBox;
  protocol::app::ChoiceState state = protocol::app::ChoiceState::kOff;
  std::string colour;
  protocol::app::TextAlign align = protocol::app::TextAlign::kStart;
  SurfacePixels pixels;
  bool pixels_alpha = false;
  /// Whether a scroll keeps its center when its content changes size.
  bool keep_center = false;
  friend bool operator==(const PaintKey &, const PaintKey &) = default;
};

// A node's text, which its content size and its lines follow.
struct TextKey {
  std::string text;
  std::string placeholder;
  std::string font;
  /// How many sets a text area's text has had.
  std::uint32_t sets = 0;
  /// A field's caret and anchor.
  std::size_t caret = 0;
  std::size_t anchor = 0;
  /// The serial of an area's text.
  std::uint32_t serial = 0;
  friend bool operator==(const TextKey &, const TextKey &) = default;
};

struct Keys {
  LayoutKey layout;
  PaintKey paint;
  TextKey text;
};

// What a flex container's properties add to its node's keys.
void AddFlexProps(Keys &keys, const Container &container, const Flex &flex) {
  keys.layout.padding = container.padding;
  keys.layout.flex = flex;
  keys.paint.container = container;
}

// What a kind's properties add to a node's keys.
void AddProps(Keys &keys, const BoxProps &p) {
  AddFlexProps(keys, p.container, p.flex);
  keys.layout.hidden = p.hidden;
  keys.paint.pointer_buttons = p.pointer_buttons;
  keys.paint.keep_drags = p.keep_drags;
  keys.paint.focusable = p.focusable;
  keys.paint.takes_ring = p.takes_ring;
}
void AddProps(Keys &keys, const ButtonProps &p) {
  AddFlexProps(keys, p.container, p.flex);
  keys.paint.hover_events = p.hover_events;
}
void AddProps(Keys &keys, const ScrollProps &p) {
  keys.layout.padding = p.container.padding;
  keys.layout.axes = p.axes;
  keys.paint.container = p.container;
  keys.paint.keep_center = p.keep_center;
}
void AddProps(Keys &keys, const ListProps &p) {
  keys.layout.padding = p.container.padding;
  keys.layout.rows = p.rows;
  keys.layout.row_height = p.row_height;
  keys.paint.container = p.container;
}
void AddProps(Keys &keys, const TextProps &p) {
  keys.layout.wrap = p.wrap;
  keys.layout.max_lines = p.max_lines;
  keys.layout.overflow = p.overflow;
  keys.paint.colour = p.colour;
  keys.paint.align = p.align;
  keys.text = {.text = p.text, .placeholder = "", .font = p.font, .sets = 0};
}
// What a field and a text area, which both take text, key alike.
template <typename Props>
void AddEditableProps(Keys &keys, const Props &p) {
  keys.layout.padding = p.container.padding;
  keys.paint.container = p.container;
  keys.paint.colour = p.colour;
}
void AddProps(Keys &keys, const FieldProps &p) {
  AddEditableProps(keys, p);
  keys.text = {.text = p.text,
               .placeholder = p.placeholder,
               .font = p.font,
               .sets = 0,
               .caret = p.caret,
               .anchor = p.anchor};
}
void AddProps(Keys &keys, const AreaProps &p) {
  AddEditableProps(keys, p);
  keys.text = {.text = "",
               .placeholder = "",
               .font = p.font,
               .sets = p.sets,
               .caret = p.caret,
               .anchor = p.anchor,
               .serial = p.serial};
}
void AddProps(Keys &keys, const SwitchProps &p) { keys.paint.on = p.on; }
void AddProps(Keys &keys, const ChoiceProps &p) {
  AddFlexProps(keys, p.container, p.flex);
  keys.paint.shape = p.shape;
  keys.paint.state = p.state;
}
void AddProps(Keys &keys, const DividerProps &p) {
  keys.layout.pane = p.pane;
  keys.layout.pane_width = p.width;
}
void AddProps(Keys &keys, const GridProps &p) {
  keys.layout.padding = p.container.padding;
  keys.layout.rows = p.rows;
  keys.layout.columns = p.columns;
  keys.paint.container = p.container;
  keys.text = {.text = "", .placeholder = "", .font = "", .sets = p.sets};
}
void AddProps(Keys &keys, const SurfaceProps &p) {
  keys.layout.pixel_width = p.pixel_width;
  keys.layout.pixel_height = p.pixel_height;
  keys.paint.pixels = p.pixels;
  keys.paint.pixels_alpha = p.alpha;
}
void AddProps(Keys & /*keys*/, const RegionProps & /*p*/) {}

Keys KeysOf(const Node &node) {
  Keys keys;
  keys.layout.item = node.item;
  // Only how a node looks is a change: its role and label are kept, not drawn.
  keys.layout.item.role.clear();
  keys.layout.item.label.clear();
  keys.layout.item.opacity = 0;
  // Whether a node takes input and draws a ring changes how it looks, not
  // where it goes.
  keys.layout.item.enabled = true;
  keys.layout.item.selection_focus = false;
  keys.layout.item.focus_ring = true;
  keys.paint.opacity = node.item.opacity;
  keys.paint.enabled = OwnEnabled(node);
  keys.paint.selection_focus = node.item.selection_focus;
  keys.paint.focus_ring = node.item.focus_ring;
  std::visit([&keys](const auto &props) { AddProps(keys, props); }, node.props);
  return keys;
}

// The colour text a property has in a node, when its kind has it.
const std::string *ColourTextOf(const Node &node, Property property) {
  if (property == Property::kColour) {
    const std::string *colour = nullptr;
    std::visit(
        [&](const auto &props) {
          if constexpr (requires { props.colour; }) {
            colour = &props.colour;
          }
        },
        node.props);
    return colour;
  }
  const Container *container = ContainerOf(node);
  if (container == nullptr) {
    return nullptr;
  }
  return property == Property::kFill ? &container->fill : &container->border;
}

// The value a property has in a node, when its kind has the property.
std::optional<scene::AnimatedValue> ValueOf(const Node &node,
                                            Property property) {
  if (property == Property::kOpacity) {
    return scene::AnimatedValue(static_cast<double>(node.item.opacity));
  }
  if (property == Property::kOffset) {
    return scene::AnimatedValue(
        scene::OffsetPair{.x = node.item.offset_x, .y = node.item.offset_y});
  }
  const std::string *text = ColourTextOf(node, property);
  if (text == nullptr) {
    return std::nullopt;
  }
  return scene::ParseColourValue(*text);
}

// The old value of each property of `is` that has a transition and changed.
std::vector<OldValue> OldValuesOf(const Node &was, const Node &is) {
  std::vector<OldValue> old;
  for (const auto &entry : is.transitions) {
    const auto before = ValueOf(was, entry.first);
    const auto after = ValueOf(is, entry.first);
    if (before && after && *before != *after) {
      old.push_back({.property = entry.first, .value = *before});
    }
  }
  return old;
}

// The properties of `a` whose animation isn't the same in `b`.
std::vector<Property> AnimationsNotIn(const Node &a, const Node &b) {
  std::vector<Property> found;
  for (const auto &entry : a.animations) {
    const auto other = b.animations.find(entry.first);
    if (other == b.animations.end() || !(other->second == entry.second)) {
      found.push_back(entry.first);
    }
  }
  return found;
}

// What differs in a node that is in both trees.
NodeChange DiffOf(NodeId id, const Tree &was_tree, const Tree &is_tree) {
  const Node &was = *was_tree.Find(id);
  const Node &is = *is_tree.Find(id);
  const Keys before = KeysOf(was);
  const Keys after = KeysOf(is);
  NodeChange change;
  change.node = id;
  change.structure = was.kind != is.kind || was.parent != is.parent ||
                     was.row != is.row ||
                     IndexIn(was_tree, was, id) != IndexIn(is_tree, is, id);
  change.layout = change.structure || before.layout != after.layout;
  change.paint = was.kind != is.kind || before.paint != after.paint;
  change.text = before.text != after.text;
  const auto clips = [](const PaintKey &key) {
    return key.container && key.container->clip;
  };
  change.reclips = clips(before.paint) != clips(after.paint);
  change.old_values = OldValuesOf(was, is);
  change.started = AnimationsNotIn(is, was);
  change.stopped = AnimationsNotIn(was, is);
  std::erase_if(change.stopped, [&](Property property) {
    return is.animations.contains(property);
  });
  return change;
}

// Whether a diff says anything changed.
bool Reportable(const NodeChange &change, const Node &was, const Node &is) {
  return change.structure || change.layout || change.paint || change.text ||
         !change.started.empty() || !change.stopped.empty() ||
         was.transitions != is.transitions;
}

// What changed in the nodes a window's pending tree touched, against its
// committed tree.
std::vector<NodeChange> ChangesOf(const Tree &was, const Tree &is,
                                  const std::set<NodeId> &touched) {
  std::vector<NodeChange> changes;
  for (const NodeId id : touched) {
    const Node *before = was.Find(id);
    const Node *after = is.Find(id);
    if (before == nullptr && after == nullptr) {
      continue;
    }
    if (before == nullptr || after == nullptr) {
      NodeChange change;
      change.node = id;
      change.structure = true;
      change.layout = true;
      change.paint = true;
      // An animation added with its node starts at this commit.
      if (after != nullptr) {
        for (const auto &entry : after->animations) {
          change.started.push_back(entry.first);
        }
      }
      changes.push_back(change);
      continue;
    }
    NodeChange change = DiffOf(id, was, is);
    if (Reportable(change, *before, *after)) {
      changes.push_back(std::move(change));
    }
  }
  return changes;
}

}  // namespace

// Makes the pending changes of a window that was committed before visible.
void SceneTrees::CommitKept(WindowId id, Pending &pending,
                            CommitResult &result) {
  Window &committed = committed_.at(id);
  if (committed.title != pending.window.title) {
    committed.title = pending.window.title;
    result.retitled.emplace_back(id, committed.title);
  }
  Tree &shown = committed.tree;
  std::vector<NodeChange> changes =
      ChangesOf(shown, pending.window.tree, pending.touched);
  // A node added and removed since the last commit was never shown.
  std::erase_if(pending.removed,
                [&](NodeId node) { return shown.Find(node) == nullptr; });
  for (const NodeId node : pending.touched) {
    if (const Node *now = pending.window.tree.Find(node)) {
      shown.nodes_.insert_or_assign(node, *now);
    } else {
      shown.nodes_.erase(node);
    }
  }
  // A node removed and added again alike is no change, and still is news.
  if (!changes.empty() || !pending.removed.empty()) {
    result.changed.push_back({.id = id,
                              .nodes = std::move(changes),
                              .removed = std::move(pending.removed)});
  }
}

CommitResult SceneTrees::Commit() {
  CommitResult result;
  DecideSets(result);
  DecideGrids(result);
  for (const auto &[id, window] : committed_) {
    const auto found = pending_.find(id);
    if (found == pending_.end() || found->second.fresh) {
      result.destroyed.push_back(id);
    }
  }
  for (auto &[id, pending] : pending_) {
    if (pending.fresh) {
      const Window &window = pending.window;
      result.created.push_back({.id = id,
                                .title = window.title,
                                .width = window.tree.Width(),
                                .height = window.tree.Height(),
                                .min_width = window.min_width,
                                .min_height = window.min_height,
                                .resizable = window.resizable});
      committed_.insert_or_assign(id, pending.window);
      continue;
    }
    CommitKept(id, pending, result);
  }
  std::erase_if(committed_, [&](const auto &entry) {
    return !pending_.contains(entry.first);
  });
  std::erase_if(built_menus_, [&](const auto &entry) {
    return !pending_.contains(entry.first);
  });
  for (auto &[id, pending] : pending_) {
    if (pending.focus) {
      result.focus.push_back({.window = id, .node = *pending.focus});
    }
    for (const auto &[node, request] : pending.scrolls) {
      result.scrolls.push_back(request);
    }
    result.moves.insert(result.moves.end(), pending.moves.begin(),
                        pending.moves.end());
    pending.focus.reset();
    pending.scrolls.clear();
    pending.moves.clear();
    pending.fresh = false;
    pending.touched.clear();
    pending.removed.clear();
    pending.motion_sent.clear();
  }
  result.menus = pending_menus_ != menus_;
  menus_ = pending_menus_;
  changes_ = 0;
  return result;
}

std::expected<void, std::string> SceneTrees::CreatePopUp(WindowId id,
                                                         WindowId owner, int x,
                                                         int y,
                                                         PopUpMenu menu) {
  Window window = BuiltWindow(protocol::app::WindowKind::kNormal, owner, x, y);
  window.pop_up = true;
  return CreateBuilt(id, std::move(window), std::move(menu));
}

std::expected<void, std::string> SceneTrees::CreateSubmenu(WindowId id,
                                                           WindowId owner,
                                                           PopUpMenu menu) {
  return CreateBuilt(id,
                     BuiltWindow(protocol::app::WindowKind::kMenu, owner, 0, 0),
                     std::move(menu));
}

// A window of no size that the worker builds, which takes its content's.
Window SceneTrees::BuiltWindow(protocol::app::WindowKind kind, WindowId owner,
                               int x, int y) {
  // The worker protocol's least minimum, which the encoder takes; the core
  // keeps such a window at its own size, so a menu smaller than this is still
  // shown at the size its items need.
  Window window{.title = "",
                .tree = Tree(0, 0),
                .min_width = scene::kMinWindowSide,
                .min_height = scene::kMinWindowSide,
                .resizable = false,
                .kind = kind,
                .x = x,
                .y = y,
                .anchor = -1,
                .buttons = 0,
                .owner = owner};
  window.built = true;
  return window;
}

std::expected<void, std::string> SceneTrees::CreateBuilt(WindowId id,
                                                         Window window,
                                                         PopUpMenu menu) {
  if (pending_.contains(id) || committed_.contains(id)) {
    return Problem("window " + Number(id) + " is in use");
  }
  if (const auto room = scene::CheckWindowCount(pending_.size()); !room) {
    return Broke(room.error());
  }
  pending_.emplace(id, Pending{.window = std::move(window),
                               .fresh = false,
                               .touched = {},
                               .removed = {},
                               .motion_sent = {},
                               .counts = {},
                               .focus = {},
                               .scrolls = {},
                               .moves = {}});
  if (auto built = BuildMenu(id, std::move(menu)); !built) {
    pending_.erase(id);
    return built;
  }
  committed_.insert_or_assign(id, pending_.at(id).window);
  pending_.at(id).touched.clear();
  return {};
}

void SceneTrees::Discard(WindowId id) {
  pending_.erase(id);
  committed_.erase(id);
  built_menus_.erase(id);
}

const PopUpMenu *SceneTrees::MenuOf(WindowId id) const {
  const auto found = built_menus_.find(id);
  return found == built_menus_.end() || !committed_.contains(id)
             ? nullptr
             : &found->second;
}

PopUpMenu *SceneTrees::ScrollableMenuOf(WindowId id) {
  const auto found = built_menus_.find(id);
  return found == built_menus_.end() || !committed_.contains(id)
             ? nullptr
             : &found->second;
}

std::optional<std::int64_t> SceneTrees::MenuDeadline() const {
  std::optional<std::int64_t> due;
  for (const auto &[id, menu] : built_menus_) {
    if (const auto next = menu.NextDeadline()) {
      due = due ? std::min(*due, *next) : *next;
    }
  }
  return due;
}

std::vector<WindowId> SceneTrees::StepMenus(std::int64_t now) {
  std::vector<WindowId> stale;
  for (auto &[id, menu] : built_menus_) {
    if (menu.Step(now)) {
      stale.push_back(id);
    }
  }
  return stale;
}

std::expected<void, std::string> SceneTrees::RebuildMenu(WindowId id) {
  const auto found = built_menus_.find(id);
  if (found == built_menus_.end() || !pending_.contains(id)) {
    return {};
  }
  PopUpMenu menu = std::move(found->second);
  built_menus_.erase(found);
  return BuildMenu(id, std::move(menu));
}

CommitResult SceneTrees::CommitMenu(WindowId id) {
  CommitResult result;
  const auto found = pending_.find(id);
  if (found == pending_.end() || found->second.fresh ||
      !committed_.contains(id)) {
    return result;
  }
  CommitKept(id, found->second, result);
  found->second.touched.clear();
  return result;
}

const Window *SceneTrees::Committed(WindowId id) const {
  const auto found = committed_.find(id);
  return found == committed_.end() ? nullptr : &found->second;
}

}  // namespace solibre::display
