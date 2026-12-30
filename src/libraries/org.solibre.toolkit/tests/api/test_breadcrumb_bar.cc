// Covers: toolkit-parts R19
//
// The breadcrumb bar through the public API: a button for each segment with
// `›` between them, the elision by count with `…`, the click on a segment
// that is not the last calling `OnSegment` with its index among all, and the
// ranges of the segments and of the most shown.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/breadcrumb_bar.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
// jscpd:ignore-end

// The numbers are ids and the ranges of the bar: the bar is node 1, and each
// part is added after the one before, a button with its text.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Box;
using solibre::toolkit::BreadcrumbBar;
using solibre::toolkit::Column;
using solibre::toolkit::Error;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

app::Region Click(std::uint32_t node) {
  return app::Region{.window = 1,
                     .region = node,
                     .kind = app::RegionKind::kClicked,
                     .count = 1};
}

std::string TextOf(Harness &harness, std::uint32_t node) {
  return LastFor<app::SetText>(harness.Platform(), node).text;
}

void TestEachSegmentIsAButtonWithASeparatorBetween() {
  Harness harness;
  BreadcrumbBar &bar = ContentOf<BreadcrumbBar>(harness);
  Expect(bar.SetSegments({"Home", "Documents", "Notes"}).has_value());

  Expect(harness.Run() == 1);

  const auto bar_box = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(bar_box.gap == "4" && bar_box.direction == app::Direction::kRow);
  Expect(bar_box.align == app::Align::kCentre);
  const auto adds = SentOf<app::NodeAdd>(harness.Platform());
  // The row, three buttons with their texts, and two separators.
  Expect(adds.size() == 9);
  Expect(adds.at(1).kind == app::NodeKind::kButton && adds.at(1).parent == 1);
  Expect(adds.at(3).kind == app::NodeKind::kText && adds.at(3).parent == 1);
  Expect(adds.at(4).kind == app::NodeKind::kButton && adds.at(4).parent == 1);
  Expect(TextOf(harness, 3) == "Home" && TextOf(harness, 6) == "Documents");
  Expect(TextOf(harness, 4) == "\xE2\x80\xBA" &&
         TextOf(harness, 7) == "\xE2\x80\xBA");
  Expect(TextOf(harness, 9) == "Notes");
  const auto separator = LastFor<app::SetText>(harness.Platform(), 4);
  Expect(separator.colour == "text.secondary" && separator.font == "font.body");
}

void TestNoSegmentsShowNothing() {
  Harness harness;
  BreadcrumbBar &bar = ContentOf<BreadcrumbBar>(harness);
  Expect(bar.SetSegments({}).has_value());

  Expect(harness.Run() == 1);

  Expect(SentOf<app::NodeAdd>(harness.Platform()).size() == 1);
}

void TestAClickOnASegmentButTheLastTellsItsIndex() {
  Harness harness;
  BreadcrumbBar &bar = ContentOf<BreadcrumbBar>(harness);
  Expect(bar.SetSegments({"Home", "Documents", "Notes"}).has_value());
  std::vector<std::size_t> heard;
  bar.OnSegment([&heard](std::size_t index) { heard.push_back(index); });

  // The buttons are nodes 2, 5 and 8.
  Expect(harness.Run({Messages(Click(2), Click(5), Click(8))}) == 1);

  Expect(heard == (std::vector<std::size_t>{0, 1}));
}

void TestMoreThanTheMostShownElidesByCount() {
  Harness harness;
  BreadcrumbBar &bar = ContentOf<BreadcrumbBar>(harness);
  Expect(bar.SetSegments({"a", "b", "c", "d", "e", "f"}).has_value());
  std::vector<std::size_t> heard;
  bar.OnSegment([&heard](std::size_t index) { heard.push_back(index); });

  // The first, `…` as a label, then the last three: buttons 2, 7, 10 and 13.
  Expect(harness.Run({Messages(Click(2), Click(7), Click(10), Click(13))}) ==
         1);

  Expect(TextOf(harness, 3) == "a" && TextOf(harness, 5) == "\xE2\x80\xA6");
  Expect(TextOf(harness, 8) == "d" && TextOf(harness, 11) == "e");
  Expect(TextOf(harness, 14) == "f");
  Expect(SentOf<app::NodeAdd>(harness.Platform()).size() == 14);
  // Indexes among all the segments, the ellipsis and the last telling none.
  Expect(heard == (std::vector<std::size_t>{0, 3, 4}));
}

