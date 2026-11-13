// The scene's roles: one enum for each kind of token a role names, with the
// role names. The one list that the theme's checks, the scene and the text
// edge share.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_ROLES_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_ROLES_H_

#include <array>
#include <cstddef>
#include <string_view>

namespace solibre::display {

// Each enum lists its roles in the order the spec's The scene gives them,
// which is the order `missing role` reports them in.

enum class ColourRole : std::size_t {
  kDesktopBackground,
  kCardFill,
  kCardBorder,
  kTextTitle,
  kTextSecondary,
  kTextBody,
  kFieldFill,
  kFieldBorder,
  kButtonFill,
  kButtonFillHover,
  kButtonFillPressed,
  kButtonText,
  kCursorFill,
  kCursorBorder,
};

enum class RadiusRole : std::size_t {
  kCardRadius,
  kFieldRadius,
  kButtonRadius,
};

enum class SpacingRole : std::size_t {
  kCardPadding,
  kCardGap,
};

enum class FontRole : std::size_t {
  kTitle,
  kBody,
};

/// The role names, indexed by the role.
inline constexpr std::array<std::string_view, 14> kColourRoleNames = {
    "desktop.background", "card.fill",           "card.border",
    "text.title",         "text.secondary",      "text.body",
    "field.fill",         "field.border",        "button.fill",
    "button.fill.hover",  "button.fill.pressed", "button.text",
    "cursor.fill",        "cursor.border"};
inline constexpr std::array<std::string_view, 3> kRadiusRoleNames = {
    "card.radius", "field.radius", "button.radius"};
inline constexpr std::array<std::string_view, 2> kSpacingRoleNames = {
    "card.padding", "card.gap"};
inline constexpr std::array<std::string_view, 2> kFontRoleNames = {"font.title",
                                                                   "font.body"};

/// A role's place in its kind's array.
template <typename Role>
[[nodiscard]] constexpr std::size_t IndexOf(Role role) {
  return static_cast<std::size_t>(role);
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_ROLES_H_
