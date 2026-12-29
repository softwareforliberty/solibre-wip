#include "grid_input.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>

#include "grid_editor.h"
#include "protocol/app.h"
#include "scene/grid_geometry.h"
#include "scene/grid_keys.h"
#include "scene/keysyms.h"
#include "scene/printable.h"

namespace solibre::toolkit::detail {

namespace {

namespace app = display::protocol::app;
using display::GridKey;

// The bits of an `app` event's modifiers: 1 Super, 2 Shift, 4 Alt, 8 Ctrl.
constexpr std::uint8_t kSuperBit = 1;
constexpr std::uint8_t kShiftBit = 2;
constexpr std::uint8_t kAltBit = 4;
constexpr std::uint8_t kControlBit = 8;

/// The modifiers a key was pressed with.
class Held {
 public:
  explicit Held(std::uint8_t bits) : bits_(bits) {}
  [[nodiscard]] bool Shift() const { return (bits_ & kShiftBit) != 0; }
  /// Control, Super or Alt: the key is a command, not a grid's.
  [[nodiscard]] bool Command() const {
    return (bits_ & (kSuperBit | kAltBit | kControlBit)) != 0;
  }

 private:
  std::uint8_t bits_;
};

// The outbox here has no limit on the events a call adds.
constexpr std::size_t kNoLimit = std::numeric_limits<std::size_t>::max();

std::optional<GridKey> ArrowOf(std::uint32_t keysym) {
  switch (keysym) {
    case display::keysym::kLeft:
      return GridKey::kLeft;
    case display::keysym::kRight:
      return GridKey::kRight;
    case display::keysym::kUp:
      return GridKey::kUp;
    case display::keysym::kDown:
      return GridKey::kDown;
    default:
      return std::nullopt;
  }
}

// Tab and Enter, with or without Shift (ISO_Left_Tab is Shift+Tab).
std::optional<GridKey> TabOrEnterOf(std::uint32_t keysym, bool shift) {
  if (keysym == display::keysym::kIsoLeftTab) {
    return GridKey::kShiftTab;
  }
  if (keysym == display::keysym::kTab) {
    return shift ? GridKey::kShiftTab : GridKey::kTab;
  }
  if (keysym == display::keysym::kReturn ||
      keysym == display::keysym::kKeypadEnter) {
    return shift ? GridKey::kShiftEnter : GridKey::kEnter;
  }
  return std::nullopt;
}

}  // namespace

std::optional<GridKey> GridKeyOf(const app::Key &key) {
  const Held held(key.modifiers);
  if (held.Command()) {
    return std::nullopt;
  }
  if (const auto leaving = TabOrEnterOf(key.keysym, held.Shift())) {
    return leaving;
  }
  switch (key.keysym) {
    case display::keysym::kBackSpace:
      return GridKey::kBackSpace;
    case display::keysym::kDelete:
      return GridKey::kDelete;
    case display::keysym::kF2:
      return GridKey::kF2;
    case display::keysym::kEscape:
      return GridKey::kEscape;
    default:
      break;
  }
  // Shift with an arrow selects, which a grid does not (R16).
  if (const auto arrow = ArrowOf(key.keysym)) {
    return held.Shift() ? std::nullopt : arrow;
  }
  return display::IsPrintable(key.text) ? std::optional(GridKey::kText)
                                        : std::nullopt;
}

std::optional<GridKey> EditKeyOf(const app::Key &key) {
  const std::optional<GridKey> grid_key = GridKeyOf(key);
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
      return Held(key.modifiers).Shift() ? std::nullopt : grid_key;
    default:
      return std::nullopt;
  }
}

std::optional<display::GridEffects> GridInput::Key(const app::Key &key) {
  const std::optional<GridKey> grid_key = GridKeyOf(key);
  if (!grid_key) {
    return std::nullopt;
  }
  return editor_.Key(*grid_key, key.text, kNoLimit);
}

std::optional<display::GridEffects> GridInput::EditKey(
    const app::Key &key, std::string_view field_text) {
  const std::optional<GridKey> grid_key = EditKeyOf(key);
  if (!grid_key) {
    return std::nullopt;
  }
  return editor_.EditKey(*grid_key, field_text, kNoLimit);
}

display::GridEffects GridInput::Press(const display::scene::GridHit &hit,
                                      std::uint64_t time,
                                      std::string_view field_text) {
  constexpr std::uint64_t kDoublePressMillis = 500;
  constexpr int kMostPresses = 255;
  const bool again = last_ && last_->kind == hit.kind &&
                     last_->cell == hit.cell && time >= last_->time &&
                     time - last_->time <= kDoublePressMillis;
  const int count = again ? std::min(last_->count + 1, kMostPresses) : 1;
  last_ = LastPress{hit.kind, hit.cell, time, count};
  return editor_.Press(hit, count, field_text, kNoLimit);
}

display::GridEffects GridInput::BarPress() {
  return editor_.BarPressed(kNoLimit);
}

display::GridEffects GridInput::FieldPress(display::GridField field) {
  return editor_.FieldPressed(field);
}

}  // namespace solibre::toolkit::detail
