// What the desktop's views share: the windows of the bar and the dock, and the
// side of an app's icon (desktop R36, R37).
#ifndef SOLIBRE_DESKTOP_VIEW_SUPPORT_H_
#define SOLIBRE_DESKTOP_VIEW_SUPPORT_H_

// jscpd:ignore-start (the header names the toolkit headers it uses; toolkit.h
// lists all)
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/dock_model.h"

namespace solibre::desktop {

/// The side of an icon, in units: the tile's.
inline constexpr int kIconSide = 48;

/// The window of a bar or a dock of `kind` at the box, or null when the
/// toolkit refuses it.
[[nodiscard]] toolkit::Window *MakeDesktopWindow(
    toolkit::Desktop &desktop, toolkit::DesktopWindowKind kind, const Box &box);

}  // namespace solibre::desktop

#endif  // SOLIBRE_DESKTOP_VIEW_SUPPORT_H_
