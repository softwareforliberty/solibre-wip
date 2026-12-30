// Covers: spreadsheet R13, R18, R19, R20, R21, Document window; toolkit-parts
// R54; adoption R16
//
// Spreadsheet's document window over the whole worker: its size and parts, the
// address that follows the selection, the formula bar that shows the input of
// the selected cell, an edit begun by typing and ended by Enter or Escape, and
// the title that says Edited.
// jscpd:ignore-start (each test names the symbols it uses)
#include <algorithm>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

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
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::FieldText;
using solibre::toolkit::testing::FocusAndClick;
using solibre::toolkit::testing::FocusWindow;
using solibre::toolkit::testing::kEscapeKey;
using solibre::toolkit::testing::kReturnKey;
using solibre::toolkit::testing::NodesOf;
using solibre::toolkit::testing::ParentOf;
using solibre::toolkit::testing::PressKey;
using solibre::toolkit::testing::PressUndoChord;
using solibre::toolkit::testing::TextNode;
namespace app = solibre::toolkit::testing::app;
using solibre::toolkit::testing::TheCreatedWindow;
using solibre::toolkit::testing::TitleOf;
using solibre::toolkit::testing::TypeInto;

constexpr std::uint32_t kWindow = 1;
constexpr solibre::display::SizeD kWindowSize{.width = 800, .height = 560};
const std::string kEdited = " \xE2\x80\x94 Edited";

// The nodes the app gave `text`, in the order it first did.
std::vector<std::uint32_t> TextNodes(const SheetRig &rig,
                                     const std::string &text) {
  std::vector<std::uint32_t> nodes;
  for (const auto &message : rig.Loop().Sent()) {
    const auto *set = std::get_if<app::SetText>(&message);
    if (set != nullptr && set->text == text &&
        std::ranges::find(nodes, set->node) == nodes.end()) {
      nodes.push_back(set->node);
    }
  }
  return nodes;
}

// The text the app last gave the formula bar, or the edit field.
std::string FieldGiven(const SheetRig &rig, bool bar) {
  const auto fields = NodesOf(rig, app::NodeKind::kField, kWindow);
  // The formula bar, the grid's cell editor, and the edit field.
  Expect(fields.size() == 3);
  return fields.size() == 3
             ? FieldText(rig, bar ? fields.front() : fields.back())
             : std::string();
}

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

// Covers: spreadsheet R18, toolkit-polish R35, Document window: the address
// box and the status bar's label follow the selected cell.
void TestTheAddressFollowsTheSelection() {
  SheetRig rig;
  rig.Loop().Then([&rig] {
    FocusWindow(rig, kWindow);
    PressKey(rig, kWindow, kDownKey);
  });
  rig.Loop().Then([&rig] { Expect(TextNodes(rig, "A2").size() == 2); });

  rig.GoCleanly();
}

// Covers: spreadsheet R19, Document window: typing and Enter commit the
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
    Expect(fields.size() == 3);
    // The formula bar, the first field, shows the input of the selected cell.
    Expect(!fields.empty() && FieldText(rig, fields.front()) == "=1+2");
    Expect(TitleOf(rig, kWindow) == "Untitled" + kEdited);
  });

  rig.GoCleanly();
}

// Covers: spreadsheet R21: each edit in the edit field shows in the formula
// bar, the text typed before the edit opened included.
void TestTheEditFieldsTextFollowsIntoTheFormulaBar() {
  SheetRig rig;
  rig.Loop().Then([&rig] { TypeInto(rig, kWindow, "=1"); });
  rig.Loop().Then([&rig] {
    // The text the app gave the bar is what the edit field holds.
    Expect(FieldGiven(rig, true) == "=1");
    TypeInto(rig, kWindow, "+2");
  });
  rig.Loop().Then([&rig] { Expect(FieldGiven(rig, true) == "=1+2"); });

  rig.GoCleanly();
}

// Commits `first` to the first cell, selects it again, and types `more` in the
// formula bar after clicking it.
void TypeInTheBarAfterCommitting(SheetRig &rig, const std::string &first,
                                 const std::string &more) {
  rig.Loop().Then([&rig, first] { TypeInto(rig, kWindow, first); });
  rig.Loop().Then([&rig] { PressKey(rig, kWindow, kReturnKey); });
  rig.Loop().Then([&rig] { PressKey(rig, kWindow, kUpKey); });
  rig.Loop().Then([&rig] {
    const auto fields = NodesOf(rig, app::NodeKind::kField, kWindow);
    Expect(fields.size() == 3);
    const auto layout = rig.Worker().Laid(
        rig.Loop().Mirror().Committed(kWindow)->tree, kWindowSize);
    FocusAndClick(rig.Worker(), BoxOf(layout, fields.front()), kWindow);
  });
  rig.Loop().Then([&rig, more] { TypeInto(rig, kWindow, more); });
}

