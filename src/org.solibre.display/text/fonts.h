// The text layer: the fonts of a theme, loaded with FreeType, and the shaper
// that turns a line of text into a run of glyph masks with HarfBuzz.
#ifndef SOLIBRE_DISPLAY_TEXT_FONTS_H_
#define SOLIBRE_DISPLAY_TEXT_FONTS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include "drawing/glyphs.h"
#include "drawing/theme.h"

namespace solibre::display {

/// The bytes of the font files of a theme, by their index in `FontFiles`: the
/// core maps the files it opened, and a worker the descriptors it was sent.
class FontSource {
 public:
  FontSource() = default;
  FontSource(const FontSource &) = delete;
  FontSource &operator=(const FontSource &) = delete;
  FontSource(FontSource &&) = delete;
  FontSource &operator=(FontSource &&) = delete;
  virtual ~FontSource() = default;

  /// The bytes of file `file`, which stay valid for as long as the source
  /// does. A file that could not be read is an empty span.
  [[nodiscard]] virtual std::span<const std::uint8_t> Bytes(
      std::size_t file) = 0;

  /// Where file `file` came from, for the message of a failure.
  [[nodiscard]] virtual std::string Describe(std::size_t file) const = 0;
};

/// Why a font could not be loaded.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the caller prints.
struct FontError {
  /// The first font token of the theme that names the file, not its role.
  std::string token;
  /// What the source says the file is.
  std::string path;
  /// FreeType's own text for the error.
  std::string reason;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A face for each font token of a theme, at its size times the scale:
/// unhinted, anti-aliased, and on a variable font at the token's weight (R19).
/// It keeps one mask for each glyph of each face that it has made, so what it
/// keeps is bounded by the faces' glyph counts. Tokens are named by `FontId`.
class Fonts final : public TextShaper {
 public:
  /// Opens a FreeType memory face for each file of `FontFiles(theme)` up
  /// front, so a font FreeType can't load is met here, before any frame; the
  /// first failure is given. Only the sized faces are made later, from the
  /// files already open. `source` must outlive the result, which reads its
  /// bytes.
  [[nodiscard]] static std::expected<Fonts, FontError> Load(const Theme &theme,
                                                            double scale,
                                                            FontSource &source);

  Fonts(const Fonts &) = delete;
  Fonts &operator=(const Fonts &) = delete;
  Fonts(Fonts &&other) noexcept;
  Fonts &operator=(Fonts &&other) noexcept;
  ~Fonts() override;

  /// Shapes `text` as one line, left to right. An id of no token gives an
  /// empty run.
  [[nodiscard]] GlyphRun Shape(FontId font, std::string_view text) override;

 private:
  struct Impl;
  explicit Fonts(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TEXT_FONTS_H_
