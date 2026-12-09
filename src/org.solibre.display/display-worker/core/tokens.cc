#include "tokens.h"

#include <array>
#include <cstddef>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "drawing/colour.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "scene/values.h"
#include "scene_tree.h"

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

// A decimal read a character at a time: digits with at most a fractional part
// after a point, from 0 to 1000.
class Decimal {
 public:
  // Takes the next character; false when it cannot continue a decimal that
  // stays within the limit.
  bool Take(char c) {
    if (c == '.' && !seen_point_ && digits_ > 0) {
      seen_point_ = true;
      digits_ = 0;
      return true;
    }
    if (c < '0' || c > '9') {
      return false;
    }
    ++digits_;
    if (seen_point_) {
      place_ /= kTen;
      fraction_ += (c - '0') * place_;
    } else {
      whole_ = (whole_ * kTen) + (c - '0');
    }
    return whole_ <= kMaxRadius;
  }

  // The value, when at least one digit was taken and it is within the limit.
  [[nodiscard]] std::optional<double> Value() const {
    const double value = whole_ + fraction_;
    if (digits_ == 0 || value > kMaxRadius) {
      return std::nullopt;
    }
    return value;
  }

 private:
  double whole_ = 0;
  double fraction_ = 0;
  double place_ = 1;
  bool seen_point_ = false;
  std::size_t digits_ = 0;
};

// A decimal, digits with at most a fractional part after a point, from 0 to
// 1000; nothing for any other text.
std::optional<double> ParseRadius(std::string_view text) {
  Decimal decimal;
  for (const char c : text) {
    if (!decimal.Take(c)) {
      return std::nullopt;
    }
  }
  return decimal.Value();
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

Colour ResolveColour(std::string_view role, ControlStates states,
                     const Theme &theme, Variant variant) {
  const std::array<std::pair<bool, std::string_view>, 4> by_state = {{
      {states.disabled, ".disabled"},
      {states.pressed, ".pressed"},
      {states.hover, ".hover"},
      {states.focus, ".focus"},
  }};
  for (const auto &[holds, suffix] : by_state) {
    const std::string named = std::string(role) + std::string(suffix);
    if (holds && theme.roles.contains(named)) {
      return ResolveColour(theme, variant, named);
    }
  }
  return ResolveColour(theme, variant, role);
}

double ResolveSpacing(const Theme &theme, const scene::Quantity &value) {
  if (!value.IsName()) {
    return value.number;
  }
  if (const double *found = ByRole(theme, theme.spacings, value.name)) {
    return *found;
  }
  const double *token = ByName(theme.spacings, value.name);
  return token == nullptr ? 0 : *token;
}

ResolvedPadding ResolvePadding(const Theme &theme, const Padding &padding) {
  return {ResolveSpacing(theme, padding.left),
          ResolveSpacing(theme, padding.top),
          ResolveSpacing(theme, padding.right),
          ResolveSpacing(theme, padding.bottom)};
}

double ResolveDuration(const Theme &theme, const scene::Quantity &value) {
  if (!value.IsName()) {
    return value.number;
  }
  if (const double *found = ByRole(theme, theme.durations, value.name)) {
    return *found;
  }
  const double *token = ByName(theme.durations, value.name);
  return token == nullptr ? 0 : *token;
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
