#include "pop_up_menu.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <numeric>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "protocol/app.h"
#include "scene/menus.h"
#include "scene/rules.h"

namespace solibre::display {

namespace {

namespace app = protocol::app;

// The sizes of Menus, in units (desktop R26): the gap between an item's title
// and its shortcut, its padding at left and right, a separator's inset, and
// the line in it. The others come from `scene/menus.h`.
constexpr const char *kMenuPadding = "4";
constexpr const char *kItemPadding = "12";
constexpr const char *kItemGap = "16";
constexpr const char *kSeparatorInset = "8";
constexpr int kLineHeight = 1;
constexpr double kBorderWidth = 1;
// U+2713, a check mark.
constexpr const char *kCheckMark = "\xE2\x9C\x93";
// U+25B2 and U+25BC, the arrows of a scrolling menu's end rows.
constexpr const char *kArrowAbove = "\xE2\x96\xB2";
constexpr const char *kArrowBelow = "\xE2\x96\xBC";
// U+203A, the mark of a submenu item.
const std::string kSubmenuArrow = "\xE2\x80\xBA";

app::Item RoleItem(const char *role) {
  app::Item item;
  item.role = role;
  return item;
}

app::Item StretchItem(const char *role = "group") {
  app::Item item = RoleItem(role);
  item.align_self = app::AlignSelf::kStretch;
  return item;
}

// Adds messages for nodes in the order the toolkit sends them: a node's add,
// then its record, then its children.
class Builder {
 public:
  /// Numbers the nodes it adds from `first`.
  Builder(std::uint32_t window, std::uint32_t first)
      : window_(window), next_(first) {}

  void Remove(std::uint32_t node) {
    out_.emplace_back(app::NodeRemove{.window = window_, .node = node});
  }

  /// The number the next node has.
  [[nodiscard]] std::uint32_t Next() const { return next_; }

  std::uint32_t Add(std::uint32_t parent, app::NodeKind kind) {
    const std::uint32_t id = next_++;
    out_.emplace_back(app::NodeAdd{.window = window_,
                                   .node = id,
                                   .parent = parent,
                                   .kind = kind,
                                   .row = 0,
                                   .before = 0});
    return id;
  }

  void Box(std::uint32_t node, app::Item item, app::Container container,
           app::Direction direction, app::Justify justify, app::Align align,
           std::string gap = "") {
    out_.emplace_back(app::SetBox{.window = window_,
                                  .node = node,
                                  .item = std::move(item),
                                  .container = std::move(container),
                                  .direction = direction,
                                  .justify = justify,
                                  .align = align,
                                  .gap = std::move(gap)});
  }

  void Button(std::uint32_t node, app::Item item, app::Container container,
              bool enabled) {
    app::SetButton set;
    set.window = window_;
    set.node = node;
    item.enabled = enabled;
    set.item = std::move(item);
    set.container = std::move(container);
    set.direction = app::Direction::kRow;
    set.justify = app::Justify::kCentre;
    set.align = app::Align::kCentre;
    out_.emplace_back(std::move(set));
  }

  // A one-line text that ends in an ellipsis where it is cut. `shrink` is how
  // much of the cut it takes: the title first (R24). A `width` above 0 fixes
  // its width.
  void Label(std::uint32_t node, const std::string &text, const char *colour,
             std::uint16_t shrink, int width = 0, std::uint16_t grow = 0) {
    app::SetText set;
    set.window = window_;
    set.node = node;
    set.item = RoleItem("label");
    set.item.label = text;
    set.item.shrink = shrink;
    set.item.grow = grow;
    if (width > 0) {
      set.item.width = width;
      set.item.max_width = width;
    }
    set.text = text;
    set.font = "font.menu";
    set.colour = colour;
    set.wrap = app::TextWrap::kNone;
    set.overflow = app::Overflow::kEllipsis;
    out_.emplace_back(std::move(set));
  }

  std::vector<app::FromApp> Take() { return std::move(out_); }

