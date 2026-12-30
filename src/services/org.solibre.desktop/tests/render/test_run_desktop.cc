// Covers: desktop R31, Messages (the desktop's lines)
//
// The desktop's whole run over a fake platform: the line each failure says,
// and the status, as the demo's run is tested.
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "api/testing.h"
#include "core/about_content.h"
#include "core/ports.h"
#include "run_desktop.h"
#include "solibre/toolkit/application.h"

namespace {

using solibre::desktop::RunDesktop;
using solibre::desktop::SystemInfo;
using solibre::testing::Expect;
using solibre::toolkit::Application;
using solibre::toolkit::detail::Connector;
using solibre::toolkit::detail::Received;
using solibre::toolkit::testing::FakePlatform;
using solibre::toolkit::testing::Handshake;
using solibre::toolkit::testing::Harness;

struct Outcome {
  int status = 0;
  std::vector<std::string> lines;
};

Outcome RunTheDesktop(Application &application) {
  Outcome outcome;
  outcome.status = RunDesktop(
      application,
      SystemInfo{
          .edition = "desktop", .release = "6.12.1", .machine = "x86_64"},
      [&outcome](const std::string &line) { outcome.lines.push_back(line); });
  return outcome;
}

// An application over a fake platform whose first wait gives the desktop's
// handshake, and then `later`; the first `environment` is seen.
template <typename... Later>
Outcome RunOver(Later &&...later) {
  Application application;
  auto fake = std::make_unique<FakePlatform>();
  fake->script.push_back(Handshake(0, true));
  (fake->script.push_back(std::forward<Later>(later)), ...);
  Expect(Connector::ConnectAwaiting(application, std::move(fake)).has_value());
  return RunTheDesktop(application);
}

// Covers: desktop R31, Messages: with no display to connect to the desktop
// says so and exits 1.
void TestTheDesktopSaysWhenThereIsNoDisplayToConnectTo() {
  Application application;

  const Outcome outcome = RunTheDesktop(application);

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"desktop: cannot connect to the display"});
}

// Covers: desktop R31, Messages: a connection that is not the desktop's cannot
// make the bar, which the desktop says before it exits 1.
void TestTheDesktopSaysWhenItCannotMakeTheMenuBar() {
  Harness harness;

  const Outcome outcome = RunTheDesktop(harness.App());

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"desktop: cannot make the menu bar"});
}

// Covers: desktop R31, Messages: a connection that failed has its cause said
// after `Run`, with the status 1.
void TestTheDesktopSaysWhyTheConnectionFailed() {
  Received failed;
  failed.ended = true;
  failed.failure = "cannot receive: errno 5";

  const Outcome outcome = RunOver(std::move(failed));

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"desktop: cannot receive: errno 5"});
}

// Covers: desktop R31, Messages: a connection that ends in order exits 1 with
// no cause, and says nothing.
void TestTheDesktopSaysNothingWhenTheConnectionEndsInOrder() {
  const Outcome outcome = RunOver();

  Expect(outcome.status == 1);
  Expect(outcome.lines.empty());
}

}  // namespace

int main() {
  TestTheDesktopSaysWhenThereIsNoDisplayToConnectTo();
  TestTheDesktopSaysWhenItCannotMakeTheMenuBar();
  TestTheDesktopSaysWhyTheConnectionFailed();
  TestTheDesktopSaysNothingWhenTheConnectionEndsInOrder();
  return check_status();
}
