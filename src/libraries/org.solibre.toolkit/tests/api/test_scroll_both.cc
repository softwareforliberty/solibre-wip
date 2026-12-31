// Covers: canvas-slider R20, R23
//
// `ScrollView::SetAxes` and `SetKeepsCenter` through the public API: what the
// view is sent after each.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <memory>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/scroll_view.h"
// jscpd:ignore-end

// The number is an id: the view is node 1.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::ScrollAxes;
using solibre::toolkit::ScrollView;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

void TestAViewsAxesAndCenteringAreSentAsSet() {
  Harness harness;
  auto content =
      harness.MakeWindow().SetContent(std::make_unique<ScrollView>());
  Expect(content.has_value());
  ScrollView &view = content->get();

  InTurns(harness, {[] {},
                    [&] {
                      Expect(view.SetAxes(ScrollAxes::kBoth).has_value());
                      Expect(view.SetKeepsCenter(true).has_value());
                    },
                    [&] {
                      Expect(view.SetAxes(ScrollAxes::kVertical).has_value());
                      Expect(view.SetKeepsCenter(false).has_value());
                    }});

  const auto sent = SentOf<app::SetScroll>(harness.Platform());
  Expect(sent.size() == 3);
  if (sent.size() != 3) {
    return;
  }
  Expect(sent.at(0).axes == app::ScrollAxes::kVertical &&
         !sent.at(0).keep_center);
  Expect(sent.at(1).node == 1 && sent.at(1).axes == app::ScrollAxes::kBoth &&
         sent.at(1).keep_center);
  Expect(sent.at(2).axes == app::ScrollAxes::kVertical &&
         !sent.at(2).keep_center);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAViewsAxesAndCenteringAreSentAsSet();
  return check_status();
}
