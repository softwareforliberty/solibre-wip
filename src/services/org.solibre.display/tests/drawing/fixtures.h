// What the scene and session tests share: a theme with a different colour for
// each role, and a text shaper that gives each byte a fixed-size glyph.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_DRAWING_FIXTURES_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_DRAWING_FIXTURES_H_

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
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
/// The menu fonts' tokens sort after the others by name, so the ids of the
/// scene's three stay 0 to 2 (a font's id is its place among the tokens by
/// name). Padding is 24 and the gap 8 and the scroll bar 12; the radii are 12,
/// 6 and 8; the durations are 120, 160, 200 and 1,200.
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
         "spacing \"pad\" 24\nspacing \"gap\" 8\nspacing \"bar\" 12\n"
         "role \"card.padding\" \"pad\"\nrole \"card.gap\" \"gap\"\n"
         "role \"scroll.bar.width\" \"bar\"\n"
         "duration \"quick\" 120\nduration \"scroll\" 160\n"
         "duration \"fade\" 200\nduration \"progress\" 1200\n"
         "role \"motion.state\" \"quick\"\nrole \"motion.scroll\" \"scroll\"\n"
         "role \"motion.fade\" \"fade\"\n"
         "role \"motion.progress\" \"progress\"\n"
         "font \"title\" bundle=\"org.example.fonts\" file=\"t.ttf\" size=24 "
         "weight=700\n"
         "font \"body\" bundle=\"org.example.fonts\" file=\"b.ttf\" size=14 "
         "weight=400\n"
         "font \"window-title\" bundle=\"org.example.fonts\" file=\"w.ttf\" "
         "size=12 weight=600\n"
         "role \"font.title\" \"title\"\nrole \"font.body\" \"body\"\n"
         "role \"font.window.title\" \"window-title\"\n"
         "font \"x-menu\" bundle=\"org.example.fonts\" file=\"b.ttf\" size=13 "
         "weight=400\n"
         "font \"x-menu-bold\" bundle=\"org.example.fonts\" file=\"b.ttf\" "
         "size=13 weight=700\n"
         "role \"font.menu\" \"x-menu\"\n"
         "role \"font.menu.app\" \"x-menu-bold\"\n"
         "font \"x-mono\" bundle=\"org.example.fonts\" file=\"b.ttf\" size=14 "
         "weight=400\n"
         "role \"font.mono\" \"x-mono\"\n"
         "font \"x-heading\" bundle=\"org.example.fonts\" file=\"b.ttf\" "
         "size=18 weight=600\n"
         "role \"font.heading\" \"x-heading\"\n";
}

/// The text of `SampleThemeText` loaded; its load is a test of its own.
inline Theme SampleTheme() {
  const auto theme = LoadTheme(SampleThemeText());
  return theme.value_or(Theme{});
}

/// The shipped theme's text, read from the source tree, which a test runs in.
inline std::string ShippedThemeText() {
  std::ifstream file("src/services/org.solibre.display/themes/solibre.kdl");
  return {std::istreambuf_iterator<char>(file),
          std::istreambuf_iterator<char>()};
}

/// The shipped theme.
inline Theme ShippedTheme() {
  return LoadTheme(ShippedThemeText()).value_or(Theme{});
}

