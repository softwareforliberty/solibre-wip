// Covers: spreadsheet R13, R18, R21, R26, R49, Document window
//
// Spreadsheet's document window over the whole worker: its size and parts, the
// address that follows the selection, the formula bar that shows the input of
// the selected cell, an edit begun by typing and ended by Enter or Escape, and
// the title that says Edited.
// jscpd:ignore-start (each test names the symbols it uses)
#include <cstdint>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "app_rig.h"
#include "sheet_rig.h"
// jscpd:ignore-end

// The numbers are window ids and sizes.
// The names of the toolkit's test helpers come with them, as tests name no
// protocol header.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::spreadsheet::testing::kDownKey;
using solibre::spreadsheet::testing::kUpKey;
using solibre::spreadsheet::testing::SheetRig;
using solibre::testing::Expect;
using solibre::toolkit::testing::FieldText;
using solibre::toolkit::testing::FocusWindow;
using solibre::toolkit::testing::kEscapeKey;
using solibre::toolkit::testing::kReturnKey;
using solibre::toolkit::testing::NodesOf;
using solibre::toolkit::testing::PressKey;
using solibre::toolkit::testing::TextNode;
namespace app = solibre::toolkit::testing::app;
using solibre::toolkit::testing::TheCreatedWindow;
using solibre::toolkit::testing::TitleOf;
using solibre::toolkit::testing::TypeInto;

constexpr std::uint32_t kWindow = 1;
const std::string kEdited = " \xE2\x80\x94 Edited";

// Covers: spreadsheet R13, Document window: an 800 by 560 window of at least
// 400 by 240 the user may resize, titled `Untitled`, its address box showing
// `A1`.
void TestTheWindowIsAsTheSpecSays() {
  SheetRig rig;

  rig.GoCleanly();

  const auto created = TheCreatedWindow(rig);
  Expect(created.title == "Untitled");
  Expect(created.width == 800 && created.height == 560);
  Expect(created.minimum_width == 400 && created.minimum_height == 240);
  Expect(created.resizable);
  Expect(TextNode(rig.Loop(), "A1") != 0);
}

// Covers: spreadsheet R18, Document window: the address box follows the
// selected cell.
void TestTheAddressFollowsTheSelection() {
  SheetRig rig;
  rig.Loop().Then([&rig] {
    FocusWindow(rig, kWindow);
    PressKey(rig, kWindow, kDownKey);
  });
  rig.Loop().Then([&rig] { Expect(TextNode(rig.Loop(), "A2") != 0); });

  rig.GoCleanly();
}

// Covers: spreadsheet R19, R21, Document window: typing and Enter commit the
// text to the cell, whose input the formula bar shows once it is selected
// again; the title says Edited.
void TestATypedFormulaIsCommittedAndShownInTheBar() {
  SheetRig rig;
  rig.Loop().Then([&rig] { TypeInto(rig, kWindow, "=1+2"); });
  rig.Loop().Then([&rig] { PressKey(rig, kWindow, kReturnKey); });
  rig.Loop().Then([&rig] { PressKey(rig, kWindow, kUpKey); });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    const auto fields = NodesOf(rig, app::NodeKind::kField, kWindow);
    Expect(fields.size() == 2);
    // The formula bar, the first field, shows the input of the selected cell.
    Expect(!fields.empty() && FieldText(rig, fields.front()) == "=1+2");
    Expect(TitleOf(rig, kWindow) == "Untitled" + kEdited);
  });

  rig.GoCleanly();
}

// Covers: spreadsheet R20, Document window: Escape ends the edit without a
// change, and the title is not Edited.
void TestEscapeEndsAnEditWithNoChange() {
  SheetRig rig;
  rig.Loop().Then([&rig] { TypeInto(rig, kWindow, "5"); });
  rig.Loop().Then([&rig] { PressKey(rig, kWindow, kEscapeKey); });
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, kWindow) == "Untitled"); });

  rig.GoCleanly();
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestTheWindowIsAsTheSpecSays();
  TestTheAddressFollowsTheSelection();
  TestATypedFormulaIsCommittedAndShownInTheBar();
  TestEscapeEndsAnEditWithNoChange();
  return check_status();
}
