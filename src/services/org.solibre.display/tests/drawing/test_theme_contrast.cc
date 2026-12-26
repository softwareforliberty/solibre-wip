// Covers: toolkit-polish-2 R7, R8, R9, R10, R12, Q1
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

constexpr std::array<Pair, 11> kPairs = {{
    {"switch.track.on.disabled", ColourRole::kSwitchTrackOnDisabled,
     ColourRole::kWindowBackground, kMinimum},
    {"switch.track.disabled", ColourRole::kSwitchTrackDisabled,
     ColourRole::kWindowBackground, kMinimum},
    {"switch.knob.disabled on switch.track.disabled",
     ColourRole::kSwitchKnobDisabled, ColourRole::kSwitchTrackDisabled,
     kMinimum},
    {"switch.knob.disabled on switch.track.on.disabled",
     ColourRole::kSwitchKnobDisabled, ColourRole::kSwitchTrackOnDisabled,
     kMinimum},
    {"button.fill.disabled", ColourRole::kButtonFillDisabled,
     ColourRole::kWindowBackground, kMinimum},
    {"button.destructive.fill.disabled",
     ColourRole::kButtonDestructiveFillDisabled, ColourRole::kWindowBackground,
     kMinimum},
    {"field.border", ColourRole::kFieldBorder, ColourRole::kWindowBackground,
     kMinimum},
    {"choice.border.disabled", ColourRole::kChoiceBorderDisabled,
     ColourRole::kWindowBackground, kMinimum},
    {"switch.track", ColourRole::kSwitchTrack, ColourRole::kWindowBackground,
     0},
    {"switch.track.on", ColourRole::kSwitchTrackOn,
     ColourRole::kWindowBackground, 0},
    {"switch.knob on switch.track", ColourRole::kSwitchKnob,
     ColourRole::kSwitchTrack, 0},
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
      {"light", Resolve(theme, Variant::kLight), &theme.light},
      {"dark", Resolve(theme, Variant::kDark), &theme.dark},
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
