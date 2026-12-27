// The font a name asks for in a theme, shared by the worker, which lays out
// its nodes by it, and the toolkit, which lays out a field's text the same
// way (file-tracking R44). Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_THEME_FONTS_H_
#define SOLIBRE_DISPLAY_SCENE_THEME_FONTS_H_

#include <string_view>

#include "drawing/glyphs.h"
#include "drawing/theme.h"

namespace solibre::display {

/// The font `value` names: a role that names a font token, any font token of
/// the theme, or else the font of the role `font.body`.
[[nodiscard]] FontId ResolveFont(const Theme &theme, std::string_view value);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SCENE_THEME_FONTS_H_
