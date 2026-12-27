// A fake maker of the text layout's fonts, for the tests of the core: the
// shaper shapes nothing and the Unicode analysis finds nothing, and the maker
// records what it was given.
#ifndef SOLIBRE_TOOLKIT_TESTS_SILENT_FONTS_H_
#define SOLIBRE_TOOLKIT_TESTS_SILENT_FONTS_H_

#include <cstddef>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/text_layouts.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "kit/unique_fd.h"
#include "scene/unicode.h"

namespace solibre::toolkit::testing {

// The fakes' members answer with nothing, so they could all be static.
// NOLINTBEGIN(readability-convert-member-functions-to-static,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

/// A shaper that shapes nothing.
class SilentShaper final : public display::TextShaper {
 public:
  display::GlyphRun Shape(display::FontId /*font*/,
                          std::string_view /*text*/) override {
    return {};
  }
  [[nodiscard]] std::size_t FallbackCount() const override { return 0; }
  bool Covers(display::FaceRef /*face*/, char32_t /*code_point*/) override {
    return false;
  }
  display::FontMetrics Metrics(display::FontId /*font*/) override { return {}; }
  display::ShapedRun ShapeRun(display::FaceRef /*face*/,
                              std::string_view /*text*/,
                              display::Direction /*direction*/,
                              display::Script /*script*/) override {
    return {};
  }
};

/// Analysis that finds nothing.
class BlindUnicode final : public display::UnicodeText {
 public:
  std::vector<display::LineBreak> LineBreaks(
      std::string_view /*text*/) override {
    return {};
  }
  std::vector<bool> Graphemes(std::string_view /*text*/) override { return {}; }
  std::vector<display::Segment> Words(std::string_view /*text*/) override {
    return {};
  }
  display::BidiParagraph Bidi(std::string_view /*paragraph*/,
                              display::BaseDirection /*direction*/) override {
    return {};
  }
  std::vector<display::VisualRun> Reorder(
      const display::BidiParagraph & /*paragraph*/, std::size_t /*begin*/,
      std::size_t /*end*/) override {
    return {};
  }
  std::vector<display::ScriptTag> Scripts(std::string_view /*text*/) override {
    return {};
  }
};

class SilentFonts final : public detail::TextFonts {
 public:
  explicit SilentFonts(display::Theme theme) : theme_(std::move(theme)) {}
  display::TextShaper &Shaper() override { return shaper_; }
  display::UnicodeText &Unicode() override { return unicode_; }
  [[nodiscard]] const display::Theme &Theme() const override { return theme_; }

 private:
  display::Theme theme_;
  SilentShaper shaper_;
  BlindUnicode unicode_;
};

/// A maker of `SilentFonts` that records what it was given, and fails with
/// `problem` when that is set.
class RecordingMaker final : public detail::TextFontsMaker {
 public:
  std::expected<std::unique_ptr<detail::TextFonts>, std::string> Make(
      std::string_view theme_text, std::vector<kit::UniqueFd> fonts,
      double at_scale) override {
    ++made;
    text = std::string(theme_text);
    font_count = fonts.size();
    scale = at_scale;
    if (!problem.empty()) {
      return std::unexpected(problem);
    }
    return std::make_unique<SilentFonts>(theme);
  }

  int made = 0;
  /// The theme the fonts it makes hold.
  display::Theme theme;
  std::string text;
  std::size_t font_count = 0;
  double scale = 0;
  std::string problem;
};

// NOLINTEND(readability-convert-member-functions-to-static,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

}  // namespace solibre::toolkit::testing

#endif  // SOLIBRE_TOOLKIT_TESTS_SILENT_FONTS_H_
