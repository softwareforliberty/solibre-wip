#include "run_demo.h"

#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>

#include "demo_window.h"

namespace solibre::demo {

int RunDemo(toolkit::Application &application, DemoWindow::Sleep sleep,
            const Say &say) {
  const auto connected = application.Connect();
  if (!connected && connected.error() != toolkit::Error::kAlreadyConnected) {
    say("demo: cannot connect to the display");
    return 1;
  }
  const auto demo = DemoWindow::Make(application, std::move(sleep));
  if (!demo) {
    say("demo: cannot make the window");
    return 1;
  }
  const int status = application.Run();
  if (status != 0) {
    const std::string failure = application.LastFailure();
    if (!failure.empty()) {
      say("demo: " + failure);
    }
  }
  return status;
}

}  // namespace solibre::demo
