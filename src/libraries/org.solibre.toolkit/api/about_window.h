// The content of the About window (toolkit-parts R33). Internal.
#ifndef SOLIBRE_TOOLKIT_API_ABOUT_WINDOW_H_
#define SOLIBRE_TOOLKIT_API_ABOUT_WINDOW_H_

#include <expected>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/window.h>

#include "core/about_lines.h"

namespace solibre::toolkit::detail {

/// Fills `window`, made for `lines`, with the card: the app's icon, its name
/// and each line, a link's URL a `Link`; the error the window refuses a
/// widget with, if any.
[[nodiscard]] std::expected<void, Error> FillAboutWindow(
    Application &application, Window &window, const AboutLines &lines);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_ABOUT_WINDOW_H_
