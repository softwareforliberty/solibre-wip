// The demo over the whole scene worker, which its render tests share: the
// toolkit's sends go to a `Worker` over the real Unicode edge and the shipped
// fonts, and what the worker sends the app comes back from `Wait`.
#ifndef TESTS_ORG_SOLIBRE_DEMO_RENDER_DEMO_JOINED_H_
#define TESTS_ORG_SOLIBRE_DEMO_RENDER_DEMO_JOINED_H_

#include <memory>
#include <utility>

#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "demo_probes.h"
#include "demo_window.h"

namespace solibre::demo::testing {

/// The window's id.
inline constexpr std::uint32_t kWindow = 1;

/// The demo over a worker at a scale, with its bundle's icons, which the worker
/// told the app of before the window is made.
// A test fixture: the tests read and set what it holds.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct DemoJoined : solibre::toolkit::testing::Joined {
  explicit DemoJoined(double scale)
      : Joined(solibre::toolkit::testing::StageOptions{
            .scale = scale,
            .desktop = false,
            .bundle = kDemoBundle,
            .screen_width = kScreenWidth,
            .screen_height = kScreenHeight}) {
    AddDemoIcons(loop->IconFiles());
    auto made = DemoWindow::Make(application, choosers, [](auto) {});
    solibre::testing::Expect(made.has_value());
    if (made) {
      window = std::move(*made);
    }
  }

  FakeChoosers choosers;
  std::unique_ptr<DemoWindow> window;

 private:
  // The screen the worker tells the app of.
  static constexpr int kScreenWidth = 1280;
  static constexpr int kScreenHeight = 720;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

}  // namespace solibre::demo::testing

#endif  // TESTS_ORG_SOLIBRE_DEMO_RENDER_DEMO_JOINED_H_
