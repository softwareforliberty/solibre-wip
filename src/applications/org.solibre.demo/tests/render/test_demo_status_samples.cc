// Covers: toolkit-polish-2 R6
//
// The demo's window parts page over the whole scene worker: pressing "Show
// message" leaves every sample frame of the page at the width and height it
// had, while the message shows and after it ends.
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "demo_joined.h"
#include "demo_shot.h"
#include "drawing/geometry.h"
#include "protocol/app.h"

// The numbers are the page's sample height and the message's seconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::demo::testing::Case;
using solibre::demo::testing::kWindow;
using solibre::demo::testing::kWindowPartsPage;
using solibre::demo::testing::PressButton;
using solibre::display::RectF;
using solibre::testing::Expect;
using solibre::toolkit::testing::ButtonWith;
using solibre::toolkit::testing::TextNode;

// The height the page gives each framed sample, in units.
constexpr int kSampleHeight = 160;
// The message lasts 3 seconds; a little over, in microseconds.
constexpr std::int64_t kAfterTheMessage = 3500000;

// The nodes of the framed samples: the boxes of that height with the frames'
// border, which a box of another page's that is as high lacks.
std::vector<std::uint32_t> SampleFrames(
    const solibre::toolkit::testing::Loopback &loop) {
  std::vector<std::uint32_t> frames;
  for (const auto &message : loop.Sent()) {
    if (const auto *set = std::get_if<app::SetBox>(&message);
        set && (set->item.height == kSampleHeight) &&
        (set->container.border == "field.border")) {
      frames.push_back(set->node);
    }
  }
  return frames;
}

// The boxes of the sample frames now, in the order the page made them.
std::vector<RectF> Sizes(Case &shot) {
  std::vector<RectF> boxes;
  for (const std::uint32_t node : SampleFrames(shot.Loop())) {
    boxes.push_back(shot.Box(node));
  }
  return boxes;
}

// Whether `now` has the width and height of each box of `before`.
bool SameSizes(const std::vector<RectF> &before,
               const std::vector<RectF> &now) {
  if (before.size() != now.size()) {
    return false;
  }
  for (std::size_t i = 0; i < before.size(); ++i) {
    if (before.at(i).width != now.at(i).width ||
        before.at(i).height != now.at(i).height) {
      return false;
    }
  }
  return true;
}

// The width and height of each box, for a failure to say.
std::string Describe(const std::vector<RectF> &boxes) {
  std::string text;
  for (const RectF &box : boxes) {
    text += std::format("[{} x {}]", box.width, box.height);
  }
  return text;
}

// R6: the samples keep their size while the message shows and after it ends.
void TestShowMessageLeavesEverySampleFrameItsSize() {
  Case shot(1, kWindowPartsPage);
  std::vector<RectF> before;
  std::vector<RectF> during;
  std::vector<RectF> after;
  shot.Step([&] { before = Sizes(shot); });
  shot.Step([&shot] {
    // The link is a button around its text.
    const std::uint32_t link = ButtonWith(shot.Loop(), "Show message");
    Expect(link != 0);
    shot.Joined().stage.Output().ToApp(
        app::Region{.window = kWindow,
                    .region = link,
                    .kind = app::RegionKind::kClicked,
                    .count = 1});
  });
  shot.Step([&] { during = Sizes(shot); });
  shot.Wait(kAfterTheMessage);
  // Any click gives the app a turn, which runs the timer that ends the message.
  shot.Step([&shot] { PressButton(shot, "Action"); });
  shot.Step([&] { after = Sizes(shot); });
  shot.Finish();

  // The message ended: the bar's widgets, which it hid, have a place again.
  Expect(shot.Box(ButtonWith(shot.Loop(), "Show message")).width > 0);
  Expect(before.size() == 3);
  Expect(shot.Loop().Mirror().Committed(kWindow) != nullptr);
  Expect(TextNode(shot.Loop(), "Saved") != 0);
  Expect(SameSizes(before, during),
         "while showing: " + Describe(before) + " became " + Describe(during));
  Expect(SameSizes(before, after),
         "after it ends: " + Describe(before) + " became " + Describe(after));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestShowMessageLeavesEverySampleFrameItsSize();
  return check_status();
}
