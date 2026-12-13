// What the desktop's views share: the calls whose failure the view goes on
// past, a text in a font and colour of the theme, and an app's icon with the
// desktop's own as the fallback (desktop R37, R39).
#ifndef SOLIBRE_DESKTOP_VIEW_SUPPORT_H_
#define SOLIBRE_DESKTOP_VIEW_SUPPORT_H_

#include <expected>
#include <memory>
#include <string>

// jscpd:ignore-start (the header names the toolkit headers it uses; toolkit.h
// lists all)
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/dock_model.h"

namespace solibre::desktop {

/// The side of an icon, in units: the tile's and the About window's.
inline constexpr int kIconSide = 48;

/// What a toolkit call that can fail gave, when the view goes on whatever it
/// says: every value the views set is the spec's own.
template <typename T>
void Ignore(const std::expected<T, toolkit::Error> & /*result*/) {}

/// `units` logical units.
[[nodiscard]] inline toolkit::Metric Units(int units) {
  return toolkit::Metric::Units(units);
}

/// The window of a bar or a dock of `kind` at the box, or null when the
/// toolkit refuses it.
[[nodiscard]] toolkit::Window *MakeDesktopWindow(
    toolkit::Desktop &desktop, toolkit::DesktopWindowKind kind, const Box &box);

/// A label of `text` in the font role `font` and the colour role `colour`.
[[nodiscard]] std::unique_ptr<toolkit::Label> MakeLabel(
    const std::string &text, const std::string &font,
    const std::string &colour);

/// An image of the icon `icon` of the bundle folder `bundle`, or, when there
/// is none or its files can't be read, of the `app` icon of `own_bundle`.
[[nodiscard]] std::unique_ptr<toolkit::Image> MakeIcon(
    toolkit::Application &application, const std::string &bundle,
    const std::string &icon, const std::string &own_bundle);

}  // namespace solibre::desktop

#endif  // SOLIBRE_DESKTOP_VIEW_SUPPORT_H_
