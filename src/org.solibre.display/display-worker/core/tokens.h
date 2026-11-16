// A node's colour, radius and font properties, resolved against the theme
// and variant the core last sent ([Tokens], R25). Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TOKENS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TOKENS_H_

#include <string_view>

#include "drawing/colour.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"

namespace solibre::display {

/// The colour `value` names: a role that names a colour token, a colour
/// token, `#rrggbb` or `#rrggbbaa`, or else a transparent colour.
[[nodiscard]] Colour ResolveColour(const Theme &theme, Variant variant,
                                   std::string_view value);

/// The radius `value` names, in logical units: a role that names a radius
/// token, a radius token, a decimal from 0 to 1000, or else 0.
[[nodiscard]] double ResolveRadius(const Theme &theme, std::string_view value);

/// The font `value` names: a role that names a font token, any font token of
/// the theme, or else the font of the role `font.body`.
[[nodiscard]] FontId ResolveFont(const Theme &theme, std::string_view value);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TOKENS_H_
