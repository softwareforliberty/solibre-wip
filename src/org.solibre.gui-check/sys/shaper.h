// FreeType and HarfBuzz behind core values (R30).
#ifndef SOLIBRE_GUI_CHECK_SYS_SHAPER_H_
#define SOLIBRE_GUI_CHECK_SYS_SHAPER_H_

#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/values.h"

namespace solibre::gui_check {

/// Face 0 of a font file, loaded with FreeType at 16 pixels per em, and the
/// HarfBuzz font made from it.
class Face {
 public:
  /// Fails with `<path>: <FreeType's error string>`.
  [[nodiscard]] static std::expected<std::unique_ptr<Face>, std::string> Load(
      const std::string &path);

 private:
  // Only Load can make one: the key is private, so `std::make_unique` can
  // pass it on but no other code can name it.
  struct Passkey {
    explicit Passkey() = default;
  };

 public:
  explicit Face(Passkey /*key*/);

  Face(const Face &) = delete;
  Face &operator=(const Face &) = delete;
  Face(Face &&) = delete;
  Face &operator=(Face &&) = delete;
  ~Face();

  /// Shapes `text` (UTF-8; an invalid byte is HarfBuzz's replacement
  /// character) with the direction, script and language HarfBuzz guesses,
  /// unhinted. Positions are in 1/64 pixel.
  [[nodiscard]] std::vector<Glyph> Shape(std::string_view text) const;

  /// Renders `character` (`FT_RENDER_MODE_NORMAL`) and reports whether the
  /// bitmap has a non-zero pixel; false when the glyph can't be rendered.
  [[nodiscard]] bool RenderHasInk(char32_t character) const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_SYS_SHAPER_H_
