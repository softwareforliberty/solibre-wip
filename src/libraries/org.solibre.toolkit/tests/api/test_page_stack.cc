// Covers: toolkit-showcase R11
//
// The page stack through the public API: 1 to 64 pages, the first shown unless
// set, the others hidden as a tab view's unselected tabs are, `SetShown`
// calling no handler and refusing a page it doesn't have.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/page_stack.h"
// jscpd:ignore-end

// The numbers are ids: the stack is node 1; each page is a column, with its
// content in it, so the pages are nodes 2, 4 and 6.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::PageStack;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
// jscpd:ignore-end

// Adds a label page for each of `names`.
void AddPages(PageStack &stack, const std::vector<const char *> &names) {
  for (const char *name : names) {
    Expect(stack.AddPage(std::make_unique<Label>(name)).has_value());
  }
}

bool Hidden(Harness &harness, std::size_t page) {
  return LastFor<app::SetBox>(harness.Platform(),
                              static_cast<std::uint32_t>(2 + 2 * page))
      .hidden;
}

void TestTheFirstPageIsShownAndTheOthersHidden() {
  Harness harness;
  auto &stack = ContentOf<PageStack>(harness);
  AddPages(stack, {"A", "B", "C"});

  Expect(harness.Run() == 1);

  Expect(stack.Shown() == 0 && stack.Size() == 3);
  Expect(!Hidden(harness, 0) && Hidden(harness, 1) && Hidden(harness, 2));
}

void TestSetShownShowsThatPageAndCallsNoHandler() {
  Harness harness;
  auto &stack = ContentOf<PageStack>(harness);
  AddPages(stack, {"A", "B", "C"});
  int heard = 0;
  stack.OnShown([&heard](std::size_t) { ++heard; });

  Expect(stack.SetShown(2).has_value());
  Expect(harness.Run() == 1);

  Expect(stack.Shown() == 2 && heard == 0);
  Expect(Hidden(harness, 0) && Hidden(harness, 1) && !Hidden(harness, 2));
}

void TestSetShownOfAMissingPageIsRefusedAndTheShownPageStays() {
  Harness harness;
  auto &stack = ContentOf<PageStack>(harness);
  AddPages(stack, {"A", "B"});

  Expect(Is(stack.SetShown(2), Error::kOutOfRange));

  Expect(stack.Shown() == 0);
}

void TestASixtyFifthPageIsRefused() {
  Harness harness;
  auto &stack = ContentOf<PageStack>(harness);
  for (std::size_t each = 0; each < 64; ++each) {
    Expect(stack.AddPage(std::make_unique<Label>("P")).has_value());
  }

  Expect(
      Is(stack.AddPage(std::make_unique<Label>("Extra")), Error::kOutOfRange));

  Expect(stack.Size() == 64);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheFirstPageIsShownAndTheOthersHidden();
  TestSetShownShowsThatPageAndCallsNoHandler();
  TestSetShownOfAMissingPageIsRefusedAndTheShownPageStays();
  TestASixtyFifthPageIsRefused();
  return check_status();
}
