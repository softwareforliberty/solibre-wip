#include "run_desktop.h"

#include <optional>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/run.h>

#include "core/about_content.h"
#include "desktop_views.h"

namespace solibre::desktop {

int RunDesktop(toolkit::Application &application, const SystemInfo &info,
               const Say &say) {
  // Made once the display is connected, in `start`, and gone in this order.
  std::optional<toolkit::Desktop> desktop;
  std::optional<DesktopViews> views;
  return toolkit::RunApplication(
      application, "desktop",
      [&] {
        desktop.emplace(application);
        views.emplace(application, *desktop, info);
        return views->Start();
      },
      say, "menu bar");
}

}  // namespace solibre::desktop
