#include "run_system_settings.h"

#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>

#include "settings_window.h"

namespace solibre::systemsettings {

using toolkit::Ignore;

int RunSystemSettings(toolkit::Application &application, const Say &say) {
  const auto connected = application.Connect();
  if (!connected && connected.error() != toolkit::Error::kAlreadyConnected) {
    say(std::string(kLinePrefix) + "cannot connect to the display");
    return 1;
  }
  SettingsWindow window(application, say);
  if (!window.Show()) {
    say(std::string(kLinePrefix) + "cannot make the window");
    return 1;
  }
  // On `reopen` the window is shown when there is none; a window the display
  // refuses changes nothing, and System Settings carries on.
  application.OnReopen([&window] { Ignore(window.Show()); });
  const int status = application.Run();
  application.OnReopen({});
  if (status != 0) {
    const std::string failure = application.LastFailure();
    if (!failure.empty()) {
      say(std::string(kLinePrefix) + failure);
    }
  }
  return status;
}

}  // namespace solibre::systemsettings
