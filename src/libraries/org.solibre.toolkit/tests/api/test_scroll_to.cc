// Covers: toolkit-showcase R12
//
// `ScrollView::ScrollTo` through the public API: one `scroll-to` at the end of
// the turn naming the view and the widget, the last request of a turn winning,
// and a widget the view does not hold giving `kOutOfRange` with nothing sent.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <array>
#include <memory>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/scroll_view.h"
// jscpd:ignore-end

// The numbers are ids: the view is node 1, its column 2, and the labels 3, 4
// and 5.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Column;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::ScrollView;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

// A scroll view of a column of three labels.
struct Rig {
  Rig() {
    auto content =
        harness.MakeWindow().SetContent(std::make_unique<ScrollView>());
    Expect(content.has_value());
    view = &content->get();
    auto placed = view->SetContent(std::make_unique<Column>());
    Expect(placed.has_value());
    for (Label *&label : labels) {
      auto added = placed->get().Add(std::make_unique<Label>("Row"));
      Expect(added.has_value());
      label = &added->get();
    }
  }

  Harness harness;
  ScrollView *view = nullptr;
  std::array<Label *, 3> labels{};
};

void TestScrollToSendsTheViewAndTheTargetOnceAtTheTurnsEnd() {
  Rig rig;

  InTurns(rig.harness,
          {[] {},
           [&] { Expect(rig.view->ScrollTo(*rig.labels.at(2)).has_value()); }});

  const auto sent = SentOf<app::ScrollTo>(rig.harness.Platform());
  Expect(sent.size() == 1);
  Expect(sent.at(0).node == 1 && sent.at(0).target == 5);
}

void TestTheLastRequestOfATurnWins() {
  Rig rig;

  InTurns(rig.harness,
          {[] {},
           [&] {
             Expect(rig.view->ScrollTo(*rig.labels.at(0)).has_value());
             Expect(rig.view->ScrollTo(*rig.labels.at(1)).has_value());
           }});

  const auto sent = SentOf<app::ScrollTo>(rig.harness.Platform());
  Expect(sent.size() == 1 && sent.at(0).target == 4);
}

void TestAWidgetNotInTheViewIsRefusedAndNothingIsSent() {
  Rig rig;
  Label loose("Loose");

  InTurns(rig.harness,
          {[] {},
           [&] {
             Expect(Is(rig.view->ScrollTo(loose), Error::kOutOfRange));
             Expect(Is(rig.view->ScrollTo(*rig.view), Error::kOutOfRange));
           }});

  Expect(SentOf<app::ScrollTo>(rig.harness.Platform()).empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)

int main() {
  TestScrollToSendsTheViewAndTheTargetOnceAtTheTurnsEnd();
  TestTheLastRequestOfATurnWins();
  TestAWidgetNotInTheViewIsRefusedAndNothingIsSent();
  return check_status();
}
