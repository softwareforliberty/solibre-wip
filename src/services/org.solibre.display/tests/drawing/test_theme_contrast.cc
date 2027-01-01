// Covers: toolkit-polish-2 R7, R8, R9, R10, R12, Q1
// Covers: canvas-slider R19
// Covers: slider-follow-ups R24
//
// The shipped theme's disabled colors, measured against what they are drawn
// on, in both variants: the switch tracks' state colors, the knob against its
// track, and the other disabled fills and the borders that show their shapes.
#include <algorithm>
#include <array>
#include <cstdio>
#include <format>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "drawing/colour.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "fixtures.h"

// The numbers are the spec's targets.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Colour;
using solibre::display::ColourRole;
using solibre::display::Resolve;
using solibre::display::ResolvedTheme;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::testing::ContrastOf;
using solibre::testing::Expect;

// The smallest contrast of a disabled shape (R7 to R10).
constexpr double kMinimum = 1.4;
// The smallest spread between a faded accent's channels (R7).
constexpr int kMinimumSpread = 48;
// The largest spread between a faded gray line's channels (R8).
constexpr int kMostGraySpread = 16;

std::string Hex(const Colour &color) {
  return std::format("#{:02x}{:02x}{:02x}", color.red, color.green, color.blue);
}

// A part, what it is drawn on, and the contrast it must reach (0 for a pair
// that is only recorded).
struct Pair {
  std::string_view name;
  ColourRole part;
  ColourRole backdrop;
  double minimum;
};

constexpr std::array<Pair, 16> kPairs = {{
    {.name = "slider.tick.disabled",
     .part = ColourRole::kSliderTickDisabled,
     .backdrop = ColourRole::kWindowBackground,
     .minimum = kMinimum},
    {.name = "slider.tick.medium.disabled",
     .part = ColourRole::kSliderTickMediumDisabled,
     .backdrop = ColourRole::kWindowBackground,
     .minimum = kMinimum},
    {.name = "slider.tick.faint.disabled",
     .part = ColourRole::kSliderTickFaintDisabled,
     .backdrop = ColourRole::kWindowBackground,
     .minimum = kMinimum},
    {.name = "slider.track.disabled",
     .part = ColourRole::kSliderTrackDisabled,
     .backdrop = ColourRole::kWindowBackground,
     .minimum = kMinimum},
    {.name = "slider.fill.disabled",
     .part = ColourRole::kSliderFillDisabled,
     .backdrop = ColourRole::kWindowBackground,
     .minimum = kMinimum},
    {.name = "switch.track.on.disabled",
     .part = ColourRole::kSwitchTrackOnDisabled,
     .backdrop = ColourRole::kWindowBackground,
     .minimum = kMinimum},
    {.name = "switch.track.disabled",
     .part = ColourRole::kSwitchTrackDisabled,
     .backdrop = ColourRole::kWindowBackground,
     .minimum = kMinimum},
    {.name = "switch.knob.disabled on switch.track.disabled",
     .part = ColourRole::kSwitchKnobDisabled,
     .backdrop = ColourRole::kSwitchTrackDisabled,
     .minimum = kMinimum},
    {.name = "switch.knob.disabled on switch.track.on.disabled",
     .part = ColourRole::kSwitchKnobDisabled,
     .backdrop = ColourRole::kSwitchTrackOnDisabled,
     .minimum = kMinimum},
    {.name = "button.fill.disabled",
     .part = ColourRole::kButtonFillDisabled,
     .backdrop = ColourRole::kWindowBackground,
     .minimum = kMinimum},
    {.name = "button.destructive.fill.disabled",
     .part = ColourRole::kButtonDestructiveFillDisabled,
     .backdrop = ColourRole::kWindowBackground,
     .minimum = kMinimum},
    {.name = "field.border",
     .part = ColourRole::kFieldBorder,
     .backdrop = ColourRole::kWindowBackground,
     .minimum = kMinimum},
    {.name = "choice.border.disabled",
     .part = ColourRole::kChoiceBorderDisabled,
     .backdrop = ColourRole::kWindowBackground,
     .minimum = kMinimum},
    {.name = "switch.track",
     .part = ColourRole::kSwitchTrack,
     .backdrop = ColourRole::kWindowBackground,
     .minimum = 0},
    {.name = "switch.track.on",
     .part = ColourRole::kSwitchTrackOn,
     .backdrop = ColourRole::kWindowBackground,
     .minimum = 0},
    {.name = "switch.knob on switch.track",
     .part = ColourRole::kSwitchKnob,
     .backdrop = ColourRole::kSwitchTrack,
     .minimum = 0},
}};

