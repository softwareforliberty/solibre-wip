// Covers: toolkit-showcase R42
//
// The demo over the whole scene worker: the toolkit's sends go to a `Worker`
// over the real Unicode edge and the shipped fonts, and what the worker sends
// the app comes back from `Wait`. The first transaction is accepted at both
// scales: the worker refuses any message that breaks a rule of the scene, such
// as a box whose Tab stop it does not hold yet.
#include <cstddef>
#include <memory>
#include <string>
#include <utility>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../../services/org.solibre.display/tests/display-worker/core/fake_output.h"
#include "demo_probes.h"
#include "demo_window.h"

// The numbers are scales and the screen's size.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::demo::DemoWindow;
using solibre::demo::testing::AddDemoIcons;
using solibre::demo::testing::kDemoBundle;
using solibre::display::testing::FakeWorkerOutput;
using solibre::testing::Expect;
using solibre::toolkit::testing::Joined;
using solibre::toolkit::testing::StageOptions;

constexpr int kScreenWidth = 1280;
constexpr int kScreenHeight = 720;

// The demo over a worker at a scale, with its bundle's icons, which the worker
// told the app of before the window is made.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct DemoJoined : Joined {
  explicit DemoJoined(double scale)
      : Joined(StageOptions{scale, false, kDemoBundle, kScreenWidth,
                            kScreenHeight}) {
    AddDemoIcons(loop->IconFiles());
    auto made = DemoWindow::Make(application, choosers, [](auto) {});
    Expect(made.has_value());
    if (made) {
      window = std::move(*made);
    }
  }

  solibre::demo::testing::FakeChoosers choosers;
  std::unique_ptr<DemoWindow> window;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// Covers: toolkit-showcase R42: the demo's first transaction is accepted by
// the worker at scale 1 and at scale 2.
void TestTheFirstTransactionIsAcceptedAtBothScales() {
  for (const double scale : {1.0, 2.0}) {
    DemoJoined joined(scale);
    Expect(joined.Run() == 1);
    Expect(joined.loop->Rejected().empty());
    // The worker ran on the shipped theme, not an empty one.
    Expect(!joined.stage.ThemeOf().roles.empty());
    const FakeWorkerOutput &output = joined.stage.Output();
    Expect(output.Count("core window 1 \"Toolkit Demo\"") == 1);
    Expect(output.Count("core frame 1") >= 1);
  }
}

// Covers: toolkit-showcase R42: each of the eight pages, shown, is accepted by
// the worker as the scene of a window.
void TestEachPageIsAcceptedByTheWorker() {
  constexpr std::size_t kPages = 8;
  for (std::size_t page = 0; page < kPages; ++page) {
    DemoJoined joined(1.0);
    Expect(joined.window->ShowPage(page).has_value());
    Expect(joined.Run() == 1);
    Expect(joined.loop->Rejected().empty(), "page " + std::to_string(page));
  }
}

}  // namespace

int main() {
  TestTheFirstTransactionIsAcceptedAtBothScales();
  TestEachPageIsAcceptedByTheWorker();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
