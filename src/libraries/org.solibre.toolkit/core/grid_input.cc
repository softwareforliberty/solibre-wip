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

}  // namespace

std::optional<GridKey> GridKeyOf(const app::Key &key) {
  const Held held(key.modifiers);
  return display::GridKeyFor(key.keysym, key.text, held.Shift(),
                             held.Command());
}

std::optional<GridKey> EditKeyOf(const app::Key &key) {
  const Held held(key.modifiers);
  return display::EditKeyFor(key.keysym, held.Shift(), held.Command());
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
  last_ = LastPress{
      .kind = hit.kind, .cell = hit.cell, .time = time, .count = count};
  return editor_.Press(hit, count, field_text, kNoLimit);
}

display::GridEffects GridInput::LinkedFieldPress() {
  return editor_.LinkedFieldPressed(kNoLimit);
}

display::GridEffects GridInput::FieldPress(display::GridField field) {
  return editor_.FieldPressed(field);
}

}  // namespace solibre::toolkit::detail
