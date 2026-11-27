// The demo app (toolkit-demo R4, R58, R59): connects through the toolkit, shows
// its window and runs the event loop. It takes no option and never changes the
// identity it was started with: the process helper starts it as `app` (R6).
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

#include <solibre/toolkit/application.h>

#include "demo_window.h"

int main() {
  solibre::toolkit::Application application;
  if (!application.Connect()) {
    std::fputs("demo: cannot connect to the display\n", stderr);
    return 1;
  }
  const auto demo = solibre::demo::DemoWindow::Make(
      application,
      [](std::chrono::seconds time) { std::this_thread::sleep_for(time); });
  if (!demo) {
    std::fputs("demo: cannot make the window\n", stderr);
    return 1;
  }
  const int status = application.Run();
  if (status != 0) {
    const std::string failure = application.LastFailure();
    if (!failure.empty()) {
      std::fputs(("demo: " + failure + "\n").c_str(), stderr);
    }
  }
  return status;
}
