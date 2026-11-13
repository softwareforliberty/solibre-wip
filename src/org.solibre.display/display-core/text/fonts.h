// The text layer: the two fonts of a theme, loaded with FreeType, and the
// shaper that turns a line of text into a run of glyph masks with HarfBuzz.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_TEXT_FONTS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_TEXT_FONTS_H_

#include <array>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "core/glyphs.h"
#include "core/roles.h"
#include "core/theme.h"

namespace solibre::display {

/// Where a font file of a theme is: the path of a `FontRef`.
using FontLocator = std::function<std::string(const FontRef &)>;

/// Why a font could not be loaded.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the caller prints.
struct FontError {
  /// The theme's font token, not its role.
  std::string token;
  std::string path;
  /// FreeType's own text for the error.
  std::string reason;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A face for each font role, at its token's size times the scale: unhinted,
/// anti-aliased, and on a variable font at the token's weight (R19). It keeps
/// one mask for each glyph of each face that it has made, so what it keeps is
/// bounded by the two faces' glyph counts.
class Fonts final : public TextShaper {
 public:
  /// Loads the face of each token, indexed by `FontRole`, from the path
  /// that `locator` gives its `FontRef`. The first failure is given.
  [[nodiscard]] static std::expected<Fonts, FontError> Load(
      const std::array<FontToken, kFontRoleNames.size()> &fonts, double scale,
      const FontLocator &locator);

  Fonts(const Fonts &) = delete;
  Fonts &operator=(const Fonts &) = delete;
  Fonts(Fonts &&other) noexcept;
  Fonts &operator=(Fonts &&other) noexcept;
  ~Fonts() override;

  /// Shapes `text` as one line, left to right.
  [[nodiscard]] GlyphRun Shape(FontRole role, std::string_view text) override;

 private:
  struct Impl;
  explicit Fonts(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_TEXT_FONTS_H_
