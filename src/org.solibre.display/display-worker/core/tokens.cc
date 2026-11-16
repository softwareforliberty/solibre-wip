#include "tokens.h"

#include <cstddef>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "drawing/colour.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"

namespace solibre::display {
namespace {

constexpr double kMaxRadius = 1000;
constexpr double kTen = 10;
constexpr std::string_view kBodyFont = "font.body";

// The value of the token a role names in `tokens`, when the role is one of the
// theme's and its token is of this kind.
template <typename Value>
const Value *ByRole(const Theme &theme,
                    const std::map<std::string, Value> &tokens,
                    std::string_view role) {
  const auto named = theme.roles.find(std::string(role));
  if (named == theme.roles.end()) {
    return nullptr;
  }
  const auto found = tokens.find(named->second);
  return found == tokens.end() ? nullptr : &found->second;
}

// The value of the token of that name in `tokens`.
template <typename Value>
const Value *ByName(const std::map<std::string, Value> &tokens,
                    std::string_view name) {
  const auto found = tokens.find(std::string(name));
  return found == tokens.end() ? nullptr : &found->second;
}

// A decimal, digits with at most a fractional part after a point, from 0 to
// 1000; nothing for any other text.
std::optional<double> ParseRadius(std::string_view text) {
  double whole = 0;
  double fraction = 0;
  double place = 1;
  bool seen_point = false;
  std::size_t digits = 0;
  for (const char c : text) {
    if (c == '.' && !seen_point && digits > 0) {
      seen_point = true;
      digits = 0;
    } else if (c >= '0' && c <= '9') {
      ++digits;
      if (seen_point) {
        place /= kTen;
        fraction += (c - '0') * place;
      } else {
        whole = (whole * kTen) + (c - '0');
      }
      if (whole > kMaxRadius) {
        return std::nullopt;
      }
    } else {
      return std::nullopt;
    }
  }
  const double value = whole + fraction;
  if (digits == 0 || value > kMaxRadius) {
    return std::nullopt;
  }
  return value;
}

// The id of the font token, its place among the theme's sorted names.
FontId IdOf(const Theme &theme, const FontToken &token) {
  return static_cast<FontId>(
      std::distance(theme.fonts.begin(), theme.fonts.find(token.name)));
}

}  // namespace

Colour ResolveColour(const Theme &theme, Variant variant,
                     std::string_view value) {
  const auto &colours = variant == Variant::kLight ? theme.light : theme.dark;
  if (const Colour *colour = ByRole(theme, colours, value)) {
    return *colour;
  }
  if (const Colour *colour = ByName(colours, value)) {
    return *colour;
  }
  return ParseColour(value).value_or(Colour{0, 0, 0, 0});
}

double ResolveRadius(const Theme &theme, std::string_view value) {
  if (const double *radius = ByRole(theme, theme.radii, value)) {
    return *radius;
  }
  if (const double *radius = ByName(theme.radii, value)) {
    return *radius;
  }
  return ParseRadius(value).value_or(0);
}

FontId ResolveFont(const Theme &theme, std::string_view value) {
  if (const FontToken *font = ByRole(theme, theme.fonts, value)) {
    return IdOf(theme, *font);
  }
  if (const FontToken *font = ByName(theme.fonts, value)) {
    return IdOf(theme, *font);
  }
  const FontToken *body = ByRole(theme, theme.fonts, kBodyFont);
  return body == nullptr ? 0 : IdOf(theme, *body);
}

}  // namespace solibre::display
