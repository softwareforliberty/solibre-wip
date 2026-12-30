// Covers: toolkit-demo R51, R52, R56
//
// The containers through the public API: the three directions, each look and
// layout setter, `Add`, `Insert` before a child, `Remove` and `Clear`, and the
// rules a container's children can break, each given as its error with nothing
// sent.
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/container.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/row.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/widget.h"
#include "solibre/toolkit/window.h"

// The numbers are ids, ranges and the scene's limits, and each test names the
// type of the widget it makes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Align;
using solibre::toolkit::Box;
using solibre::toolkit::Column;
using solibre::toolkit::Container;
using solibre::toolkit::Error;
using solibre::toolkit::Justify;
using solibre::toolkit::Label;
// jscpd:ignore-start (each test names the names it uses)
using solibre::toolkit::Metric;
using solibre::toolkit::Row;
using solibre::toolkit::Widget;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

void TestEachContainerHasItsDirection() {
  Harness column_harness;
  (void)ContentOf<Column>(column_harness);
  Expect(column_harness.Run() == 1);
  Expect(LastFor<app::SetBox>(column_harness.Platform(), 1).direction ==
         app::Direction::kColumn);

  Harness row_harness;
  (void)ContentOf<Row>(row_harness);
  Expect(row_harness.Run() == 1);
  Expect(LastFor<app::SetBox>(row_harness.Platform(), 1).direction ==
         app::Direction::kRow);

  Harness box_harness;
  (void)ContentOf<Box>(box_harness);
  Expect(box_harness.Run() == 1);
  const auto box = LastFor<app::SetBox>(box_harness.Platform(), 1);
  Expect(box.direction == app::Direction::kNone);
  Expect(box.item.role == "group");
}

void TestTheLookAndLayoutSettersSendTheValuesOfTheInterface() {
  Harness harness;
  Column &column = ContentOf<Column>(harness);
  Expect(column.SetGap(Metric::Role("card.gap")).has_value());
  Expect(column.SetPadding(Metric::Units(8)).has_value());
  Expect(column.SetJustify(Justify::kSpaceBetween).has_value());
  Expect(column.SetAlign(Align::kStretch).has_value());
  Expect(column.SetFill("card.fill").has_value());
  Expect(column.SetBorder("#102030", 2).has_value());
  Expect(column.SetRadius(Metric::Role("field.radius")).has_value());
  Expect(column.SetClip(true).has_value());

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(set.gap == "card.gap");
  Expect(set.container.padding_top == "8" && set.container.padding_left == "8");
  Expect(set.container.padding_right == "8" &&
         set.container.padding_bottom == "8");
  Expect(set.justify == app::Justify::kSpaceBetween);
  Expect(set.align == app::Align::kStretch);
  Expect(set.container.fill == "card.fill");
  Expect(set.container.border == "#102030" && set.container.border_width == 2);
  Expect(set.container.radius == "field.radius");
  Expect(set.container.clip);
}

void TestEveryCornerAndEdgeIsOnUntilSet() {
  // Covers: toolkit-polish R53
  Harness harness;
  (void)ContentOf<Column>(harness);

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(set.container.radius_corners == 15);
  Expect(set.container.border_edges == 15);
}

void TestCornersAndEdgesAreSentAsTheirBits() {
  // Covers: toolkit-polish R53
  Harness harness;
  Column &column = ContentOf<Column>(harness);
  Expect(column
             .SetCorners({.top_left = false,
                          .top_right = true,
                          .bottom_right = false,
                          .bottom_left = false})
             .has_value());
  Expect(column
             .SetBorderEdges(
                 {.top = true, .right = false, .bottom = false, .left = true})
             .has_value());

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(set.container.radius_corners == 2);
  Expect(set.container.border_edges == 9);
}

void TestPaddingCanDifferOnEachSide() {
  Harness harness;
  Row &row = ContentOf<Row>(harness);
  Expect(row.SetPadding(Metric::Units(1), Metric::Units(2), Metric::Role("a.b"),
                        Metric::Units(4))
             .has_value());

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(set.container.padding_top == "1");
  Expect(set.container.padding_right == "2");
  Expect(set.container.padding_bottom == "a.b");
  Expect(set.container.padding_left == "4");
}

