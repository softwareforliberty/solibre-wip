// Covers: toolkit-parts R21, R28
//
// The separator and the toolbar through the public API: a 1-unit line in the
// `separator` color with insets at its ends, and a row 40 high with the
// stock widgets' padding and gap, whose children the app adds in order, and an
// edge line along its bottom when asked.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <memory>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/separator.h"
#include "solibre/toolkit/toolbar.h"
#include "solibre/toolkit/types.h"
// jscpd:ignore-end

// The numbers are ids and the stock widgets' sizes: a separator is node 1 and
// its line node 2; a toolbar is node 1, its row node 2.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Button;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::Metric;
using solibre::toolkit::Orientation;
using solibre::toolkit::Separator;
using solibre::toolkit::Toolbar;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

void TestAHorizontalSeparatorIsALineOneUnitHigh() {
  Harness harness;
  (void)ContentOf<Separator>(harness, Orientation::kHorizontal);

  Expect(harness.Run() == 1);

  const auto outer = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(outer.direction == app::Direction::kRow);
  Expect(outer.item.height == 1);
  Expect(outer.align == app::Align::kStretch);
  Expect(outer.container.padding_left.empty() &&
         outer.container.padding_right.empty());
  const auto line = LastFor<app::SetBox>(harness.Platform(), 2);
  Expect(line.container.fill == "separator");
  Expect(line.item.grow == 1 && line.item.width == 0);
  Expect(SentOf<app::NodeAdd>(harness.Platform()).size() == 2);
}

void TestAVerticalSeparatorIsALineOneUnitWide() {
  Harness harness;
  (void)ContentOf<Separator>(harness, Orientation::kVertical);

  Expect(harness.Run() == 1);

  const auto outer = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(outer.direction == app::Direction::kColumn);
  Expect(outer.item.width == 1);
  const auto line = LastFor<app::SetBox>(harness.Platform(), 2);
  Expect(line.container.fill == "separator");
  Expect(line.item.grow == 1 && line.item.height == 0);
}

void TestTheColorAndTheInsetsAreSet() {
  Harness harness;
  Separator &line = ContentOf<Separator>(harness, Orientation::kHorizontal);
  Expect(line.SetColor("danger").has_value());
  Expect(line.SetInsets(Metric::Units(4), Metric::Units(6)).has_value());

  Expect(harness.Run() == 1);

  Expect(LastFor<app::SetBox>(harness.Platform(), 2).container.fill ==
         "danger");
  const auto outer = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(outer.container.padding_left == "4" &&
         outer.container.padding_right == "6");
  Expect(outer.container.padding_top == "0");
}

// Covers: toolkit-polish R29, R30
void TestAVerticalSeparatorStretchesToTheRowItIsIn() {
  Harness harness;
  (void)ContentOf<Separator>(harness, Orientation::kVertical);

  Expect(harness.Run() == 1);

  Expect(LastFor<app::SetBox>(harness.Platform(), 1).item.align_self ==
         app::AlignSelf::kStretch);
}

void TestAVerticalSeparatorInsetsItsTopAndBottom() {
  Harness harness;
  Separator &line = ContentOf<Separator>(harness, Orientation::kVertical);
  Expect(line.SetInsets(Metric::Units(2), Metric::Units(3)).has_value());

  Expect(harness.Run() == 1);

  const auto outer = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(outer.container.padding_top == "2" &&
         outer.container.padding_bottom == "3");
}

void TestAnInsetOutOfRangeChangesNothing() {
  Harness harness;
  Separator &line = ContentOf<Separator>(harness, Orientation::kHorizontal);
  Expect(Is(line.SetInsets(Metric::Units(2000), Metric::Units(3)),
            Error::kOutOfRange));

  Expect(harness.Run() == 1);

  Expect(LastFor<app::SetBox>(harness.Platform(), 1)
             .container.padding_left.empty());
}

void TestAToolbarIsARowFortyHighOfItsChildren() {
  Harness harness;
  Toolbar &bar = ContentOf<Toolbar>(harness);
  Expect(bar.Add(std::make_unique<Button>("Back")).has_value());
  Expect(bar.Add(std::make_unique<Label>("Title")).has_value());

  Expect(harness.Run() == 1);

  const auto outer = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(outer.item.role == "toolbar" && outer.item.height == 40);
  Expect(outer.direction == app::Direction::kColumn);
  const auto row = LastFor<app::SetBox>(harness.Platform(), 2);
  Expect(row.direction == app::Direction::kRow && row.item.grow == 1);
  Expect(row.container.padding_top == "0" &&
         row.container.padding_bottom == "0");
  Expect(row.container.padding_left == "8" &&
         row.container.padding_right == "8");
  Expect(row.gap == "8" && row.align == app::Align::kCentre);
  const auto adds = SentOf<app::NodeAdd>(harness.Platform());
  // The toolbar, its row, the button with its text, and the label.
  Expect(adds.size() == 5);
  Expect(adds.at(2).parent == 2 && adds.at(2).kind == app::NodeKind::kButton);
  Expect(adds.at(4).parent == 2 && adds.at(4).kind == app::NodeKind::kText);
}

void TestTheEdgeLineIsASeparatorAlongTheBottom() {
  Harness harness;
  Toolbar &bar = ContentOf<Toolbar>(harness);
  Expect(bar.SetEdgeLine(true).has_value());

  Expect(harness.Run() == 1);

  const auto added = SentOf<app::NodeAdd>(harness.Platform());
  Expect(added.size() == 4);
  // The separator is the outer box's second child, below the row.
  Expect(added.at(2).parent == 1 && added.at(2).kind == app::NodeKind::kBox);
  Expect(LastFor<app::SetBox>(harness.Platform(), 3).item.height == 1);
  Expect(LastFor<app::SetBox>(harness.Platform(), 4).container.fill ==
         "separator");
}

void TestTheEdgeLineGoesWhenTurnedOffAndIsNotAddedTwice() {
  Harness harness;
  Toolbar &bar = ContentOf<Toolbar>(harness);
  Expect(bar.SetEdgeLine(true).has_value());
  Expect(bar.SetEdgeLine(true).has_value());
  Expect(bar.SetEdgeLine(false).has_value());
  Expect(bar.SetEdgeLine(false).has_value());

  Expect(harness.Run() == 1);

  // Never shown: nothing of it was sent.
  Expect(SentOf<app::NodeAdd>(harness.Platform()).size() == 2);
}

void TestAChildOfTheToolbarMayGrowToTheRest() {
  Harness harness;
  Toolbar &bar = ContentOf<Toolbar>(harness);
  auto field = bar.Add(std::make_unique<Label>("Fill"));
  Expect(field.has_value());
  Expect(field->get().SetGrow(1).has_value());
  auto removed = bar.Remove(field->get());
  Expect(removed.has_value());
  Expect(Is(bar.Remove(**removed), Error::kOutOfRange));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestAHorizontalSeparatorIsALineOneUnitHigh();
  TestAVerticalSeparatorIsALineOneUnitWide();
  TestTheColorAndTheInsetsAreSet();
  TestAVerticalSeparatorStretchesToTheRowItIsIn();
  TestAVerticalSeparatorInsetsItsTopAndBottom();
  TestAnInsetOutOfRangeChangesNothing();
  TestAToolbarIsARowFortyHighOfItsChildren();
  TestTheEdgeLineIsASeparatorAlongTheBottom();
  TestTheEdgeLineGoesWhenTurnedOffAndIsNotAddedTwice();
  TestAChildOfTheToolbarMayGrowToTheRest();
  return check_status();
}