// What a failure or the run's record says of one pair.
std::string Describe(std::string_view name, std::string_view variant,
                     const Colour &part, const Colour &backdrop) {
  return std::format("{} ({}): {} on {} = {:.2f} : 1", name, variant, Hex(part),
                     Hex(backdrop), ContrastOf(part, backdrop));
}

// A variant of the shipped theme, resolved, with its tokens.
struct Shipped {
  std::string_view name;
  ResolvedTheme resolved;
  const std::map<std::string, Colour> *tokens;
};

std::vector<Shipped> BothVariants(const Theme &theme) {
  return {
      {.name = "light",
       .resolved = Resolve(theme, Variant::kLight),
       .tokens = &theme.light},
      {.name = "dark",
       .resolved = Resolve(theme, Variant::kDark),
       .tokens = &theme.dark},
  };
}

// R9 and R10 (and R7 and R8's floor): every pair reaches its minimum. Q1: each
// pair is printed, as the run records it.
void TestEveryDisabledShapeReachesTheMinimumInBothVariants() {
  const Theme theme = solibre::display::testing::ShippedTheme();
  for (const Shipped &shipped : BothVariants(theme)) {
    for (const Pair &pair : kPairs) {
      const Colour part = shipped.resolved.At(pair.part);
      const Colour backdrop = shipped.resolved.At(pair.backdrop);
      const std::string line =
          Describe(pair.name, shipped.name, part, backdrop);
      std::puts(line.c_str());
      Expect(ContrastOf(part, backdrop) >= pair.minimum, line);
    }
  }
}

// R7: the on track is a faded accent, a color and not a gray.
void TestTheDisabledOnTrackIsAFadedAccent() {
  const Theme theme = solibre::display::testing::ShippedTheme();
  for (const Shipped &shipped : BothVariants(theme)) {
    const Colour track =
        shipped.resolved.At(ColourRole::kSwitchTrackOnDisabled);
    const Colour backdrop = shipped.resolved.At(ColourRole::kWindowBackground);
    const Colour accent = shipped.resolved.At(ColourRole::kSwitchTrackOn);
    const auto found = shipped.tokens->find("accent-disabled");
    Expect(found != shipped.tokens->end() && found->second == track,
           "switch.track.on.disabled names accent-disabled: " +
               std::string(shipped.name));
    Expect(track.alpha == solibre::display::kOpaque,
           "accent-disabled is opaque: " + std::string(shipped.name));
    Expect(ContrastOf(track, backdrop) < ContrastOf(accent, backdrop),
           Describe("accent-disabled fainter than accent", shipped.name, track,
                    backdrop));
    const int most = std::max({track.red, track.green, track.blue});
    const int least = std::min({track.red, track.green, track.blue});
    Expect(most - least >= kMinimumSpread,
           Describe("accent-disabled channel spread", shipped.name, track,
                    backdrop));
    // A mix of accent and the window: each channel lies between theirs.
    const auto between = [](int value, int one, int other) {
      return value >= std::min(one, other) && value <= std::max(one, other);
    };
    Expect(between(track.red, accent.red, backdrop.red) &&
               between(track.green, accent.green, backdrop.green) &&
               between(track.blue, accent.blue, backdrop.blue),
           Describe("accent-disabled between accent and the window",
                    shipped.name, track, backdrop));
  }
}

// R8: the off track is a faded line color, fainter than an enabled one.
void TestTheDisabledOffTrackIsAFadedLine() {
  const Theme theme = solibre::display::testing::ShippedTheme();
  for (const Shipped &shipped : BothVariants(theme)) {
    const Colour track = shipped.resolved.At(ColourRole::kSwitchTrackDisabled);
    const Colour backdrop = shipped.resolved.At(ColourRole::kWindowBackground);
    const Colour line = shipped.resolved.At(ColourRole::kSwitchTrack);
    const auto found = shipped.tokens->find("line-disabled");
    Expect(found != shipped.tokens->end() && found->second == track,
           "switch.track.disabled names line-disabled: " +
               std::string(shipped.name));
    Expect(track.alpha == solibre::display::kOpaque,
           "line-disabled is opaque: " + std::string(shipped.name));
    Expect(ContrastOf(track, backdrop) < ContrastOf(line, backdrop),
           Describe("line-disabled fainter than line", shipped.name, track,
                    backdrop));
    const int most = std::max({track.red, track.green, track.blue});
    const int least = std::min({track.red, track.green, track.blue});
    Expect(most - least <= kMostGraySpread,
           Describe("line-disabled is a gray", shipped.name, track, backdrop));
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEveryDisabledShapeReachesTheMinimumInBothVariants();
  TestTheDisabledOnTrackIsAFadedAccent();
  TestTheDisabledOffTrackIsAFadedLine();
  return check_status();
}