void TestALookValueOutsideItsRangeIsRefusedAndNothingChanges() {
  Harness harness;
  Column &column = ContentOf<Column>(harness);
  Expect(column.SetGap(Metric::Units(5)).has_value());

  Expect(Is(column.SetGap(Metric::Units(1001)), Error::kOutOfRange));
  Expect(Is(column.SetPadding(Metric::Units(-1)), Error::kOutOfRange));
  Expect(Is(column.SetPadding(Metric::Units(1), Metric::Units(1),
                              Metric::Units(1), Metric::Units(1001)),
            Error::kOutOfRange));
  Expect(Is(column.SetFill(std::string(65, 'a')), Error::kOutOfRange));
  Expect(Is(column.SetBorder("#fff", 65), Error::kOutOfRange));
  Expect(Is(column.SetBorder(std::string(65, 'a'), 1), Error::kOutOfRange));
  Expect(Is(column.SetRadius(Metric::Units(1001)), Error::kOutOfRange));

  Expect(harness.Run() == 1);
  const auto set = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(set.gap == "5");
  Expect(set.container.padding_top.empty());
  Expect(set.container.border_width == 0);
}

void TestChildrenAreAddedInOrderUnderTheirParent() {
  Harness harness;
  Column &column = ContentOf<Column>(harness);
  auto first = column.Add(std::make_unique<Label>("first"));
  auto second = column.Add(std::make_unique<Row>());
  Expect(first.has_value() && second.has_value());
  Expect(first->get().Text() == "first");
  const auto inner = second->get().Add(std::make_unique<Label>("inner"));
  Expect(inner.has_value());

  Expect(harness.Run() == 1);

  const auto adds = SentOf<app::NodeAdd>(harness.Platform());
  Expect(adds.size() == 4);
  Expect(adds.at(1).node == 2 && adds.at(1).parent == 1);
  Expect(adds.at(1).kind == app::NodeKind::kText);
  Expect(adds.at(2).node == 3 && adds.at(2).parent == 1);
  Expect(adds.at(2).kind == app::NodeKind::kBox);
  Expect(adds.at(3).node == 4 && adds.at(3).parent == 3);
  Expect(adds.at(1).before == 0 && adds.at(2).before == 0);
  Expect(harness.Platform().Count<app::Commit>() == 1);
}

void TestAChildInsertedBeforeAnotherNamesItInTheNextTransaction() {
  Harness harness;
  Column &column = ContentOf<Column>(harness);
  Widget *anchor = nullptr;
  harness.App().Post([&] {
    auto added = column.Add(std::make_unique<Label>("anchor"));
    Expect(added.has_value());
    anchor = &added->get();
    harness.App().Post([&column, &anchor] {
      Expect(
          column.Insert(*anchor, std::make_unique<Label>("early")).has_value());
    });
  });

  Expect(harness.Run({Messages(), Messages()}) == 1);

  const auto adds = SentOf<app::NodeAdd>(harness.Platform());
  Expect(adds.size() == 3);
  Expect(adds.at(1).node == 2);
  Expect(adds.at(2).node == 3 && adds.at(2).before == 2);
  Expect(harness.Platform().Count<app::Commit>() == 3);
}

void TestInsertingBeforeANonChildIsRefusedAndTheChildIsDestroyed() {
  Harness harness;
  Column &column = ContentOf<Column>(harness);
  const Label elsewhere("elsewhere");

  Expect(Is(column.Insert(elsewhere, std::make_unique<Label>("x")),
            Error::kBeforeNotAChild));

  Expect(harness.Run() == 1);
  Expect(SentOf<app::NodeAdd>(harness.Platform()).size() == 1);
}

void TestARemovedChildIsGivenBackAndSendsOneRemove() {
  Harness harness;
  Column &column = ContentOf<Column>(harness);
  auto added = column.Add(std::make_unique<Row>());
  Expect(added.has_value());
  Row &row = added->get();
  Expect(row.Add(std::make_unique<Label>("deep")).has_value());
  harness.App().Post([&] {
    harness.App().Post([&] {
      auto taken = column.Remove(row);
      Expect(taken.has_value());
      Expect(Is(column.Remove(row), Error::kOutOfRange));
      // It joins again, with a new id.
      Expect(column.Add(std::move(*taken)).has_value());
    });
  });

  Expect(harness.Run({Messages(), Messages()}) == 1);

  const auto removes = SentOf<app::NodeRemove>(harness.Platform());
  Expect(removes.size() == 1);
  Expect(removes.at(0).node == 2);
  Expect(SentOf<app::NodeAdd>(harness.Platform()).size() == 5);
}

