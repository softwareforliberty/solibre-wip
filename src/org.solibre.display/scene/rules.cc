#include "rules.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

// Our own header, which is not the C library's.
#include "limits.h"  // NOLINT(modernize-deprecated-headers)

namespace solibre::display::scene {
namespace {

Check Broken(Rule rule) { return std::unexpected(rule); }

// Passes when `holds`, and otherwise breaks `rule`.
Check Require(bool holds, Rule rule) { return holds ? Check() : Broken(rule); }

bool IsContainer(Kind kind) {
  return kind == Kind::kBox || kind == Kind::kButton || kind == Kind::kScroll ||
         kind == Kind::kList;
}

bool IsControl(Kind kind) {
  return kind == Kind::kButton || kind == Kind::kField || kind == Kind::kList;
}

// Whether a `max-` that is set is below its `min-`.
bool BelowMinimum(int minimum, int maximum) {
  return maximum != kNoMaximum && maximum < minimum;
}

// A UTF-8 continuation byte is 10xxxxxx.
constexpr std::uint8_t kContinuationMask = 0xC0;
constexpr std::uint8_t kContinuationTag = 0x80;

constexpr std::array<std::string_view, 9> kRoles = {
    "window", "group",     "button", "text-field", "label",
    "list",   "list-item", "image",  "progress"};

}  // namespace

std::string_view Describe(Rule rule) {
  switch (rule) {
    case Rule::kTooManyChanges:
      return "more than 4096 changes before a commit";
    case Rule::kTooManyWindows:
      return "more than 8 windows";
    case Rule::kWindowTooWide:
      return "window is more than 8192 device pixels across";
    case Rule::kTooManyDevicePixels:
      return "windows are more than 64 Mi device pixels in all";
    case Rule::kMinimumOutOfRange:
      return "minimum size is not from 64 to the window's size";
    case Rule::kTooManyNodes:
      return "more than 4096 nodes in a window";
    case Rule::kTooDeep:
      return "node is deeper than 32";
    case Rule::kParentHoldsNothing:
      return "parent is a text, field, surface or region";
    case Rule::kControlUnderButton:
      return "a control is under a button";
    case Rule::kScrollHoldsOne:
      return "a scroll holds one child";
    case Rule::kRowOutOfRange:
      return "row is not below the list's rows";
    case Rule::kRowHeld:
      return "row is held by another child";
    case Rule::kRowsBelowChild:
      return "rows are not above every child's row";
    case Rule::kBeforeNotAChild:
      return "before is not a child of the parent";
    case Rule::kBeforeUnderList:
      return "before is set under a list";
    case Rule::kMaximumBelowMinimum:
      return "a maximum size is below its minimum";
    case Rule::kFieldTextTooLong:
      return "field text is longer than its max-length";
    case Rule::kTextTooLong:
      return "text is more than 4096 bytes";
    case Rule::kWindowTextTooLong:
      return "text of a window is more than 256 KiB";
    case Rule::kTooManyMotions:
      return "more than 256 transitions and animations in a window";
    case Rule::kUnknownRole:
      return "role is not an accessibility role";
    case Rule::kCount:
      break;
  }
  return {};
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

bool IsAccessibilityRole(std::string_view name) {
  return std::ranges::find(kRoles, name) != kRoles.end();
}

}  // namespace solibre::display::scene