/// The relative luminance of a color, as WCAG 2 defines it.
inline double Luminance(const Colour &colour) {
  const auto linear = [](std::uint8_t channel) {
    const double value = channel / 255.0;
    return value <= 0.03928 ? value / 12.92
                            : std::pow((value + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * linear(colour.red) + 0.7152 * linear(colour.green) +
         0.0722 * linear(colour.blue);
}

/// The contrast ratio of two colors, as WCAG 2 defines it.
inline double ContrastOf(const Colour &a, const Colour &b) {
  const double lighter = std::max(Luminance(a), Luminance(b));
  const double darker = std::min(Luminance(a), Luminance(b));
  return (lighter + 0.05) / (darker + 0.05);
}

/// The colour token `SampleTheme` names for index i, `c` and the index.
inline std::string ColourToken(int index) {
  return "c" + std::to_string(index);
}

/// What that token is in the light variant.
inline Colour LightToken(int index) {
  return {.red = static_cast<std::uint8_t>(10 + index),
          .green = static_cast<std::uint8_t>(20 + index),
          .blue = static_cast<std::uint8_t>(30 + index),
          .alpha = 255};
}

/// The colour `SampleTheme` gives a colour role in a variant.
inline Colour SampleColour(ColourRole role, Variant variant) {
  const auto i = static_cast<std::uint8_t>(IndexOf(role));
  const auto base =
      static_cast<std::uint8_t>(variant == Variant::kLight ? 10 : 110);
  return {.red = static_cast<std::uint8_t>(base + i),
          .green = static_cast<std::uint8_t>(base + 10 + i),
          .blue = static_cast<std::uint8_t>(base + 20 + i),
          .alpha = 255};
}

/// The ids `SampleTheme`'s font tokens have: their places among the tokens'
/// sorted names.
inline constexpr FontId kSampleBodyId = 0;
inline constexpr FontId kSampleTitleId = 1;
/// How many font tokens the sample theme has.
inline constexpr FontId kSampleFonts = 3;

/// Whether the byte at `at` of UTF-8 starts a code point.
inline bool StartsCodePoint(std::string_view text, std::size_t at) {
  return (static_cast<unsigned char>(text[at]) & 0xC0U) != 0x80U;
}

/// The code point that starts at `at` of well-formed UTF-8.
inline char32_t DecodeCodePoint(std::string_view text, std::size_t at) {
  const auto lead = static_cast<unsigned char>(text[at]);
  std::size_t length = 1;
  if (lead >= 0xF0) {
    length = 4;
  } else if (lead >= 0xE0) {
    length = 3;
  } else if (lead >= 0xC0) {
    length = 2;
  }
  char32_t value = length == 1 ? lead : lead & (0xFFU >> (length + 1));
  for (std::size_t i = 1; i < length && at + i < text.size(); ++i) {
    value = (value << 6U) | (static_cast<unsigned char>(text[at + i]) & 0x3FU);
  }
  return value;
}

/// A shaper that gives each byte of a text a glyph of 8 by 10 pixels with a
/// 10 pixel pen advance, all times the scale. The sample title font's
/// ascender is 16 and its descender -4; any other font's are 12 and -4.
///
/// For runs (`ShapeRun`) it gives one glyph for each code point, the glyph's
/// cluster its first byte, with the same advance and mask; right to left the
/// glyphs come in reverse. Every face covers every code point unless a test
/// says which it covers, and a test may set the number of fallbacks and a
/// kerning pair, which shortens the advance of the first of two code points
/// that follow each other in a run.
class FakeShaper : public TextShaper {
 public:
  explicit FakeShaper(double scale = 1) : scale_(scale) {}

  GlyphRun Shape(FontId font, std::string_view text) override {
    calls_.emplace_back(font, std::string(text));
    GlyphRun run;
    run.ascender = (font == kSampleTitleId ? 16 : 12) * scale_;
    run.descender = -4 * scale_;
    const std::shared_ptr<const GlyphMask> mask = Mask();
    for (std::size_t i = 0; i < text.size(); ++i) {
      run.glyphs.push_back(
          {.mask = mask, .x = 10.0 * scale_ * static_cast<double>(i), .y = 0});
    }
    run.advance = 10.0 * scale_ * static_cast<double>(text.size());
    return run;
  }

  /// A call of `ShapeRun`.
  struct RunCall {
    FaceRef face;
    std::string text;
    Direction direction = Direction::kLeftToRight;
    Script script = 0;
  };

  [[nodiscard]] std::size_t FallbackCount() const override {
    return fallbacks_;
  }
  void SetFallbackCount(std::size_t count) { fallbacks_ = count; }

  bool Covers(FaceRef face, char32_t code_point) override {
    const auto found = covers_.find(Slot(face));
    return found == covers_.end() || found->second(code_point);
  }
  /// The face (a token's own font, or its fallback of that place) covers the
  /// code points `covers` says it does.
  void SetCovers(std::optional<std::size_t> fallback,
                 std::function<bool(char32_t)> covers) {
    covers_[fallback ? *fallback + 1 : 0] = std::move(covers);
  }

  FontMetrics Metrics(FontId font) override {
    return {.ascender = (font == kSampleTitleId ? 16 : 12) * scale_,
            .descender = -4 * scale_};
  }

  /// `adjust` added to the advance of `first` when `second` follows it in a
  /// run.
  void SetKerning(char32_t first, char32_t second, double adjust) {
    kerning_[{first, second}] = adjust;
  }

  ShapedRun ShapeRun(FaceRef face, std::string_view text, Direction direction,
                     Script script) override {
    run_calls_.push_back({.face = face,
                          .text = std::string(text),
                          .direction = direction,
                          .script = script});
    ShapedRun run;
    if (face.token >= kSampleFonts ||
        (face.fallback && *face.fallback >= fallbacks_)) {
      return run;
    }
    std::vector<std::size_t> starts;
    for (std::size_t i = 0; i < text.size(); ++i) {
      if (StartsCodePoint(text, i)) {
        starts.push_back(i);
      }
    }
    for (std::size_t i = 0; i < starts.size(); ++i) {
      const char32_t here = DecodeCodePoint(text, starts.at(i));
      std::optional<char32_t> next;
      if (i + 1 < starts.size()) {
        next = DecodeCodePoint(text, starts.at(i + 1));
      }
      double advance = 10.0;
      if (next) {
        const auto pair = kerning_.find({here, *next});
        advance += pair == kerning_.end() ? 0 : pair->second;
      }
      run.glyphs.push_back({.mask = Mask(),
                            .x_offset = 0,
                            .y_offset = 0,
                            .advance = advance * scale_,
                            .cluster = starts.at(i)});
      run.advance += advance * scale_;
    }
    if (direction == Direction::kRightToLeft) {
      std::ranges::reverse(run.glyphs);
    }
    return run;
  }

  /// Every call of `ShapeRun`, in order.
  [[nodiscard]] const std::vector<RunCall> &RunCalls() const {
    return run_calls_;
  }

  /// Every call of `Shape`, in order.
  [[nodiscard]] const std::vector<std::pair<FontId, std::string>> &Calls()
      const {
    return calls_;
  }
  void ForgetCalls() {
    calls_.clear();
    run_calls_.clear();
  }

 private:
  using SlotId = std::size_t;
  static SlotId Slot(const FaceRef &face) {
    return face.fallback ? *face.fallback + 1 : 0;
  }

  std::shared_ptr<const GlyphMask> Mask() {
    if (mask_ == nullptr) {
      auto mask = std::make_shared<GlyphMask>();
      mask->width = 8;
      mask->height = 10;
      mask->bearing_x = 1;
      mask->bearing_y = 10;
      mask->coverage.assign(80, 255);
      mask_ = std::move(mask);
    }
    return mask_;
  }

  double scale_;
  std::shared_ptr<const GlyphMask> mask_;
  std::vector<std::pair<FontId, std::string>> calls_;
  std::vector<RunCall> run_calls_;
  std::size_t fallbacks_ = 0;
  std::map<SlotId, std::function<bool(char32_t)>> covers_;
  std::map<std::pair<char32_t, char32_t>, double> kerning_;
};

}  // namespace solibre::display::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_DRAWING_FIXTURES_H_
