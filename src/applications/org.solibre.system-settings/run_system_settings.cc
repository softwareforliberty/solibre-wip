#include "run_system_settings.h"

#include <optional>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/run.h>

#include "settings_window.h"

namespace solibre::systemsettings {

using toolkit::Ignore;

int RunSystemSettings(toolkit::Application &application, const Say &say) {
  std::optional<SettingsWindow> window;
  const int status = toolkit::RunApplication(
      application, std::string(kName),
      [&] {
        window.emplace(application, say);
        if (!window->Show()) {
          return false;
        }
        // On `reopen` the window is shown when there is none; a window the
        // display refuses changes nothing, and System Settings carries on.
        application.OnReopen([&window] { Ignore(window->Show()); });
        return true;
      },
      say);
  application.OnReopen({});
  return status;
}

}  // namespace solibre::systemsettings
