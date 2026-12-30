#include "menus.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Our own headers, which are not the C library's.
#include "limits.h"  // NOLINT(modernize-deprecated-headers)
#include "rules.h"   // NOLINT(modernize-deprecated-headers)

namespace solibre::display::scene {
namespace {

constexpr std::string_view kSuper = "Super+";
constexpr std::string_view kShift = "Shift+";

// UTF-8's byte ranges and code point classes are the encoding's numbers.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// What a UTF-8 lead byte of one length says: the bits of the code point it
// holds, how many continuation bytes follow, and the first code point that
// length may hold, so a longer form than needed is refused.
struct Lead {
  std::uint8_t payload_mask;
  int continuations;
  std::uint32_t lowest;
};
constexpr std::uint8_t kContinuationMask = 0xC0;
constexpr std::uint8_t kContinuationTag = 0x80;
constexpr std::uint8_t kContinuationBits = 0x3F;
constexpr int kBitsPerContinuation = 6;
constexpr std::uint32_t kLastCodePoint = 0x10FFFF;
constexpr std::uint32_t kFirstSurrogate = 0xD800;
constexpr std::uint32_t kLastSurrogate = 0xDFFF;

// The lead byte's shape, or nothing for a byte that leads no sequence.
std::optional<Lead> LeadOf(std::uint8_t byte) {
  if (byte >= 0xC0 && byte < 0xE0) {
    return Lead{.payload_mask = 0x1F, .continuations = 1, .lowest = 0x80};
  }
  if (byte >= 0xE0 && byte < 0xF0) {
    return Lead{.payload_mask = 0x0F, .continuations = 2, .lowest = 0x800};
  }
  if (byte >= 0xF0 && byte < 0xF8) {
    return Lead{.payload_mask = 0x07, .continuations = 3, .lowest = 0x10000};
  }
  return std::nullopt;
}

// The code point of the sequence at `at` whose lead byte is `lead_byte`, or
// nothing when a continuation byte is not one.
std::optional<std::uint32_t> Continued(std::string_view text, std::size_t at,
                                       std::uint8_t lead_byte,
                                       const Lead &lead) {
  std::uint32_t code = lead_byte & lead.payload_mask;
  for (std::size_t i = 1; std::cmp_less_equal(i, lead.continuations); ++i) {
    const auto next = static_cast<std::uint8_t>(text[at + i]);
    if ((next & kContinuationMask) != kContinuationTag) {
      return std::nullopt;
    }
    code = (code << kBitsPerContinuation) | (next & kContinuationBits);
  }
  return code;
}

// The sequence at `at` in `text`: its code point, or nothing when it is not
// well formed, and `at` moved past it.
std::optional<std::uint32_t> Decode(std::string_view text, std::size_t &at) {
  const auto lead_byte = static_cast<std::uint8_t>(text[at]);
  if (lead_byte < kContinuationTag) {
    ++at;
    return lead_byte;
  }
  const auto lead = LeadOf(lead_byte);
  const auto length = lead ? static_cast<std::size_t>(lead->continuations) : 0;
  if (!lead || text.size() - at <= length) {
    return std::nullopt;
  }
  const auto code = Continued(text, at, lead_byte, *lead);
  if (!code) {
    return std::nullopt;
  }
  const bool surrogate = *code >= kFirstSurrogate && *code <= kLastSurrogate;
  if (*code < lead->lowest || *code > kLastCodePoint || surrogate) {
    return std::nullopt;
  }
  at += length + 1;
  return code;
}

// Whether a code point is a control, a bidi embedding or override
// (U+202A to U+202E) or a bidi isolate (U+2066 to U+2069).
bool IsHidden(std::uint32_t code) {
  return code < 0x20 || (code >= 0x7F && code <= 0x9F) ||
         (code >= 0x202A && code <= 0x202E) ||
         (code >= 0x2066 && code <= 0x2069);
}

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

bool IsTitle(std::string_view title, bool may_be_empty) {
  return (may_be_empty || !title.empty()) &&
         title.size() <= kMaxMenuTitleBytes && IsDisplayText(title);
}

Check Broken(Rule rule) { return std::unexpected(rule); }

// Checks an item's id and title against the ids held so far, which it adds
// the id to: a separator has id 0 and no title, an item of a pop-up menu
// (`titled`) has one.
Check CheckItemShape(const MenuItemSpec &item, std::set<std::uint32_t> &ids,
                     bool titled) {
  const bool separator = item.item == 0;
  const bool untitled =
      separator ? !item.title.empty() : titled && item.title.empty();
  if (item.item > kMaxItemId || !IsTitle(item.title, true) || untitled) {
    return Broken(Rule::kMenuItemInvalid);
  }
  if (!separator && !ids.insert(item.item).second) {
    return Broken(Rule::kMenuItemRepeated);
  }
  if (item.checked && !item.checkable) {
    return Broken(Rule::kCheckedNotCheckable);
  }
  return {};
}

// Checks one item against the ids and shortcuts held so far, which it adds
// itself to.
Check CheckLeaf(const MenuItemSpec &item, std::set<std::uint32_t> &ids,
                std::vector<Shortcut> &shortcuts) {
  if (const Check shape = CheckItemShape(item, ids, false); !shape) {
    return shape;
  }
  if (item.is_submenu || !item.submenu.empty()) {
    return Broken(Rule::kMenuItemInvalid);
  }
  if (item.shortcut.empty()) {
    return {};
  }
  const auto parsed = ParseShortcut(item.shortcut);
  if (!parsed) {
    return Broken(parsed.error());
  }
  if (std::ranges::find(shortcuts, *parsed) != shortcuts.end()) {
    return Broken(Rule::kShortcutRepeated);
  }
  shortcuts.push_back(*parsed);
  return {};
}

// Checks a submenu item: its shape, no shortcut, and each of its items by
// `check_inner`, which holds ids once across the whole menu.
template <typename CheckInner>
Check CheckSubmenuItem(const MenuItemSpec &item, std::set<std::uint32_t> &ids,
                       bool titled, CheckInner check_inner) {
  if (const Check shape = CheckItemShape(item, ids, titled); !shape) {
    return shape;
  }
  if (!item.shortcut.empty()) {
    return Broken(Rule::kShortcutInvalid);
  }
  for (const MenuItemSpec &inner : item.submenu) {
    if (const Check checked = check_inner(inner); !checked) {
      return checked;
    }
  }
  return {};
}

// Checks one item of a menu, a submenu item with its items, which are plain
// ones: ids and shortcuts are held once across the whole menu.
Check CheckItem(const MenuItemSpec &item, std::set<std::uint32_t> &ids,
                std::vector<Shortcut> &shortcuts) {
  if (!item.is_submenu) {
    return CheckLeaf(item, ids, shortcuts);
  }
  return CheckSubmenuItem(item, ids, false, [&](const MenuItemSpec &inner) {
    return CheckLeaf(inner, ids, shortcuts);
  });
}

// Whether a key may end a shortcut: a letter or a digit, but not Q or W
// without Shift, which close the app and the window.
bool IsShortcutKey(char key, bool shift) {
  const bool known = (key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9');
  const bool taken = !shift && (key == 'Q' || key == 'W');
  return known && !taken;
}

}  // namespace

bool IsDisplayText(std::string_view text) {
  std::size_t at = 0;
  while (at < text.size()) {
    const auto code = Decode(text, at);
    if (!code || IsHidden(*code)) {
      return false;
    }
  }
  return true;
}

std::expected<Shortcut, Rule> ParseShortcut(std::string_view text) {
  const auto invalid = std::unexpected(Rule::kShortcutInvalid);
  if (!text.starts_with(kSuper)) {
    return invalid;
  }
  text.remove_prefix(kSuper.size());
  Shortcut shortcut;
  if (text.starts_with(kShift)) {
    shortcut.shift = true;
    text.remove_prefix(kShift.size());
  }
  if (text.size() != 1) {
    return invalid;
  }
  shortcut.key = text.front();
  if (!IsShortcutKey(shortcut.key, shortcut.shift)) {
    return invalid;
  }
  return shortcut;
}

bool AppMenus::Set(std::size_t index, MenuSpec spec) {
  if (index > menus_.size()) {
    return false;
  }
  if (index == menus_.size()) {
    menus_.push_back(std::move(spec));
  } else {
    menus_.at(index) = std::move(spec);
  }
  return true;
}

bool AppMenus::SetSubmenu(std::size_t index, std::uint32_t item,
                          std::vector<MenuItemSpec> items) {
  if (index >= menus_.size()) {
    return false;
  }
  auto &own = menus_.at(index).items;
  const auto holder = std::ranges::find_if(own, [item](const MenuItemSpec &s) {
    return s.item == item && s.is_submenu;
  });
  if (holder == own.end()) {
    return false;
  }
  holder->submenu = std::move(items);
  return true;
}

void AppMenus::RemoveFrom(std::size_t index) {
  if (index < menus_.size()) {
    menus_.erase(menus_.begin() + static_cast<std::ptrdiff_t>(index),
                 menus_.end());
  }
}

namespace {

// The first item of the menus, a submenu's items after the submenu item
// itself, that `wanted` accepts.
template <typename Wanted>
const MenuItemSpec *FirstItem(const std::vector<MenuSpec> &menus,
                              const Wanted &wanted) {
  for (const MenuSpec &menu : menus) {
    for (const MenuItemSpec &item : menu.items) {
      if (wanted(item)) {
        return &item;
      }
      const auto inner = std::ranges::find_if(item.submenu, wanted);
      if (inner != item.submenu.end()) {
        return &*inner;
      }
    }
  }
  return nullptr;
}

}  // namespace

const MenuItemSpec *AppMenus::Find(std::uint32_t item) const {
  if (item == 0) {
    return nullptr;
  }
  return FirstItem(menus_, [item](const MenuItemSpec &candidate) {
    return candidate.item == item;
  });
}

std::optional<std::uint32_t> AppMenus::Match(const Shortcut &shortcut) const {
  const MenuItemSpec *const found =
      FirstItem(menus_, [&shortcut](const MenuItemSpec &item) {
        if (!item.enabled || item.shortcut.empty()) {
          return false;
        }
        const auto parsed = ParseShortcut(item.shortcut);
        return parsed && *parsed == shortcut;
      });
  if (found == nullptr) {
    return std::nullopt;
  }
  return found->item;
}

bool HasCheckGutter(const std::vector<MenuItemSpec> &items) {
  return std::ranges::any_of(items, &MenuItemSpec::checkable);
}

namespace {

// A plain item of a pop-up or a menu window: it opens no submenu, and its
// shortcut is text to show.
Check CheckShownItem(const MenuItemSpec &item, std::set<std::uint32_t> &ids) {
  if (const Check shape = CheckItemShape(item, ids, true); !shape) {
    return shape;
  }
  if (item.is_submenu || !item.submenu.empty()) {
    return Broken(Rule::kMenuItemInvalid);
  }
  if (item.shortcut.size() > kMaxShortcutBytes ||
      !IsDisplayText(item.shortcut)) {
    return Broken(Rule::kShortcutInvalid);
  }
  return {};
}

// The items of a pop-up or of a menu window, whose items may open submenus
// when `submenus` is set: a submenu item has no shortcut and plain items.
Check CheckShownItems(const std::vector<MenuItemSpec> &items, bool submenus) {
  if (items.empty()) {
    return Broken(Rule::kMenuHasNoItems);
  }
  std::set<std::uint32_t> ids;
  for (const MenuItemSpec &item : items) {
    const Check checked =
        submenus && item.is_submenu
            ? CheckSubmenuItem(item, ids, true,
                               [&](const MenuItemSpec &inner) {
                                 return CheckShownItem(inner, ids);
                               })
            : CheckShownItem(item, ids);
    if (!checked) {
      return checked;
    }
  }
  return {};
}

}  // namespace

Check CheckPopUpItems(const std::vector<MenuItemSpec> &items) {
  return CheckShownItems(items, false);
}

Check CheckMenuWindowItems(const std::vector<MenuItemSpec> &items) {
  return CheckShownItems(items, true);
}

Check CheckItemBatch(std::span<const MenuItemSpec> batch, bool in_submenu) {
  std::set<std::uint32_t> ids;
  for (const MenuItemSpec &item : batch) {
    if (const Check shape = CheckItemShape(item, ids, false); !shape) {
      return shape;
    }
    if (item.is_submenu && in_submenu) {
      return Broken(Rule::kMenuItemInvalid);
    }
    if (item.is_submenu && !item.shortcut.empty()) {
      return Broken(Rule::kShortcutInvalid);
    }
    if (!item.shortcut.empty()) {
      if (const auto parsed = ParseShortcut(item.shortcut); !parsed) {
        return Broken(parsed.error());
      }
    }
  }
  return {};
}

Check CheckMenuHead(std::size_t index, std::string_view title) {
  if (index >= kMaxMenus) {
    return Broken(Rule::kTooManyMenus);
  }
  if (!IsTitle(title, false)) {
    return Broken(Rule::kMenuTitleInvalid);
  }
  return {};
}

Check CheckMenus(const AppMenus &menus) {
  if (menus.Menus().size() > kMaxMenus) {
    return Broken(Rule::kTooManyMenus);
  }
  std::set<std::uint32_t> ids;
  std::vector<Shortcut> shortcuts;
  for (const MenuSpec &menu : menus.Menus()) {
    if (!IsTitle(menu.title, false)) {
      return Broken(Rule::kMenuTitleInvalid);
    }
    for (const MenuItemSpec &item : menu.items) {
      if (const auto checked = CheckItem(item, ids, shortcuts); !checked) {
        return checked;
      }
    }
  }
  return {};
}

}  // namespace solibre::display::scene
