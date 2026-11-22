// A libFuzzer harness over the scene's value parsers (toolkit-demo Q2): each
// parser is given the input, at most 64 bytes of it, and every number it
// gives must be finite and inside its range.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>
#include <variant>

#include "scene/limits.h"
#include "scene/values.h"

namespace {

using solibre::display::scene::AnimatedKind;
using solibre::display::scene::Offset;
using solibre::display::scene::OffsetPair;
using solibre::display::scene::Quantity;

// Ends the run when `holds` doesn't.
void Require(bool holds) {
  if (!holds) {
    std::abort();
  }
}

bool InRange(double number, double low, double high) {
  return std::isfinite(number) && number >= low && number <= high;
}

bool OffsetOk(const Offset &offset) {
  namespace scene = solibre::display::scene;
  return offset.percent ? InRange(offset.amount, -scene::kMaxOffsetPercent,
                                  scene::kMaxOffsetPercent)
                        : InRange(offset.amount, -scene::kMaxOffsetUnits,
                                  scene::kMaxOffsetUnits);
}

bool QuantityOk(const Quantity &quantity, double most) {
  return quantity.IsName() ? quantity.number == 0
                           : InRange(quantity.number, 0, most);
}

void CheckAnimated(AnimatedKind kind, std::string_view text) {
  namespace scene = solibre::display::scene;
  const auto value = scene::ParseAnimated(kind, text);
  if (!value) {
    return;
  }
  if (const auto *opacity = std::get_if<double>(&*value)) {
    Require(InRange(*opacity, 0, scene::kMaxOpacity));
  }
  if (const auto *offsets = std::get_if<OffsetPair>(&*value)) {
    Require(OffsetOk(offsets->x) && OffsetOk(offsets->y));
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t size) {
  namespace scene = solibre::display::scene;
  if (size > scene::kMaxValueBytes) {
    return 0;
  }
  // The bytes are text to the parsers, which take a view of chars.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const std::string_view text(reinterpret_cast<const char *>(data), size);
  if (const auto decimal = scene::ParseDecimal(text)) {
    Require(std::isfinite(*decimal));
  }
  if (const auto offset = scene::ParseOffset(text)) {
    Require(OffsetOk(*offset));
  }
  if (const auto spacing = scene::ParseSpacing(text)) {
    Require(QuantityOk(*spacing, scene::kMaxSpacing));
  }
  if (const auto duration = scene::ParseDuration(text)) {
    Require(QuantityOk(*duration, scene::kMaxDurationMs));
  }
  static_cast<void>(scene::ParseColourValue(text));
  for (const auto kind : {AnimatedKind::kColour, AnimatedKind::kOpacity,
                          AnimatedKind::kOffsets}) {
    CheckAnimated(kind, text);
  }
  return 0;
}
