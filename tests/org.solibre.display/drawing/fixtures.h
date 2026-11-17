// What the scene and session tests share: a theme with a different colour for
// each role, and a text shaper that gives each byte a fixed-size glyph.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_DRAWING_FIXTURES_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_DRAWING_FIXTURES_H_

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "drawing/glyphs.h"
#include "drawing/roles.h"
#include "drawing/theme.h"

// The sample's numbers are arbitrary, and each is used once.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::display::testing {

/// A theme text whose colour roles each have a colour of their own, in each
/// variant: the role of index i is light {10 + i, 20 + i, 30 + i} and dark
/// {110 + i, 120 + i, 130 + i}.
/// Padding is 24 and the gap 8; the radii are 12, 6 and 8.
inline std::string SampleThemeText() {
  std::string light = "variant \"light\" {\n";
  std::string dark = "variant \"dark\" {\n";
  std::string roles;
  for (std::size_t i = 0; i < kColourRoleNames.size(); ++i) {
    const auto hex = [](std::size_t base, std::size_t i) {
      constexpr std::string_view kDigits = "0123456789abcdef";
      const std::size_t value = base + i;
      return std::string{kDigits.at(value / 16), kDigits.at(value % 16)};
    };
    const std::string name = "c" + std::to_string(i);
    light += "  color \"" + name + "\" \"#" + hex(10, i) + hex(20, i) +
             hex(30, i) + "\"\n";
    dark += "  color \"" + name + "\" \"#" + hex(110, i) + hex(120, i) +
            hex(130, i) + "\"\n";
    roles += "role \"" + std::string(kColourRoleNames.at(i)) + "\" \"" + name +
             "\"\n";
  }
  return light + "}\n" + dark + "}\n" + roles +
         "radius \"big\" 12\nradius \"mid\" 6\nradius \"small\" 8\n"
         "role \"card.radius\" \"big\"\nrole \"field.radius\" \"mid\"\n"
         "role \"button.radius\" \"small\"\n"
         "spacing \"pad\" 24\nspacing \"gap\" 8\n"
         "role \"card.padding\" \"pad\"\nrole \"card.gap\" \"gap\"\n"
         "font \"title\" bundle=\"org.example.fonts\" file=\"t.ttf\" size=24 "
         "weight=700\n"
         "font \"body\" bundle=\"org.example.fonts\" file=\"b.ttf\" size=14 "
         "weight=400\n"
         "font \"window-title\" bundle=\"org.example.fonts\" file=\"w.ttf\" "
         "size=12 weight=600\n"
         "role \"font.title\" \"title\"\nrole \"font.body\" \"body\"\n"
         "role \"font.window.title\" \"window-title\"\n";
}

/// The text of `SampleThemeText` loaded; its load is a test of its own.
inline Theme SampleTheme() {
  auto theme = LoadTheme(SampleThemeText());
  return theme.value_or(Theme{});
}

/// The shipped theme's text, read from the source tree, which a test runs in.
inline std::string ShippedThemeText() {
  std::ifstream file("src/org.solibre.display/themes/solibre.kdl");
  return {std::istreambuf_iterator<char>(file),
          std::istreambuf_iterator<char>()};
}

/// The shipped theme.
inline Theme ShippedTheme() {
  return LoadTheme(ShippedThemeText()).value_or(Theme{});
}

/// The colour token `SampleTheme` names for index i, `c` and the index.
inline std::string ColourToken(int index) {
  return "c" + std::to_string(index);
}

/// What that token is in the light variant.
inline Colour LightToken(int index) {
  return {static_cast<std::uint8_t>(10 + index),
          static_cast<std::uint8_t>(20 + index),
          static_cast<std::uint8_t>(30 + index), 255};
}

/// The colour `SampleTheme` gives a colour role in a variant.
inline Colour SampleColour(ColourRole role, Variant variant) {
  const auto i = static_cast<std::uint8_t>(IndexOf(role));
  const auto base =
      static_cast<std::uint8_t>(variant == Variant::kLight ? 10 : 110);
  return {static_cast<std::uint8_t>(base + i),
          static_cast<std::uint8_t>(base + 10 + i),
          static_cast<std::uint8_t>(base + 20 + i), 255};
}

/// The ids `SampleTheme`'s font tokens have: their places among the tokens'
/// sorted names.
inline constexpr FontId kSampleBodyId = 0;
inline constexpr FontId kSampleTitleId = 1;

/// A shaper that gives each byte of a text a glyph of 8 by 10 pixels with a
/// 10 pixel pen advance, all times the scale. The sample title font's
/// ascender is 16 and its descender -4; any other font's are 12 and -4.
class FakeShaper : public TextShaper {
 public:
  explicit FakeShaper(double scale = 1) : scale_(scale) {}

  GlyphRun Shape(FontId font, std::string_view text) override {
    calls_.emplace_back(font, std::string(text));
    GlyphRun run;
    run.ascender = (font == kSampleTitleId ? 16 : 12) * scale_;
    run.descender = -4 * scale_;
    if (mask_ == nullptr) {
      auto mask = std::make_shared<GlyphMask>();
      mask->width = 8;
      mask->height = 10;
      mask->bearing_x = 1;
      mask->bearing_y = 10;
      mask->coverage.assign(80, 255);
      mask_ = std::move(mask);
    }
    for (std::size_t i = 0; i < text.size(); ++i) {
      run.glyphs.push_back({mask_, 10.0 * scale_ * static_cast<double>(i), 0});
    }
    run.advance = 10.0 * scale_ * static_cast<double>(text.size());
    return run;
  }

  /// Every call of `Shape`, in order.
  [[nodiscard]] const std::vector<std::pair<FontId, std::string>> &Calls()
      const {
    return calls_;
  }
  void ForgetCalls() { calls_.clear(); }

 private:
  double scale_;
  std::shared_ptr<const GlyphMask> mask_;
  std::vector<std::pair<FontId, std::string>> calls_;
};

}  // namespace solibre::display::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_DRAWING_FIXTURES_H_
