// The demo app (toolkit-demo R4, R58, R59): connects through the toolkit, shows
// its window and runs the event loop. It takes no option and never changes the
// identity it was started with: the process helper starts it as `app` (R6).
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

#include <solibre/toolkit/application.h>

#include "run_demo.h"

int main() {
  solibre::toolkit::Application application;
  return solibre::demo::RunDemo(
      application,
      [](std::chrono::seconds time) { std::this_thread::sleep_for(time); },
      [](const std::string &line) {
        std::fputs((line + "\n").c_str(), stderr);
      });
}
