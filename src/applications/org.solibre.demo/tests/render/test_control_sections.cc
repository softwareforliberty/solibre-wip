// Covers: basic-widgets R41
//
// The Controls page's sections for the basic widgets, through the demo's
// window over a fake platform: what each shows and what its controls do.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "demo_probes.h"
#include "demo_rig.h"
#include "protocol/app.h"

// The numbers are shares and the spec's sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::demo::testing::ButtonWith;
using solibre::demo::testing::ClickOn;
using solibre::demo::testing::Demo;
using solibre::demo::testing::FakePlatform;
using solibre::demo::testing::ParentOf;
using solibre::demo::testing::Shown;
using solibre::demo::testing::TextNode;
using solibre::testing::Expect;
using solibre::toolkit::testing::Batch;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;

constexpr std::size_t kControls = 1;

// The nodes of the progress bars' bars, in the order made.
std::vector<std::uint32_t> Bars(const FakePlatform &platform) {
  std::vector<std::uint32_t> bars;
  for (const auto &set : SentOf<app::SetBox>(platform)) {
    if (set.container.fill == "progress.bar" &&
        (bars.empty() || bars.back() != set.node)) {
      bars.push_back(set.node);
    }
  }
  return bars;
}

// The share of its track each bar takes, in thousandths; a running bar's is
// the grow of its look, 3.
std::vector<int> Shares(const FakePlatform &platform) {
  std::vector<int> shares;
  for (const std::uint32_t bar : Bars(platform)) {
    shares.push_back(LastFor<app::SetBox>(platform, bar).item.grow);
  }
  return shares;
}

// Covers: basic-widgets R41: the section shows the running bar first, then
// bars at 0%, 50% and 100%, each on a line after a label that says so.
void TestTheRunningBarComesFirstThenBarsAtThreeValues() {
  Shown probe(kControls);
  const FakePlatform &seen = probe.Platform();

  const std::vector<int> shares = Shares(seen);
  Expect(shares.size() >= 4 &&
         std::vector<int>(shares.begin(), shares.begin() + 4) ==
             std::vector<int>{3, 0, 500, 1000});
  const std::vector<std::uint32_t> bars = Bars(seen);
  const std::vector<std::string> names{"0%", "50%", "100%"};
  for (std::size_t at = 0; at < names.size() && at + 1 < bars.size(); ++at) {
    const std::uint32_t label = TextNode(seen, names.at(at));
    // A bar is in its track, which is in the progress bar's own box.
    const std::uint32_t whole = ParentOf(seen, ParentOf(seen, bars.at(at + 1)));
    Expect(label != 0 && ParentOf(seen, label) == ParentOf(seen, whole),
           names.at(at));
  }
}

// Covers: basic-widgets R41: then two bars at one third show it as `33%` and
// as `33.33%`.
void TestTwoBarsAtOneThirdShowTheirPercentage() {
  Shown probe(kControls);
  const FakePlatform &seen = probe.Platform();

  const std::vector<int> shares = Shares(seen);
  Expect(shares.size() >= 6 && shares.at(4) == 333 && shares.at(5) == 333);
  Expect(TextNode(seen, "33%") != 0);
  Expect(TextNode(seen, "33.33%") != 0);
}

// The share of the last bar, after `times` clicks on the button `title`, then
// `back` on `other`.
int ShareAfterClicks(const std::string &title, int times,
                     const std::string &other = "", int back = 0) {
  Shown probe(kControls);
  std::vector<Batch> clicks;
  clicks.reserve(static_cast<std::size_t>(times) +
                 static_cast<std::size_t>(back));
  for (int click = 0; click < times; ++click) {
    clicks.emplace_back(Messages(ClickOn(ButtonWith(probe.Platform(), title))));
  }
  for (int click = 0; click < back; ++click) {
    clicks.emplace_back(Messages(ClickOn(ButtonWith(probe.Platform(), other))));
  }
  Demo demo;
  Expect(demo.window->ShowPage(kControls).has_value());
  Expect(demo.harness.Run(clicks) == 1);
  const std::vector<int> shares = Shares(demo.harness.Platform());
  return shares.size() == 7 ? shares.back() : -1;
}

// Covers: basic-widgets R41: the last bar starts at 50%, and `Less` and `More`
// move it by 10%, stopping at 0% and 100%.
void TestLessAndMoreMoveTheLastBarAndStopAtItsEnds() {
  Expect(ShareAfterClicks("More", 0) == 500);
  Expect(ShareAfterClicks("More", 1) == 600);
  Expect(ShareAfterClicks("Less", 1) == 400);
  Expect(ShareAfterClicks("More", 7, "Less", 1) == 900);
  Expect(ShareAfterClicks("Less", 7, "More", 1) == 100);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheRunningBarComesFirstThenBarsAtThreeValues();
  TestTwoBarsAtOneThirdShowTheirPercentage();
  TestLessAndMoreMoveTheLastBarAndStopAtItsEnds();
  return check_status();
}
