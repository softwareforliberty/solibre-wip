// System Settings (system-settings R16): the program. It gives the run standard
// error to say its failures on.
#include <cstdio>
#include <string>

#include <solibre/toolkit/application.h>

#include "run_system_settings.h"

int main() {
  solibre::toolkit::Application application;
  return solibre::systemsettings::RunSystemSettings(
      application, [](const std::string &line) {
        std::fputs((line + "\n").c_str(), stderr);
      });
}
