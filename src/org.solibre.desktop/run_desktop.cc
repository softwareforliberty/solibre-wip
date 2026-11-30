#include "run_desktop.h"

#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/error.h>

#include "core/about_content.h"
#include "desktop_views.h"

namespace solibre::desktop {

int RunDesktop(toolkit::Application &application, const SystemInfo &info,
               const Say &say) {
  const auto connected = application.Connect();
  if (!connected && connected.error() != toolkit::Error::kAlreadyConnected) {
    say("desktop: cannot connect to the display");
    return 1;
  }
  toolkit::Desktop desktop(application);
  DesktopViews views(application, desktop, info);
  if (!views.Start()) {
    say("desktop: cannot make the menu bar");
    return 1;
  }
  const int status = application.Run();
  if (status != 0) {
    const std::string failure = application.LastFailure();
    if (!failure.empty()) {
      say("desktop: " + failure);
    }
  }
  return status;
}

}  // namespace solibre::desktop
