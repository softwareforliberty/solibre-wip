#include "rules.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

// Our own header, which is not the C library's.
#include "limits.h"  // NOLINT(modernize-deprecated-headers)
#include "menus.h"

namespace solibre::display::scene {
namespace {

Check Broken(Rule rule) { return std::unexpected(rule); }

// Passes when `holds`, and otherwise breaks `rule`.
Check Require(bool holds, Rule rule) { return holds ? Check() : Broken(rule); }

bool IsContainer(Kind kind) {
  return kind == Kind::kBox || kind == Kind::kButton || kind == Kind::kScroll ||
         kind == Kind::kList || kind == Kind::kChoice;
}

// Whether a `max-` that is set is below its `min-`.
bool BelowMinimum(int minimum, int maximum) {
  return maximum != kNoMaximum && maximum < minimum;
}

// A UTF-8 continuation byte is 10xxxxxx.
constexpr std::uint8_t kContinuationMask = 0xC0;
constexpr std::uint8_t kContinuationTag = 0x80;

constexpr std::array<std::string_view, 24> kRoles = {
    "window", "group",     "button",   "text-field",        "label",
    "list",   "list-item", "image",    "progress",          "menu-bar",
    "menu",   "menu-item", "toolbar",  "text-area",         "switch",
    "grid",   "link",      "checkbox", "radio-group",       "radio",
    "select", "separator", "heading",  "menu-item-checkbox"};

struct Described {
  Rule rule;
  std::string_view text;
};
constexpr std::array<Described, 46> kDescribed{{
    {Rule::kTooManyChanges, "more than 4096 changes before a commit"},
    {Rule::kTooManyWindows, "more than 256 windows"},
    {Rule::kWindowTooWide, "window is more than 8192 device pixels across"},
    {Rule::kTooManyDevicePixels,
     "windows are more than 64 Mi device pixels in all"},
    {Rule::kMinimumOutOfRange,
     "minimum size is not from 64 to the window's size"},
    {Rule::kTooManyNodes, "more than 4096 nodes in a window"},
    {Rule::kTooDeep, "node is deeper than 32"},
    {Rule::kParentHoldsNothing, "parent is a text, field, surface or region"},
    {Rule::kControlUnderButton, "a control is under a button"},
    {Rule::kScrollHoldsOne, "a scroll holds one child"},
    {Rule::kRowOutOfRange, "row is not below the list's rows"},
    {Rule::kRowHeld, "row is held by another child"},
    {Rule::kRowsBelowChild, "rows are not above every child's row"},
    {Rule::kBeforeNotAChild, "before is not a child of the parent"},
    {Rule::kBeforeUnderList, "before is set under a list"},
    {Rule::kMaximumBelowMinimum, "a maximum size is below its minimum"},
    {Rule::kFieldTextTooLong, "field text is longer than its max-length"},
    {Rule::kTextTooLong, "text is more than 4096 bytes"},
    {Rule::kWindowTextTooLong, "text of a window is more than 256 KiB"},
    {Rule::kTooManyMotions,
     "more than 256 transitions and animations in a window"},
    {Rule::kTooManyTextAreas, "more than 4 text areas in a window"},
    {Rule::kUnknownRole, "role is not an accessibility role"},
    {Rule::kTooManyMenus, "more than 8 further menus"},
    {Rule::kMenuTitleInvalid,
     "menu title is not 1 to 64 bytes of display text"},
    {Rule::kTooManyMenuItems, "more than 32 items in a menu"},
    {Rule::kMenuItemInvalid,
     "item id is above 2147483647 or its title is not at most 64 bytes of "
     "display text, empty for a separator"},
    {Rule::kMenuItemRepeated, "item id is held by another item"},
    {Rule::kShortcutInvalid,
     "shortcut is not Super+ or Super+Shift+ then A to Z or 0 to 9, other "
     "than Super+Q and Super+W"},
    {Rule::kShortcutRepeated, "shortcut is held by another item"},
    {Rule::kWindowTooSmall, "window is smaller than its kind allows"},
    {Rule::kTooManyGrids, "more than 1 grid in a window"},
    {Rule::kPanelFromDesktop, "the desktop asks for a panel window"},
    {Rule::kPopUpFromDesktop, "the desktop asks for a pop-up menu"},
    {Rule::kOwnerFromDesktop, "the desktop names an owner"},
    {Rule::kOwnerNotAWindow, "owner is not a shown normal window of the app"},
    {Rule::kAnchorNotANode, "anchor is not a node of the owner's window"},
    {Rule::kPopUpTreeMessage,
     "a node message names a pop-up menu or a desktop menu window"},
    {Rule::kMenuHasNoItems, "a menu has no items"},
    {Rule::kItemsOnlyForMenu, "items are for a menu window alone"},
    {Rule::kTabTitleInvalid, "tab title is not 1 to 32 bytes of display text"},
    {Rule::kTooltipInvalid,
     "tooltip is not empty or 1 to 255 bytes of display text"},
    {Rule::kDividerPaneNotASibling, "divider's pane is not a sibling box"},
    {Rule::kDividerRangeInverted, "divider's minimum is above its maximum"},
    {Rule::kFocusStopOutsideBox, "focus stop is not a node inside its box"},
    {Rule::kRadioMixed, "a radio option is mixed"},
    {Rule::kCheckedNotCheckable, "a menu item is checked but not checkable"},
}};
static_assert(kDescribed.size() == static_cast<std::size_t>(Rule::kCount),
              "a rule of the scene has no description");

}  // namespace

std::string_view Describe(Rule rule) {
  const auto *const found =
      std::ranges::find(kDescribed, rule, &Described::rule);
  return found == kDescribed.end() ? std::string_view{} : found->text;
}

Check CheckChanges(std::size_t changes) {
  return Require(changes < kMaxChanges, Rule::kTooManyChanges);
}

Check CheckWindowCount(std::size_t windows) {
  return Require(windows < kMaxWindows, Rule::kTooManyWindows);
}

Check CheckDevicePixelsAcross(std::int64_t pixels) {
  return Require(pixels <= kMaxDevicePixels, Rule::kWindowTooWide);
}

Check CheckTotalDevicePixels(std::int64_t pixels) {
  return Require(pixels <= kMaxTotalDevicePixels, Rule::kTooManyDevicePixels);
}

Check CheckWindowSize(WindowKind kind, int width, int height, int minimum) {
  const int floor = kind == WindowKind::kNormal || kind == WindowKind::kPanel
                        ? minimum
                        : kMinDesktopWindowSide;
  return Require(width >= floor && height >= floor, Rule::kWindowTooSmall);
}

Check CheckPanelFrom(bool from_desktop) {
  return Require(!from_desktop, Rule::kPanelFromDesktop);
}

Check CheckPopUpFrom(bool from_desktop) {
  return Require(!from_desktop, Rule::kPopUpFromDesktop);
}

Check CheckOwner(bool from_desktop, bool is_shown_normal_window) {
  if (from_desktop) {
    return Broken(Rule::kOwnerFromDesktop);
  }
  return Require(is_shown_normal_window, Rule::kOwnerNotAWindow);
}

Check CheckAnchor(bool is_node_of_owner_window) {
  return Require(is_node_of_owner_window, Rule::kAnchorNotANode);
}

Check CheckNodeMessageWindow(bool is_pop_up_or_desktop_menu) {
  return Require(!is_pop_up_or_desktop_menu, Rule::kPopUpTreeMessage);
}

Check CheckWindowHasItems(WindowKind kind, bool has_items) {
  if (kind == WindowKind::kMenu) {
    return Require(has_items, Rule::kMenuHasNoItems);
  }
  return Require(!has_items, Rule::kItemsOnlyForMenu);
}

Check CheckTabTitle(std::string_view title) {
  return Require(!title.empty() && title.size() <= kMaxTabTitleBytes &&
                     IsDisplayText(title),
                 Rule::kTabTitleInvalid);
}

Check CheckWindowMinimum(int min_width, int min_height, int width, int height) {
  const bool fits = min_width >= kMinWindowSide && min_width <= width &&
                    min_height >= kMinWindowSide && min_height <= height;
  return Require(fits, Rule::kMinimumOutOfRange);
}

Check CheckNodeCount(std::size_t nodes) {
  return Require(nodes < kMaxNodes, Rule::kTooManyNodes);
}

Check CheckDepth(int parent_depth) {
  return Require(parent_depth < kMaxDepth, Rule::kTooDeep);
}

Check CheckChild(Kind parent, Kind child, std::size_t parent_children) {
  if (!IsContainer(parent)) {
    return Broken(Rule::kParentHoldsNothing);
  }
  if (parent == Kind::kButton && IsControl(child)) {
    return Broken(Rule::kControlUnderButton);
  }
  return Require(parent != Kind::kScroll || parent_children == 0,
                 Rule::kScrollHoldsOne);
}

Check CheckTooltip(std::string_view text) {
  return Require(text.size() <= kMaxTooltipBytes && IsDisplayText(text),
                 Rule::kTooltipInvalid);
}

Check CheckDivider(bool pane_is_a_sibling_box, int min_width, int max_width) {
  if (!pane_is_a_sibling_box) {
    return Broken(Rule::kDividerPaneNotASibling);
  }
  return Require(min_width <= max_width, Rule::kDividerRangeInverted);
}

Check CheckFocusStop(std::int32_t node, bool is_inside_the_box) {
  return Require(node == -1 || is_inside_the_box, Rule::kFocusStopOutsideBox);
}

Check CheckChoice(ChoiceShape shape, ChoiceState state) {
  return Require(shape != ChoiceShape::kRadio || state != ChoiceState::kMixed,
                 Rule::kRadioMixed);
}

std::vector<std::size_t> RadioGroup(std::span<const Sibling> children,
                                    std::size_t index) {
  const auto is_radio = [](const Sibling &child) {
    return child.kind == Kind::kChoice && child.shape == ChoiceShape::kRadio;
  };
  std::vector<std::size_t> group;
  if (index >= children.size() || !is_radio(children[index])) {
    return group;
  }
  for (std::size_t at = 0; at < children.size(); ++at) {
    if (is_radio(children[at])) {
      group.push_back(at);
    }
  }
  return group;
}

Check CheckRow(std::uint32_t row, std::uint32_t rows, bool held) {
  if (row >= rows) {
    return Broken(Rule::kRowOutOfRange);
  }
  return Require(!held, Rule::kRowHeld);
}

Check CheckRowsAgainst(std::uint32_t rows,
                       std::optional<std::uint32_t> highest_held_row) {
  return Require(!highest_held_row || *highest_held_row < rows,
                 Rule::kRowsBelowChild);
}

Check CheckBefore(std::uint32_t before, Kind parent, bool is_child_of_parent) {
  if (before == 0) {
    return {};
  }
  return Require(parent != Kind::kList, Rule::kBeforeUnderList).and_then([&] {
    return Require(is_child_of_parent, Rule::kBeforeNotAChild);
  });
}

Check CheckItem(const ItemBounds &bounds) {
  return Require(!BelowMinimum(bounds.min_width, bounds.max_width) &&
                     !BelowMinimum(bounds.min_height, bounds.max_height),
                 Rule::kMaximumBelowMinimum);
}

Check CheckFieldText(std::string_view text, std::size_t max_length) {
  // A code point starts at each byte that isn't a continuation byte.
  const auto code_points =
      static_cast<std::size_t>(std::ranges::count_if(text, [](char byte) {
        return (static_cast<std::uint8_t>(byte) & kContinuationMask) !=
               kContinuationTag;
      }));
  return Require(code_points <= max_length, Rule::kFieldTextTooLong);
}

Check CheckRole(std::string_view role) {
  return Require(role.empty() || IsAccessibilityRole(role), Rule::kUnknownRole);
}

bool IsControl(Kind kind) {
  return kind == Kind::kButton || kind == Kind::kField ||
         kind == Kind::kTextArea || kind == Kind::kSwitch ||
         kind == Kind::kChoice || kind == Kind::kGrid || kind == Kind::kList;
}

bool IsGridField(Kind kind) { return kind == Kind::kField; }

bool IsGridNode(Kind kind) { return kind == Kind::kGrid; }

Check CheckText(std::string_view text) {
  return Require(text.size() <= kMaxTextBytes, Rule::kTextTooLong);
}

Check WindowCounts::CheckNode() const { return CheckNodeCount(nodes); }

Check WindowCounts::CheckText(std::size_t added) const {
  return Require(
      added <= kMaxWindowTextBytes && text_bytes <= kMaxWindowTextBytes - added,
      Rule::kWindowTextTooLong);
}

Check WindowCounts::CheckMotion() const {
  return Require(motions < kMaxMotions, Rule::kTooManyMotions);
}

Check WindowCounts::CheckTextArea() const {
  return Require(text_areas < kMaxTextAreas, Rule::kTooManyTextAreas);
}

Check WindowCounts::CheckGrid() const {
  return Require(grids < kMaxGrids, Rule::kTooManyGrids);
}

bool IsAccessibilityRole(std::string_view name) {
  return std::ranges::find(kRoles, name) != kRoles.end();
}

}  // namespace solibre::display::scene
