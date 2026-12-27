#include "theme_fonts.h"

#include <iterator>
#include <string>
#include <string_view>

#include "drawing/glyphs.h"
#include "drawing/theme.h"

namespace solibre::display {
namespace {

constexpr std::string_view kBodyFont = "font.body";

// The id of the font token, its place among the theme's sorted names.
FontId IdOf(const Theme &theme, const FontToken &token) {
  return static_cast<FontId>(
      std::distance(theme.fonts.begin(), theme.fonts.find(token.name)));
}

// The font token a role names, when the role is one of the theme's and its
// token is a font.
const FontToken *FontByRole(const Theme &theme, std::string_view role) {
  const auto named = theme.roles.find(std::string(role));
  if (named == theme.roles.end()) {
    return nullptr;
  }
  const auto found = theme.fonts.find(named->second);
  return found == theme.fonts.end() ? nullptr : &found->second;
}

}  // namespace

FontId ResolveFont(const Theme &theme, std::string_view value) {
  if (const FontToken *font = FontByRole(theme, value)) {
    return IdOf(theme, *font);
  }
  const auto token = theme.fonts.find(std::string(value));
  if (token != theme.fonts.end()) {
    return IdOf(theme, token->second);
  }
  const FontToken *body = FontByRole(theme, kBodyFont);
  return body == nullptr ? 0 : IdOf(theme, *body);
}

}  // namespace solibre::display
