#include "run_demo.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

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
  // Each window the demo makes, which its callbacks use until the loop ends.
  std::vector<std::unique_ptr<DemoWindow>> windows;
  auto demo = DemoWindow::Make(application, sleep);
  if (!demo) {
    say("demo: cannot make the window");
    return 1;
  }
  windows.push_back(std::move(*demo));
  // On `reopen` it opens its window again in its initial state (desktop R58);
  // a window the toolkit refuses changes nothing and says nothing.
  application.OnReopen([&application, &sleep, &windows] {
    if (auto again = DemoWindow::Make(application, sleep)) {
      windows.push_back(std::move(*again));
    }
  });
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
