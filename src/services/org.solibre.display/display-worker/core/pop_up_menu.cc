#include "pop_up_menu.h"

#include <cstdint>
#include <expected>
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
// U+2713, a check mark.
constexpr const char *kCheckMark = "\xE2\x9C\x93";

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
  explicit Builder(std::uint32_t window) : window_(window) {}

  std::uint32_t Add(std::uint32_t parent, app::NodeKind kind) {
    const std::uint32_t id = next_++;
    out_.emplace_back(app::NodeAdd{window_, id, parent, kind, 0, 0});
    return id;
  }

  void Box(std::uint32_t node, app::Item item, app::Container container,
           app::Direction direction, app::Justify justify, app::Align align,
           std::string gap = "") {
    out_.emplace_back(app::SetBox{window_, node, std::move(item),
                                  std::move(container), direction, justify,
                                  align, std::move(gap)});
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
  std::uint32_t next_ = 1;
  std::vector<app::FromApp> out_;
};

// The root: the window's own box, node 0, and under it the column that the
// window takes its size from, at most `kMaxPopUpWidth` wide.
std::uint32_t AddRoot(Builder &build) {
  build.Box(0, RoleItem("window"), {}, app::Direction::kColumn,
            app::Justify::kStart, app::Align::kStretch);
  const std::uint32_t column = build.Add(0, app::NodeKind::kBox);
  app::Item item = RoleItem("group");
  item.grow = 0;
  item.align_self = app::AlignSelf::kStart;
  item.min_width = scene::kMenuLeastWidth;
  item.max_width = scene::kMaxPopUpWidth;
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
  if (!item.shortcut.empty()) {
    build.Label(build.Add(content, app::NodeKind::kText), item.shortcut,
                "menu.shortcut", 0);
  }
  return button;
}

}  // namespace

std::expected<PopUpMenu, scene::Rule> PopUpMenu::Make(
    std::vector<scene::MenuItemSpec> items) {
  if (const auto checked = scene::CheckPopUpItems(items); !checked) {
    return std::unexpected(checked.error());
  }
  return PopUpMenu(std::move(items));
}

std::expected<PopUpMenu, scene::Rule> PopUpMenu::FromWire(
    const std::vector<app::MenuItem> &items) {
  std::vector<scene::MenuItemSpec> specs;
  specs.reserve(items.size());
  for (const app::MenuItem &item : items) {
    specs.push_back({item.item, item.title, item.enabled, item.shortcut,
                     item.checkable, item.checked});
  }
  return Make(std::move(specs));
}

std::vector<app::FromApp> PopUpMenu::Build(std::uint32_t window) {
  buttons_.clear();
  checked_.clear();
  Builder build(window);
  const std::uint32_t column = AddRoot(build);
  const bool any_checked = scene::HasCheckGutter(items_);
  for (const scene::MenuItemSpec &item : items_) {
    if (item.item == 0) {
      AddSeparator(build, column);
      continue;
    }
    const std::uint32_t button = AddItem(build, column, item, any_checked);
    if (item.enabled) {
      buttons_.emplace(button, item.item);
    }
    if (item.checkable) {
      checked_.emplace(button, item.checked);
    }
  }
  return build.Take();
}

std::optional<bool> PopUpMenu::CheckedState(std::uint32_t node) const {
  const auto found = checked_.find(node);
  if (found == checked_.end()) {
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
