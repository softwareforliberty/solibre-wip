// The desktop's views and their wiring (desktop R23 to R27, R31, R36 to R39):
// `Desktop`'s callbacks go to `DesktopState`, and its effects to the toolkit's
// calls and the bar, menu, dock and About views, over the toolkit's public API
// alone.
#ifndef SOLIBRE_DESKTOP_DESKTOP_VIEWS_H_
#define SOLIBRE_DESKTOP_DESKTOP_VIEWS_H_

#include <cstddef>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/desktop.h>

#include "about_view.h"
#include "bar_view.h"
#include "core/about_content.h"
#include "core/desktop_state.h"
#include "dock_view.h"
#include "menu_view.h"

namespace solibre::desktop {

class DesktopViews {
 public:
  /// The desktop's views over a connected `application` and its `desktop`,
  /// both of which outlive them, for a system that `info` describes. The
  /// icons they fall back on are those of the application's bundle folder.
  DesktopViews(toolkit::Application &application, toolkit::Desktop &desktop,
               SystemInfo info);

  /// Hears the core and the screen, and makes the menu bar, and the dock
  /// once every app is known; false when the menu bar can't be made.
  [[nodiscard]] bool Start();

 private:
  /// Does what a press or a change of the state asked for.
  void Apply(const Effects &effects);
  void Carry(const Request &request);
  void OpenMenu(std::size_t title);
  void OnScreen(const toolkit::Environment &environment);
  /// Makes the bar and the dock when they are not made and can be.
  void MakeBarAndDock();
  void MakeDock();
  /// Runs `remake` once the windows closed now have gone, which takes the
  /// turn after this one (a desktop window has no second of its kind).
  void Remake();

  toolkit::Application *application_;
  toolkit::Desktop *desktop_;
  DesktopState state_;
  BarView bar_;
  MenuView menu_;
  DockView dock_;
  AboutView about_;
};

}  // namespace solibre::desktop

#endif  // SOLIBRE_DESKTOP_DESKTOP_VIEWS_H_
