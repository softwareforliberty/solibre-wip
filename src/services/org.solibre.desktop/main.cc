// The desktop (desktop R31): the menu bar and the dock, a client of the display
// with the rights the core gives only to the program it started as the
// desktop. It connects through the toolkit, hears of the apps, and runs the
// event loop.
#include <cstdio>
#include <string>

#include <solibre/toolkit/application.h>

#include "run_desktop.h"
#include "sys/system_info.h"

int main() {
  solibre::toolkit::Application application;
  return solibre::desktop::RunDesktop(
      application, solibre::desktop::ReadSystemInfo(),
      [](const std::string &line) {
        std::fputs((line + "\n").c_str(), stderr);
      });
}
