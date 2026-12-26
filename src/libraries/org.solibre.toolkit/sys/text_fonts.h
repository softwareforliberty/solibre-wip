// Makes the text layout's fonts from the worker's theme (file-tracking R44):
// the theme parsed, its font files mapped from the descriptors the worker
// sent, and FreeType, HarfBuzz and the Unicode tables over them, the same
// code the worker lays its drawn text out with. It holds no rule of the loop.
#ifndef SOLIBRE_TOOLKIT_SYS_TEXT_FONTS_H_
#define SOLIBRE_TOOLKIT_SYS_TEXT_FONTS_H_

#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/text_layouts.h"
#include "kit/unique_fd.h"

namespace solibre::toolkit::detail {

class SysTextFonts final : public TextFontsMaker {
 public:
  /// Parses `theme_text`, maps `fonts` and opens each as a face at `scale`;
  /// the problem when the theme is not valid, when a file count differs from
  /// the theme's, or when a font can't be loaded.
  [[nodiscard]] std::expected<std::unique_ptr<TextFonts>, std::string> Make(
      std::string_view theme_text, std::vector<kit::UniqueFd> fonts,
      double scale) override;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_SYS_TEXT_FONTS_H_
