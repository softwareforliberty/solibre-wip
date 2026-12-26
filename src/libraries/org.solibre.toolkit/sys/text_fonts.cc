#include "text_fonts.h"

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
#include "text/descriptor_fonts.h"
#include "text/fonts.h"
#include "text/unicode.h"

namespace solibre::toolkit::detail {
namespace {

// The files, the faces over their bytes and the Unicode tables, kept
// together: the faces read the files' bytes, so the files come first.
class Faces final : public TextFonts {
 public:
  Faces(std::unique_ptr<display::DescriptorFonts> files, display::Fonts fonts)
      : files_(std::move(files)), fonts_(std::move(fonts)) {}

  display::TextShaper &Shaper() override { return fonts_; }
  display::UnicodeText &Unicode() override { return unicode_; }

 private:
  std::unique_ptr<display::DescriptorFonts> files_;
  display::Fonts fonts_;
  display::Unicode unicode_;
};

}  // namespace

std::expected<std::unique_ptr<TextFonts>, std::string> SysTextFonts::Make(
    std::string_view theme_text, std::vector<kit::UniqueFd> fonts,
    double scale) {
  const auto theme = display::LoadTheme(theme_text);
  if (!theme) {
    return std::unexpected("theme: " + theme.error().text);
  }
  if (display::FontFiles(*theme).size() != fonts.size()) {
    return std::unexpected("the theme names a different number of fonts");
  }
  auto files = std::make_unique<display::DescriptorFonts>(std::move(fonts));
  auto loaded = display::Fonts::Load(*theme, scale, *files);
  if (!loaded) {
    return std::unexpected("font " + loaded.error().path + ": " +
                           loaded.error().reason);
  }
  return std::make_unique<Faces>(std::move(files), *std::move(loaded));
}

}  // namespace solibre::toolkit::detail
