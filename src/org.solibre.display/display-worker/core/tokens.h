// A node's colour, radius and font properties, resolved against the theme
// and variant the core last sent ([Tokens], R25). Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TOKENS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TOKENS_H_

#include <string_view>

#include "drawing/colour.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "scene/values.h"
#include "scene_tree.h"

namespace solibre::display {

/// The colour `value` names: a role that names a colour token, a colour
/// token, `#rrggbb` or `#rrggbbaa`, or else a transparent colour.
[[nodiscard]] Colour ResolveColour(const Theme &theme, Variant variant,
                                   std::string_view value);

/// The states of a control that choose among a colour role's state roles
/// (R20), each as the spec's Definitions say it holds.
struct ControlStates {
  bool disabled = false;
  bool pressed = false;
  bool hover = false;
  bool focus = false;
};

/// The colour of `role` for a control in `states` (R20): the first of
/// `<role>.disabled`, `<role>.pressed`, `<role>.hover` and `<role>.focus` that
/// the theme defines and whose state holds, else `role`, resolved as the
/// string form is.
[[nodiscard]] Colour ResolveColour(std::string_view role, ControlStates states,
                                   const Theme &theme, Variant variant);

/// The spacing `value` names, in logical units ([Tokens]): a role that names a
/// spacing token, a spacing token, the number it holds, or else 0.
[[nodiscard]] double ResolveSpacing(const Theme &theme,
                                    const scene::Quantity &value);

/// The four sides of a padding, each resolved as `ResolveSpacing` does, in
/// logical units.
struct ResolvedPadding {
  double left = 0;
  double top = 0;
  double right = 0;
  double bottom = 0;
};

/// The `padding` with each side resolved against the theme.
[[nodiscard]] ResolvedPadding ResolvePadding(const Theme &theme,
                                             const Padding &padding);

/// The duration `value` names, in milliseconds: a role that names a duration
/// token, a duration token, the number it holds, or else 0.
[[nodiscard]] double ResolveDuration(const Theme &theme,
                                     const scene::Quantity &value);

/// The radius `value` names, in logical units: a role that names a radius
/// token, a radius token, a decimal from 0 to 1000, or else 0.
[[nodiscard]] double ResolveRadius(const Theme &theme, std::string_view value);

/// The font `value` names: a role that names a font token, any font token of
/// the theme, or else the font of the role `font.body`.
[[nodiscard]] FontId ResolveFont(const Theme &theme, std::string_view value);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TOKENS_H_
