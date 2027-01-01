// What the demo's tests over a fake platform share: the demo's window made on
// it, a page of it shown, and the clicks and texts the tests read and send.
#ifndef TESTS_ORG_SOLIBRE_DEMO_RENDER_DEMO_RIG_H_
#define TESTS_ORG_SOLIBRE_DEMO_RENDER_DEMO_RIG_H_

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/cxx/expect.h"
#include "demo_probes.h"
#include "demo_window.h"
#include "protocol/app.h"
#include "run_demo.h"

namespace solibre::demo::testing {

// The id of the demo's window, its first.
inline constexpr std::uint32_t kWindow = 1;

// The demo's window made on a harness, and the sleeps the freeze made.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Demo {
  Demo() {
    AddDemoMenus(harness.App());
    auto made = DemoWindow::Make(
        harness.App(), choosers,
        [this](std::chrono::seconds time) { slept.push_back(time); });
    solibre::testing::Expect(made.has_value());
    if (made) {
      window = std::move(*made);
    }
  }

  DemoHarness harness;
  FakeChoosers choosers;
  std::vector<std::chrono::seconds> slept;
  std::unique_ptr<DemoWindow> window;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// A click on the button or row `node` of the demo's window.
inline app::Region ClickOn(std::uint32_t node) {
  return app::Region{.window = kWindow,
                     .region = node,
                     .kind = app::RegionKind::kClicked,
                     .count = 1};
}

// The text the last `set-text` of `node` gave.
inline std::string LastTextOf(const FakePlatform &platform,
                              std::uint32_t node) {
  std::string text;
  for (const auto &set : SentOf<app::SetText>(platform)) {
    if (set.node == node) {
      text = set.text;
    }
  }
  return text;
}

// The demo with `page` shown, and its first messages sent.
class Shown {
 public:
  explicit Shown(std::size_t page) {
    solibre::testing::Expect(demo_.window->ShowPage(page).has_value());
    solibre::testing::Expect(demo_.harness.Run() == 1);
  }

  // What the demo sent while it ran.
  [[nodiscard]] const FakePlatform &Platform() {
    return demo_.harness.Platform();
  }

 private:
  Demo demo_;
};

// The choice of the checkbox or radio option whose text is `text`.
inline std::uint32_t ChoiceNode(const FakePlatform &platform,
                                const std::string &text) {
  const std::uint32_t node = ButtonWith(platform, text);
  solibre::testing::Expect(node != 0);
  return node;
}

}  // namespace solibre::demo::testing

#endif  // TESTS_ORG_SOLIBRE_DEMO_RENDER_DEMO_RIG_H_