 private:
  std::uint32_t window_;
  std::uint32_t next_;
  std::vector<app::FromApp> out_;
};

// The root: the window's own box, node 0, and under it the column that the
// window takes its size from, at most `kMenuMostWidth` wide.
std::uint32_t AddRoot(Builder &build, int height) {
  build.Box(0, RoleItem("window"), {}, app::Direction::kColumn,
            app::Justify::kStart, app::Align::kStretch);
  const std::uint32_t column = build.Add(0, app::NodeKind::kBox);
  app::Item item = RoleItem("group");
  item.grow = 0;
  if (height > 0) {
    item.height = height;
  }
  item.align_self = app::AlignSelf::kStart;
  item.min_width = scene::kMenuLeastWidth;
  item.max_width = scene::kMenuMostWidth;
  app::Container look;
  look.fill = "menu.fill";
  look.border = "menu.border";
  look.border_width = 1;
  look.padding_top = look.padding_right = look.padding_bottom =
      look.padding_left = kMenuPadding;
  build.Box(column, item, look, app::Direction::kColumn, app::Justify::kStart,
            app::Align::kStart);
  return column;
}

// A separator: a row, and in it a line of `menu.separator` (R28).
void AddSeparator(Builder &build, std::uint32_t column) {
  const std::uint32_t row = build.Add(column, app::NodeKind::kBox);
  app::Item row_item = StretchItem();
  row_item.height = scene::kMenuSeparatorHeight;
  app::Container inset;
  inset.padding_top = inset.padding_bottom = kMenuPadding;
  inset.padding_right = inset.padding_left = kSeparatorInset;
  build.Box(row, row_item, inset, app::Direction::kColumn, app::Justify::kStart,
            app::Align::kStretch);
  const std::uint32_t line = build.Add(row, app::NodeKind::kBox);
  app::Item line_item = StretchItem();
  line_item.height = kLineHeight;
  app::Container fill;
  fill.fill = "menu.separator";
  build.Box(line, line_item, fill, app::Direction::kNone, app::Justify::kStart,
            app::Align::kStart);
}

// An arrow row of a menu that scrolls (R43): a row as high as an item with the
// arrow, centered. It is no button, so it picks, hovers and closes nothing.
void AddArrow(Builder &build, std::uint32_t column, const char *arrow) {
  const std::uint32_t row = build.Add(column, app::NodeKind::kBox);
  app::Item row_item = StretchItem();
  row_item.height = scene::kMenuItemHeight;
  build.Box(row, row_item, {}, app::Direction::kRow, app::Justify::kCentre,
            app::Align::kCentre);
  build.Label(build.Add(row, app::NodeKind::kText), arrow, "menu.text", 0);
}

// An item: a button holding a row of its title and, at the far end, its
// shortcut when it has one. The button's node.
std::uint32_t AddItem(Builder &build, std::uint32_t column,
                      const scene::MenuItemSpec &item, bool check_column) {
  const std::uint32_t button = build.Add(column, app::NodeKind::kButton);
  app::Item button_item =
      StretchItem(item.checkable ? "menu-item-checkbox" : "button");
  button_item.height = scene::kMenuItemHeight;
  app::Container look;
  look.fill = "menu.item.fill";
  look.radius = "0";
  look.padding_left = look.padding_right = kItemPadding;
  look.padding_top = look.padding_bottom = "0";
  build.Button(button, button_item, look, item.enabled);
  const std::uint32_t content = build.Add(button, app::NodeKind::kBox);
  app::Item content_item = RoleItem("group");
  content_item.grow = 1;
  build.Box(content, content_item, {}, app::Direction::kRow,
            app::Justify::kSpaceBetween, app::Align::kStart, kItemGap);
  if (check_column) {
    // A column before every title, a check in it for a checked item
    // (toolkit-showcase R25).
    build.Label(build.Add(content, app::NodeKind::kText),
                item.checked ? kCheckMark : "", "menu.text", 0,
                scene::kMenuCheckColumn);
  }
  // With a check column the title takes the room, so it stays by the mark.
  build.Label(build.Add(content, app::NodeKind::kText), item.title, "menu.text",
              1, 0, check_column ? 1 : 0);
  // A submenu item has no shortcut: its arrow is in the shortcut's place
  // (file-tracking R36).
  const std::string &trailing = item.is_submenu ? kSubmenuArrow : item.shortcut;
  if (!trailing.empty()) {
    build.Label(build.Add(content, app::NodeKind::kText), trailing,
                "menu.shortcut", 0);
  }
  return button;
}

// A menu with no room given has all it needs.
constexpr double kRoomless = std::numeric_limits<double>::max();

double HeightOf(const scene::MenuItemSpec &item) {
  return item.item == 0 ? scene::kMenuSeparatorHeight : scene::kMenuItemHeight;
}

// The items' heights together, without the padding around them.
double ItemsHeight(const std::vector<scene::MenuItemSpec> &items) {
  return std::accumulate(items.begin(), items.end(), 0.0,
                         [](double sum, const scene::MenuItemSpec &item) {
                           return sum + HeightOf(item);
                         });
}

}  // namespace

std::expected<PopUpMenu, scene::Rule> PopUpMenu::Make(
    std::vector<scene::MenuItemSpec> items) {
  if (const auto checked = scene::CheckPopUpItems(items); !checked) {
    return std::unexpected(checked.error());
  }
  return PopUpMenu(std::move(items));
}

std::expected<PopUpMenu, scene::Rule> PopUpMenu::MakeMenuWindow(
    std::vector<scene::MenuItemSpec> items) {
  if (const auto checked = scene::CheckMenuWindowItems(items); !checked) {
    return std::unexpected(checked.error());
  }
  return PopUpMenu(std::move(items));
}

PopUpMenu::PopUpMenu(std::vector<scene::MenuItemSpec> items)
    : items_(std::move(items)),
      scroll_(ItemsHeight(items_), kRoomless),
      room_(kRoomless) {}

std::expected<PopUpMenu, scene::Rule> PopUpMenu::FromWire(
    const std::vector<app::MenuItem> &items) {
  std::vector<scene::MenuItemSpec> specs;
  specs.reserve(items.size());
  for (const app::MenuItem &item : items) {
    specs.push_back({.item = item.item,
                     .title = item.title,
                     .enabled = item.enabled,
                     .shortcut = item.shortcut,
                     .checkable = item.checkable,
                     .checked = item.checked});
  }
  return Make(std::move(specs));
}

std::vector<app::FromApp> PopUpMenu::Build(std::uint32_t window) {
  buttons_.clear();
  submenus_.clear();
  checked_.clear();
  Builder build(window, next_node_);
  if (column_ != 0) {
    build.Remove(column_);
  }
  built_ = ViewNow();
  // A menu that scrolls is as tall as its room; one that fits, as its items.
  const bool scrolls = built_.above || built_.below;
  const std::uint32_t column =
      AddRoot(build, scrolls ? static_cast<int>(room_) : 0);
  column_ = column;
  const bool any_checked = scene::HasCheckGutter(items_);
  if (built_.above) {
    AddArrow(build, column, kArrowAbove);
  }
  for (std::size_t i = built_.first; i < built_.end; ++i) {
    const scene::MenuItemSpec &item = items_.at(i);
    if (item.item == 0) {
      AddSeparator(build, column);
      continue;
    }
    const std::uint32_t button = AddItem(build, column, item, any_checked);
    Record(button, item);
  }
  if (built_.below) {
    AddArrow(build, column, kArrowBelow);
  }
  next_node_ = build.Next();
  return build.Take();
}

// What a press, a hover or a check on the item's button node means.
void PopUpMenu::Record(std::uint32_t button, const scene::MenuItemSpec &item) {
  if (item.enabled) {
    (item.is_submenu ? submenus_ : buttons_).emplace(button, item.item);
  }
  if (item.checkable) {
    checked_.emplace(button, item.checked);
  }
}

void PopUpMenu::Fit(double room) {
  room_ = room;
  scroll_ = MenuScroll(ItemsHeight(items_),
                       room - scene::kMenuPadding - scene::kMenuPadding);
}

void PopUpMenu::Scroll(double dy) { scroll_.Wheel(dy); }

void PopUpMenu::Rest(double y, std::int64_t now) {
  // The rows lie inside the border and the padding, at the menu's ends.
  constexpr double kEdge = scene::kMenuPadding + kBorderWidth;
  constexpr double kRow = scene::kMenuItemHeight;
  auto arrow = MenuScroll::Arrow::kNone;
  if (y >= kEdge && y < kEdge + kRow) {
    arrow = MenuScroll::Arrow::kAbove;
  } else if (y >= room_ - kEdge - kRow && y < room_ - kEdge) {
    arrow = MenuScroll::Arrow::kBelow;
  }
  scroll_.Rest(arrow, now);
}

bool PopUpMenu::Step(std::int64_t now) { return scroll_.Step(now) && Stale(); }

std::optional<std::int64_t> PopUpMenu::NextDeadline() const {
  return scroll_.NextDeadline();
}

bool PopUpMenu::Stale() const {
  const View now = ViewNow();
  return now.first != built_.first || now.end != built_.end ||
         now.above != built_.above || now.below != built_.below;
}

// The first shown item is the first that starts at or below the scroll's
// offset, so the last offset shows the last item whole; the shown items are
// those that then fit between the arrow rows.
PopUpMenu::View PopUpMenu::ViewNow() const {
  View view;
  view.above = scroll_.ArrowAbove();
  view.below = scroll_.ArrowBelow();
  double top = 0;
  while (view.first < items_.size() && top < scroll_.Offset()) {
    top += HeightOf(items_.at(view.first++));
  }
  const double arrows =
      scene::kMenuItemHeight * ((view.above ? 1 : 0) + (view.below ? 1 : 0));
  const double viewport = scroll_.Height() - arrows;
  view.end = view.first;
  for (double used = 0; view.end < items_.size(); ++view.end) {
    used += HeightOf(items_.at(view.end));
    if (used > viewport) {
      break;
    }
  }
  return view;
}

std::optional<bool> PopUpMenu::CheckedState(std::uint32_t node) const {
  const auto found = checked_.find(node);
  if (found == checked_.end()) {
    return std::nullopt;
  }
  return found->second;
}

namespace {

// The submenu item `item` among `items`, or their end.
template <typename Items>
auto FindSubmenuItem(Items &items, std::uint32_t item) {
  return std::ranges::find_if(items, [item](const scene::MenuItemSpec &spec) {
    return spec.is_submenu && spec.item == item;
  });
}

}  // namespace

std::optional<std::vector<scene::MenuItemSpec>> PopUpMenu::SubmenuOf(
    std::uint32_t item) const {
  const auto found = FindSubmenuItem(items_, item);
  if (found == items_.end()) {
    return std::nullopt;
  }
  return found->submenu;
}

bool PopUpMenu::SetSubmenu(std::uint32_t item,
                           std::vector<scene::MenuItemSpec> items) {
  const auto found = FindSubmenuItem(items_, item);
  if (found == items_.end()) {
    return false;
  }
  found->submenu = std::move(items);
  return true;
}

std::optional<PopUpMenu::Row> PopUpMenu::RowAt(double y) const {
  double top = kBorderWidth + scene::kMenuPadding +
               (built_.above ? scene::kMenuItemHeight : 0);
  for (std::size_t i = built_.first; i < built_.end; ++i) {
    const scene::MenuItemSpec &item = items_.at(i);
    top += HeightOf(item);
    if (y < top) {
      return y < top - HeightOf(item)
                 ? std::nullopt
                 : std::optional<Row>{
                       Row{.item = item.item,
                           .opens_submenu = item.is_submenu && item.enabled}};
    }
  }
  return std::nullopt;
}

std::optional<double> PopUpMenu::TopOf(std::uint32_t item) const {
  double top = kBorderWidth + scene::kMenuPadding +
               (built_.above ? scene::kMenuItemHeight : 0);
  for (std::size_t i = built_.first; i < built_.end; ++i) {
    if (item != 0 && items_.at(i).item == item) {
      return top;
    }
    top += HeightOf(items_.at(i));
  }
  return std::nullopt;
}

std::optional<std::uint32_t> PopUpMenu::OpensSubmenu(std::uint32_t node) const {
  const auto found = submenus_.find(node);
  if (found == submenus_.end()) {
    return std::nullopt;
  }
  return found->second;
}

std::optional<std::uint32_t> PopUpMenu::Press(std::uint32_t node) const {
  const auto found = buttons_.find(node);
  if (found == buttons_.end()) {
    return std::nullopt;
  }
  return found->second;
}

}  // namespace solibre::display
