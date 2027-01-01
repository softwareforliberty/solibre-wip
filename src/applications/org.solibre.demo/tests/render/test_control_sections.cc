// Covers: basic-widgets R41
//
// The Controls page's sections for the basic widgets, through the demo's
// window over a fake platform: what each shows and what its controls do.
#include <algorithm>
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
using solibre::demo::testing::LastTextOf;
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

// The nodes of the buttons the assistive tools read as `name`, in the order
// made: the number fields' only.
std::vector<std::uint32_t> Buttons(const FakePlatform &platform,
                                   const std::string &name) {
  std::vector<std::uint32_t> buttons;
  for (const auto &set : SentOf<app::SetButton>(platform)) {
    if (set.item.label == name &&
        std::ranges::find(buttons, set.node) == buttons.end()) {
      buttons.push_back(set.node);
    }
  }
  return buttons;
}

// The field of the number field that holds the `at`th `Increase` button, 0
// when there is none: the button is in a column beside the field.
std::uint32_t Field(const FakePlatform &platform, std::size_t at) {
  const std::vector<std::uint32_t> up = Buttons(platform, "Increase");
  if (at >= up.size()) {
    return 0;
  }
  const std::uint32_t whole = ParentOf(platform, ParentOf(platform, up.at(at)));
  for (const auto &set : SentOf<app::SetField>(platform)) {
    if (ParentOf(platform, set.node) == whole) {
      return set.node;
    }
  }
  return 0;
}

// The text the last `set-field` of the `at`th number field gave.
std::string FieldText(const FakePlatform &platform, std::size_t at) {
  const std::uint32_t field = Field(platform, at);
  return field == 0 ? std::string()
                    : LastFor<app::SetField>(platform, field).text;
}

// A demo of the Controls page after a click on the `at`th `Increase` button.
class Increased {
 public:
  explicit Increased(std::size_t at) {
    Shown probe(kControls);
    const std::vector<std::uint32_t> up = Buttons(probe.Platform(), "Increase");
    Expect(demo_.window->ShowPage(kControls).has_value());
    Expect(demo_.harness.Run(
               {Messages(ClickOn(at < up.size() ? up.at(at) : 0))}) == 1);
  }

  [[nodiscard]] const FakePlatform &Platform() {
    return demo_.harness.Platform();
  }

 private:
  Demo demo_;
};

// Covers: basic-widgets R41: the first number field holds whole numbers at 10,
// and the caption says what it is moved to.
void TestTheFirstNumberFieldTellsItsValue() {
  Shown probe(kControls);
  Expect(FieldText(probe.Platform(), 0) == "10");
  const std::uint32_t caption = TextNode(probe.Platform(), "Value: 10");
  Expect(caption != 0);

  Increased moved(0);

  Expect(FieldText(moved.Platform(), 0) == "11");
  Expect(LastTextOf(moved.Platform(), caption) == "Value: 11");
}

// Covers: basic-widgets R41: after it come `Decimals`, at 0.50 by steps of
// 0.05, `At its limit`, at the greatest of 0 to 10, and a disabled one.
void TestTheOtherNumberFieldsShowTheirRanges() {
  Shown probe(kControls);
  const FakePlatform &seen = probe.Platform();

  Expect(Buttons(seen, "Increase").size() == 4);
  Expect(FieldText(seen, 1) == "0.50");
  Expect(FieldText(seen, 2) == "10");
  Expect(TextNode(seen, "Decimals") != 0);
  Expect(TextNode(seen, "At its limit") != 0);
  const std::uint32_t disabled = ParentOf(seen, Field(seen, 3));
  Expect(disabled != 0 && !LastFor<app::SetBox>(seen, disabled).item.enabled);

  Increased decimal(1);
  Expect(FieldText(decimal.Platform(), 1) == "0.55");
  Increased limit(2);
  Expect(FieldText(limit.Platform(), 2) == "10");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheRunningBarComesFirstThenBarsAtThreeValues();
  TestTwoBarsAtOneThirdShowTheirPercentage();
  TestLessAndMoreMoveTheLastBarAndStopAtItsEnds();
  TestTheFirstNumberFieldTellsItsValue();
  TestTheOtherNumberFieldsShowTheirRanges();
  return check_status();
}