// Covers: toolkit-parts R54 (R51), file-tracking R40: the edit field is kept
// out of the window's undo stack and has one of its own: Super+Z in it undoes
// the typing, and the formula bar follows.
void TestSuperZInTheEditFieldUndoesTheTypingAndTheBarFollows() {
  SheetRig rig;
  TypeInTheBarAfterCommitting(rig, "=1", "+2");
  rig.Loop().Then([&rig] {
    Expect(FieldGiven(rig, false) == "=1+2");
    PressUndoChord(rig, kWindow);
  });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    Expect(FieldGiven(rig, true) == "=1");
    Expect(FieldGiven(rig, false) == "=1");
  });

  rig.GoCleanly();
}

// Covers: spreadsheet R21: each edit in the formula bar shows in the edit
// field.
void TestTheFormulaBarsTextFollowsIntoTheEditField() {
  SheetRig rig;
  TypeInTheBarAfterCommitting(rig, "=1", "+2");
  rig.Loop().Then([&rig] {
    // What the user typed in the bar is what the app gave the edit field.
    Expect(FieldGiven(rig, false) == "=1+2");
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

// Covers: adoption R16, spreadsheet Document window: the address box and the
// formula bar are the toolkit's toolbar, 40 high with no edge line: the box
// 64 wide at the toolbar's padding, the bar after a gap of 8 and growing to
// the padding at the other end, and the grid starting right under it.
void TestTheAddressBoxAndTheFormulaBarAreAToolbar() {
  SheetRig rig;
  rig.GoCleanly();

  const auto layout = rig.Worker().Laid(
      rig.Loop().Mirror().Committed(kWindow)->tree, kWindowSize);
  const auto fields = NodesOf(rig, app::NodeKind::kField, kWindow);
  const auto grids = NodesOf(rig, app::NodeKind::kGrid, kWindow);
  Expect(fields.size() == 3 && grids.size() == 1);
  const auto address = BoxOf(layout, TextNodes(rig, "A1").front());
  const auto bar = BoxOf(layout, fields.front());
  const auto grid = BoxOf(layout, grids.front());
  constexpr double kToolbarHeight = 40;
  constexpr double kPadding = 8;
  Expect(address.x == kPadding && address.width == 64);
  Expect(bar.x == address.x + address.width + kPadding);
  Expect(bar.x + bar.width == kWindowSize.width - kPadding);
  Expect(address.y >= 0 && bar.y >= 0);
  Expect(address.y + address.height <= kToolbarHeight);
  Expect(bar.y + bar.height <= kToolbarHeight);
  Expect(grid.y == kToolbarHeight);
}

// Covers: toolkit-polish R35, Q1: the window ends in a small full-width bar
// below the grid, holding one label at its leading edge that shows the
// selected cell's address beside the toolbar's address box.
void TestTheStatusBarShowsTheAddressBelowTheGrid() {
  SheetRig rig;
  rig.GoCleanly();

  const auto labels = TextNodes(rig, "A1");
  Expect(labels.size() == 2);
  if (labels.size() != 2) {
    return;
  }
  const auto layout = rig.Worker().Laid(
      rig.Loop().Mirror().Committed(kWindow)->tree, kWindowSize);
  const auto grids = NodesOf(rig, app::NodeKind::kGrid, kWindow);
  Expect(grids.size() == 1);
  const auto grid = BoxOf(layout, grids.front());
  const auto label = BoxOf(layout, labels.back());
  constexpr double kSmallBar = 22;
  constexpr double kPadding = 8;
  Expect(label.y >= grid.y + grid.height);
  Expect(label.y + label.height <= kWindowSize.height);
  Expect(label.x == kPadding);
  std::uint32_t above = labels.back();
  bool in_small_bar = false;
  for (int step = 0; step < 4 && above != 0; ++step) {
    const auto box = BoxOf(layout, above);
    in_small_bar = in_small_bar ||
                   (box.height == kSmallBar && box.width == kWindowSize.width);
    above = ParentOf(rig.Loop(), above);
  }
  Expect(in_small_bar);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestTheWindowIsAsTheSpecSays();
  TestTheAddressFollowsTheSelection();
  TestTheStatusBarShowsTheAddressBelowTheGrid();
  TestATypedFormulaIsCommittedAndShownInTheBar();
  TestTheEditFieldsTextFollowsIntoTheFormulaBar();
  TestSuperZInTheEditFieldUndoesTheTypingAndTheBarFollows();
  TestTheFormulaBarsTextFollowsIntoTheEditField();
  TestEscapeEndsAnEditWithNoChange();
  TestTheAddressBoxAndTheFormulaBarAreAToolbar();
  return check_status();
}
