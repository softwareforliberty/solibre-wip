// Covers: spreadsheet R46, Reference cases (`sheet window`)
//
// The document window over the whole scene worker: an edited window editing a
// formula, the edit field over its cell, matches its reference, and the boxes
// of the cells and the formula bar, as the smoke test clicks them, are written
// by name.
// jscpd:ignore-start (each test names the symbols it uses)
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

#include <solibre/toolkit/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "app_rig.h"
#include "reference.h"
#include "sheet_rig.h"
// jscpd:ignore-end

// The numbers are the window's size in units and the screen's scale.
// The names of the toolkit's test helpers come with them, as tests name no
// protocol header.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::SizeD;
using solibre::display::testing::BoxFileLine;
using solibre::display::testing::FolderToWrite;
using solibre::display::testing::MatchesReference;
using solibre::spreadsheet::testing::SheetRig;
using solibre::testing::Expect;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::GridCellBox;
using solibre::toolkit::testing::kReturnKey;
using solibre::toolkit::testing::NodesOf;
using solibre::toolkit::testing::PressKey;
using solibre::toolkit::testing::TypeInto;
namespace app = solibre::toolkit::testing::app;

constexpr std::uint32_t kWindow = 1;
constexpr SizeD kWindowSize{800, 560};

// Commits `5` to the first cell, which edits the document, then types a
// formula into the cell below, which opens the edit field over it.
void EditAFormula(SheetRig &rig) {
  rig.Loop().Then([&rig] { TypeInto(rig, kWindow, "5"); });
  rig.Loop().Then([&rig] { PressKey(rig, kWindow, kReturnKey); });
  rig.Loop().Then([&rig] { TypeInto(rig, kWindow, "=SUM(A1:A3)"); });
  rig.Loop().Then([] {});
}

// Covers: spreadsheet R46, Reference cases: an edited window with a committed
// cell, editing a formula matches its reference.
void TestTheSheetWindowMatchesItsReference() {
  SheetRig rig;
  EditAFormula(rig);

  rig.GoCleanly();

  Expect(MatchesReference("sheet-window", rig.Worker().Frame(kWindow)));
}

// Covers: spreadsheet R46, Smoke test (sheet-boxes.txt): the boxes of `A1`,
// `A2`, `A3` and the formula bar in the window, in screen pixels at scale 2
// from the window's content box, are written by name and have a size.
void TestTheSmokeTestsBoxesAreTheCellsAndTheBar() {
  SheetRig rig(solibre::toolkit::HeapMemory(), 2);

  rig.GoCleanly();

  std::string wanted;
  const auto add = [&wanted](const std::string &name,
                             const solibre::display::RectF &box) {
    const auto placed = solibre::display::RoundOut(
        {box.x * 2, box.y * 2, box.width * 2, box.height * 2});
    Expect(placed.width > 0 && placed.height > 0);
    wanted +=
        BoxFileLine(name, placed.x, placed.y, placed.width, placed.height);
  };
  for (std::uint32_t row = 0; row < 3; ++row) {
    add("A" + std::to_string(row + 1),
        GridCellBox(rig, kWindow, kWindowSize, row, 0));
  }
  const auto fields = NodesOf(rig, app::NodeKind::kField, kWindow);
  Expect(!fields.empty());
  if (!fields.empty()) {
    const auto layout = rig.Worker().Laid(
        rig.Loop().Mirror().Committed(kWindow)->tree, kWindowSize);
    add("bar", BoxOf(layout, fields.front()));
  }
  // jscpd:ignore-start (the same write-or-compare tail as every boxes file's
  // test)
  if (const std::optional<std::string> folder = FolderToWrite()) {
    std::ofstream(*folder + "/sheet-boxes.txt") << wanted;
    return;
  }
  std::ifstream file("tests/smoke/references/sheet-boxes.txt");
  const std::string held((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
  Expect(held == wanted);
  // jscpd:ignore-end
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestTheSheetWindowMatchesItsReference();
  TestTheSmokeTestsBoxesAreTheCellsAndTheBar();
  return check_status();
}