void TestTheMostShownChangesWhatIsElided() {
  Harness harness;
  BreadcrumbBar &bar = ContentOf<BreadcrumbBar>(harness);
  Expect(bar.SetSegments({"a", "b", "c", "d", "e"}).has_value());
  Expect(bar.SetMostShown(2).has_value());
  Expect(bar.SetMostShown(5).has_value());

  Expect(harness.Run() == 1);

  // What was built and taken out in one turn is never sent: the row, the five
  // buttons with their texts and the four separators.
  Expect(SentOf<app::NodeAdd>(harness.Platform()).size() == 15);
  Expect(SentOf<app::NodeRemove>(harness.Platform()).empty());
}

void TestTheRangesGiveOutOfRangeAndChangeNothing() {
  Harness harness;
  BreadcrumbBar &bar = ContentOf<BreadcrumbBar>(harness);
  Expect(bar.SetSegments({"Home"}).has_value());
  Expect(Is(bar.SetMostShown(1), Error::kOutOfRange));
  Expect(Is(bar.SetMostShown(65), Error::kOutOfRange));
  Expect(bar.SetMostShown(2).has_value() && bar.SetMostShown(64).has_value());
  Expect(Is(bar.SetSegments({"Home", ""}), Error::kOutOfRange));
  Expect(Is(bar.SetSegments({std::string(256, 'a')}), Error::kOutOfRange));
  Expect(bar.SetSegments({"Home", std::string(255, 'a')}).has_value());
  Expect(bar.SetSegments({"Home"}).has_value());
  Expect(Is(bar.SetSegments({"Home", "\xff"}), Error::kOutOfRange));

  Expect(harness.Run() == 1);

  // Only the last `SetSegments` that worked was built: a row, a button, a text.
  Expect(SentOf<app::NodeAdd>(harness.Platform()).size() == 3);
}

// Covers: toolkit-polish R55: the setting is each segment's button, those a
// later `SetSegments` makes included, and not the separators.
void TestTheFocusRingSettingIsSentOnEachSegmentButton() {
  Harness harness;
  BreadcrumbBar &bar = ContentOf<BreadcrumbBar>(harness);
  Expect(bar.SetSegments({"Home", "Documents", "Notes"}).has_value());
  Expect(bar.HasFocusRing());
  Expect(bar.SetFocusRing(false).has_value());
  Expect(bar.SetSegments({"Home", "Documents"}).has_value());
  Expect(!bar.HasFocusRing());

  Expect(harness.Run() == 1);

  const auto buttons = SentOf<app::SetButton>(harness.Platform());
  Expect(buttons.size() == 2);
  for (const auto &button : buttons) {
    Expect(!button.item.focus_ring);
  }
}

// Covers: toolkit-polish R55: segments the window refuses leave no node of the
// bar's behind, so a later setting touches only the buttons that are there.
void TestSegmentsTheWindowRefusesLeaveNoDanglingRingNode() {
  Harness harness;
  Column &column = ContentOf<Column>(harness);
  auto placed = column.Add(std::make_unique<BreadcrumbBar>());
  Expect(placed.has_value());
  BreadcrumbBar &bar = static_cast<BreadcrumbBar &>(placed->get());
  while (column.Add(std::make_unique<Box>()).has_value()) {
  }
  Expect(!bar.SetSegments({"Home", "Documents", "Notes"}).has_value());
  Expect(bar.SetFocusRing(false).has_value());
  Expect(!bar.HasFocusRing());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestSegmentsTheWindowRefusesLeaveNoDanglingRingNode();
  TestTheFocusRingSettingIsSentOnEachSegmentButton();
  TestEachSegmentIsAButtonWithASeparatorBetween();
  TestNoSegmentsShowNothing();
  TestAClickOnASegmentButTheLastTellsItsIndex();
  TestMoreThanTheMostShownElidesByCount();
  TestTheMostShownChangesWhatIsElided();
  TestTheRangesGiveOutOfRangeAndChangeNothing();
  return check_status();
}
