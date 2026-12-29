#include "grid_keys.h"

#include <cstdint>
#include <optional>
#include <string_view>

#include "keysyms.h"
#include "printable.h"

namespace solibre::display {

namespace {

std::optional<GridKey> ArrowOf(std::uint32_t keysym) {
  switch (keysym) {
    case keysym::kLeft:
      return GridKey::kLeft;
    case keysym::kRight:
      return GridKey::kRight;
    case keysym::kUp:
      return GridKey::kUp;
    case keysym::kDown:
      return GridKey::kDown;
    default:
      return std::nullopt;
  }
}

// Tab and Enter, with or without Shift (ISO_Left_Tab is Shift+Tab).
std::optional<GridKey> TabOrEnterOf(std::uint32_t keysym, bool shift) {
  if (keysym == keysym::kIsoLeftTab) {
    return GridKey::kShiftTab;
  }
  if (keysym == keysym::kTab) {
    return shift ? GridKey::kShiftTab : GridKey::kTab;
  }
  if (keysym == keysym::kReturn || keysym == keysym::kKeypadEnter) {
    return shift ? GridKey::kShiftEnter : GridKey::kEnter;
  }
  return std::nullopt;
}

}  // namespace

std::optional<GridKey> GridKeyFor(std::uint32_t keysym, std::string_view text,
                                  bool shift, bool command) {
  if (command) {
    return std::nullopt;
  }
  if (const auto leaving = TabOrEnterOf(keysym, shift)) {
    return leaving;
  }
  switch (keysym) {
    case keysym::kBackSpace:
      return GridKey::kBackSpace;
    case keysym::kDelete:
      return GridKey::kDelete;
    case keysym::kF2:
      return GridKey::kF2;
    case keysym::kEscape:
      return GridKey::kEscape;
    default:
      break;
  }
  // Shift with an arrow selects, which a grid does not (R16).
  if (const auto arrow = ArrowOf(keysym)) {
    return shift ? std::nullopt : arrow;
  }
  return IsPrintable(text) ? std::optional(GridKey::kText) : std::nullopt;
}

std::optional<GridKey> EditKeyFor(std::uint32_t keysym, bool shift,
                                  bool command) {
  const std::optional<GridKey> grid_key =
      GridKeyFor(keysym, {}, shift, command);
  if (!grid_key) {
    return std::nullopt;
  }
  switch (*grid_key) {
    case GridKey::kTab:
    case GridKey::kShiftTab:
    case GridKey::kEnter:
    case GridKey::kShiftEnter:
    // Up and Down, which a field of one line gives no other use.
    case GridKey::kUp:
    case GridKey::kDown:
      return grid_key;
    case GridKey::kEscape:
      return shift ? std::nullopt : grid_key;
    default:
      return std::nullopt;
  }
}

}  // namespace solibre::display
