// The text layout the toolkit places the caret by (file-tracking R44): the
// shaper and the Unicode analysis the worker's theme and fonts give, and the
// layouter over them at the scale of the environment, made through a port so
// that `core/` names no FreeType type. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_TEXT_LAYOUTS_H_
#define SOLIBRE_TOOLKIT_CORE_TEXT_LAYOUTS_H_

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "kit/unique_fd.h"
#include "scene/text_layout.h"
#include "scene/unicode.h"

namespace solibre::toolkit::detail {

/// What a layout is made from: a shaper over the theme's fonts and the
/// Unicode analysis, which live as long as this does.
class TextFonts {
 public:
  TextFonts() = default;
  TextFonts(const TextFonts &) = delete;
  TextFonts &operator=(const TextFonts &) = delete;
  TextFonts(TextFonts &&) = delete;
  TextFonts &operator=(TextFonts &&) = delete;
  virtual ~TextFonts() = default;

  [[nodiscard]] virtual display::TextShaper &Shaper() = 0;
  [[nodiscard]] virtual display::UnicodeText &Unicode() = 0;
  /// The theme they were made from, parsed.
  [[nodiscard]] virtual const display::Theme &Theme() const = 0;
};

/// What makes them from the worker's theme: `sys/text_fonts` implements it.
class TextFontsMaker {
 public:
  TextFontsMaker() = default;
  TextFontsMaker(const TextFontsMaker &) = delete;
  TextFontsMaker &operator=(const TextFontsMaker &) = delete;
  TextFontsMaker(TextFontsMaker &&) = delete;
  TextFontsMaker &operator=(TextFontsMaker &&) = delete;
  virtual ~TextFontsMaker() = default;

  /// The fonts of the theme `theme_text`, whose font files are `fonts` in the
  /// order the theme names them, shaped at `scale`; the problem to print when
  /// they can't be made. The descriptors are the maker's to keep.
  [[nodiscard]] virtual std::expected<std::unique_ptr<TextFonts>, std::string>
  Make(std::string_view theme_text, std::vector<kit::UniqueFd> fonts,
       double scale) = 0;
};

/// The layout, once the worker's `text-theme` and every `text-font` after it
/// have come, and again for each new theme.
class TextLayouts {
 public:
  /// A layout over `maker`, which outlives it.
  explicit TextLayouts(TextFontsMaker &maker) : maker_(&maker) {}

  /// The scale of the next theme's layout: `environment`'s, which comes
  /// before it.
  void SetScale(double scale) { scale_ = scale; }
  /// A `text-theme` of `fonts` font files: what was made before goes, and
  /// the layout waits for the files.
  void OnTheme(std::string text, std::uint8_t fonts);
  /// The next `text-font`; the layout is made with the last of them. Nothing
  /// is kept for a font that no theme waits for.
  void OnFont(kit::UniqueFd font);

  /// The scale of the layout.
  [[nodiscard]] double Scale() const { return scale_; }
  /// Whether a layout is made.
  [[nodiscard]] bool Ready() const { return layouter_ != nullptr; }
  /// How many layouts have been made, which tells a holder of paragraphs
  /// laid out that they are of another theme or scale.
  [[nodiscard]] std::uint64_t Generation() const { return generation_; }
  /// Why the last layout couldn't be made; empty if it could.
  [[nodiscard]] const std::string &Problem() const { return problem_; }

  /// The layouter and the Unicode analysis, while `Ready`.
  [[nodiscard]] display::TextLayouter &Layouter() { return *layouter_; }
  [[nodiscard]] display::UnicodeText &Unicode() { return fonts_->Unicode(); }
  /// The parsed theme of the layout, while `Ready`: what a font name in a
  /// field's props resolves against.
  [[nodiscard]] const display::Theme &Theme() const;

 private:
  void Make();

  TextFontsMaker *maker_;
  double scale_ = 1;
  std::string theme_text_;
  std::uint8_t wanted_ = 0;
  bool waiting_ = false;
  std::vector<kit::UniqueFd> pending_;
  std::unique_ptr<TextFonts> fonts_;
  std::unique_ptr<display::TextLayouter> layouter_;
  std::uint64_t generation_ = 0;
  std::string problem_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_TEXT_LAYOUTS_H_
