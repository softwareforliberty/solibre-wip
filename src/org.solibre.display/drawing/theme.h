// The theme: tokens read from a KDL file, checked as the spec's Theme file
// says, and resolved into the roles the scene draws with. Pure.
#ifndef SOLIBRE_DISPLAY_DRAWING_THEME_H_
#define SOLIBRE_DISPLAY_DRAWING_THEME_H_

#include <array>
#include <cstddef>
#include <expected>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "colour.h"
#include "glyphs.h"
#include "roles.h"

namespace solibre::display {

enum class Variant { kLight, kDark };

/// A file of a font bundle.
struct FontRef {
  std::string bundle;
  std::string file;
};

/// A font token: its name, its file, size in logical units and weight.
struct FontToken {
  std::string name;
  FontRef ref;
  double size = 0;
  double weight = 0;
};

/// A theme as the file defines it: every token, and the token each role names.
struct Theme {
  std::map<std::string, Colour> light;
  std::map<std::string, Colour> dark;
  std::map<std::string, double> radii;
  std::map<std::string, double> spacings;
  std::map<std::string, FontToken> fonts;
  /// The font tokens' names in the order the file names them, which `fonts`
  /// (sorted by name) loses; `FontFiles` follows it.
  std::vector<std::string> font_order;
  /// The fonts a grapheme that the token's font lacks falls back through, in
  /// order (toolkit-demo R19), each at the token's size and weight.
  std::vector<FontRef> fallbacks;
  std::map<std::string, double> durations;
  /// Role name to token name, for every role of the scene and any other.
  std::map<std::string, std::string> roles;
};

/// A theme's tokens for one variant, in arrays indexed by the role enums, so
/// that it cannot lack a role.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value with a lookup for each kind of role.
struct ResolvedTheme {
  std::array<Colour, kColourRoleNames.size()> colours;
  std::array<double, kRadiusRoleNames.size()> radii{};
  std::array<double, kSpacingRoleNames.size()> spacings{};
  /// In milliseconds.
  std::array<double, kDurationRoleNames.size()> durations{};
  std::array<FontToken, kFontRoleNames.size()> fonts;
  /// Each font role's token's place among the theme's sorted token names.
  std::array<FontId, kFontRoleNames.size()> font_ids{};

  [[nodiscard]] const Colour &At(ColourRole role) const {
    return colours.at(IndexOf(role));
  }
  [[nodiscard]] double At(RadiusRole role) const {
    return radii.at(IndexOf(role));
  }
  [[nodiscard]] double At(SpacingRole role) const {
    return spacings.at(IndexOf(role));
  }
  [[nodiscard]] double At(DurationRole role) const {
    return durations.at(IndexOf(role));
  }
  [[nodiscard]] const FontToken &At(FontRole role) const {
    return fonts.at(IndexOf(role));
  }
  /// The id a `TextShaper` knows the role's font by.
  [[nodiscard]] FontId IdOf(FontRole role) const {
    return font_ids.at(IndexOf(role));
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What the theme file got wrong: the parser's `<line>:<column>: <problem>`,
/// or `<where>: <problem>` of the spec's table.
struct ThemeError {
  std::string text;
};

/// Parses the file's text and checks it, in the order the spec gives, giving
/// the first problem.
[[nodiscard]] std::expected<Theme, ThemeError> LoadTheme(std::string_view text);

/// The largest theme file, in bytes: a larger text is refused before it is
/// parsed (R59).
inline constexpr std::size_t kMaxThemeBytes = std::size_t{64} * 1024;

/// The most distinct font files a theme's font tokens may name (R59).
inline constexpr std::size_t kMaxFontFiles = 8;

/// The theme's tokens for `variant`. `theme` must come from `LoadTheme`.
[[nodiscard]] ResolvedTheme Resolve(const Theme &theme, Variant variant);

/// The distinct files the theme's font tokens name, in the order the tokens
/// first name them in the file, then its fallbacks' that no token names: the
/// one order the core sends the `font`s in
/// and the worker pairs them by (R28). At most `kMaxFontFiles` for a theme
/// `LoadTheme` gave.
[[nodiscard]] std::vector<FontRef> FontFiles(const Theme &theme);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DRAWING_THEME_H_