void TestARemovedChildThatTheWorkerNeverHeardOfSendsNothing() {
  Harness harness;
  Column &column = ContentOf<Column>(harness);
  auto added = column.Add(std::make_unique<Label>("gone"));
  Expect(added.has_value());
  Expect(column.Remove(added->get()).has_value());

  Expect(harness.Run() == 1);
  Expect(harness.Platform().Count<app::NodeRemove>() == 0);
  Expect(SentOf<app::NodeAdd>(harness.Platform()).size() == 1);
}

void TestClearRemovesEveryChild() {
  Harness harness;
  Column &column = ContentOf<Column>(harness);
  for (int i = 0; i < 3; ++i) {
    Expect(column.Add(std::make_unique<Label>("x")).has_value());
  }
  harness.App().Post([&column, &harness] {
    harness.App().Post([&column] { column.Clear(); });
  });

  Expect(harness.Run({Messages(), Messages()}) == 1);

  Expect(harness.Platform().Count<app::NodeRemove>() == 3);
}

void TestMoreWidgetsThanOneTransactionHoldsAreRefusedWithNothingSent() {
  Harness harness;
  Column &column = ContentOf<Column>(harness);
  int added = 0;
  Error refusal = Error::kOutOfRange;
  for (int i = 0; i < 3000; ++i) {
    const auto child = column.Add(std::make_unique<Label>("x"));
    if (!child) {
      refusal = child.error();
      break;
    }
    ++added;
  }

  Expect(refusal == Error::kTooManyChanges);
  Expect(added > 1000 && added < 3000);
  Expect(harness.Run() == 1);
  // The window's creation and root, the content, and each child's add and set.
  Expect(SentOf<app::NodeAdd>(harness.Platform()).size() ==
         static_cast<std::size_t>(added) + 1);
}

void TestAChildTooDeepIsRefusedAndTheTreeBuiltOutsideAWindowIsTestedWhole() {
  Harness harness;
  Column &column = ContentOf<Column>(harness);
  Container *at = &column;
  Error refusal = Error::kOutOfRange;
  int depth = 1;
  while (depth < 40) {
    auto next = at->Add(std::make_unique<Column>());
    if (!next) {
      refusal = next.error();
      break;
    }
    at = &next->get();
    ++depth;
  }
  Expect(refusal == Error::kTooDeep);
  Expect(depth == 32);

  // A tree built with no window has no limit until it joins one.
  auto top = std::make_unique<Column>();
  Container *down = top.get();
  for (int i = 0; i < 40; ++i) {
    auto next = down->Add(std::make_unique<Column>());
    Expect(next.has_value());
    down = &next->get();
  }
  auto &window = harness.MakeWindow();
  Expect(Is(window.SetContent(std::move(top)), Error::kTooDeep));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestEachContainerHasItsDirection();
  TestTheLookAndLayoutSettersSendTheValuesOfTheInterface();
  TestEveryCornerAndEdgeIsOnUntilSet();
  TestCornersAndEdgesAreSentAsTheirBits();
  TestPaddingCanDifferOnEachSide();
  TestALookValueOutsideItsRangeIsRefusedAndNothingChanges();
  TestChildrenAreAddedInOrderUnderTheirParent();
  TestAChildInsertedBeforeAnotherNamesItInTheNextTransaction();
  TestInsertingBeforeANonChildIsRefusedAndTheChildIsDestroyed();
  TestARemovedChildIsGivenBackAndSendsOneRemove();
  TestARemovedChildThatTheWorkerNeverHeardOfSendsNothing();
  TestClearRemovesEveryChild();
  TestMoreWidgetsThanOneTransactionHoldsAreRefusedWithNothingSent();
  TestAChildTooDeepIsRefusedAndTheTreeBuiltOutsideAWindowIsTestedWhole();
  return check_status();
}
