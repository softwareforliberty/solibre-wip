// Covers: file-tracking R28, R33
//
// Spreadsheet's document read again while its window is shown: the sheet is
// swapped in whole or not at all, the grid told of each cell that changed,
// the undo stack left as it was, and the window's first answer told to the
// framework once.
// jscpd:ignore-start (each test names the symbols it uses)
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <string>
#include <utility>

#include <solibre/app-framework/document_files.h>
#include <solibre/memory/memory.h>
#include <solibre/toolkit/window.h>
#include <solibre/undo/undo_stack.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "../../../../libraries/org.solibre.app-framework/tests/support/documents_rig.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "core/csv.h"
#include "core/sheet.h"
#include "core/sheet_session.h"
#include "sheet_document.h"
#include "sheet_window.h"
// jscpd:ignore-end

// The numbers are ids, rows and columns.
// The names of the toolkit's test helpers come with them, as tests name no
// protocol header.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::spreadsheet::SheetDocument;
using solibre::testing::Expect;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;

// The bytes a file of `text` gives, as the controller reads one.
solibre::appframework::FileBytes BytesOf(const std::string &text) {
  solibre::appframework::testing::FakeFiles files;
  files.contents["/a/file.csv"] = text;
  auto read = files.Read("/a/file.csv");
  Expect(read.has_value());
  return *std::move(read);
}

// Every cell the app set the grid to, by row and column, the last text of
// each, from the sets in the order they went.
std::map<std::pair<std::uint32_t, std::uint32_t>, std::string> CellsSent(
    Harness &harness) {
  std::map<std::pair<std::uint32_t, std::uint32_t>, std::string> cells;
  for (const auto &set : SentOf<app::SetCells>(harness.Platform())) {
    std::size_t at = 0;
    for (const auto &cell : set.cells) {
      cells[{cell.row, cell.column}] = set.texts.substr(at, cell.bytes);
      at += cell.bytes;
    }
  }
  return cells;
}

// Reads `text` into `document` and shows it.
void ReadAndShow(SheetDocument &document, const std::string &text) {
  Expect(document.Read(BytesOf(text)).has_value());
  Expect(document.Show("t").has_value());
}

// The node of the grid of a shown document, which a first run shows.
std::uint32_t GridNode() {
  Harness harness;
  SheetDocument document(harness.App(), solibre::memory::HeapMemory());
  ReadAndShow(document, "1\r\n");
  Expect(harness.Run() == 1);
  const auto grids = SentOf<app::SetGrid>(harness.Platform());
  Expect(grids.size() == 1);
  return grids.front().node;
}

// Shows a document of `first`, reads `second` into it in the first turn of
// the loop, and gives what `Read` said; the worker then holds the cells.
// Whether `Read` took the second, and the cells the grid was last set to.
using Outcome =
    std::pair<bool,
              std::map<std::pair<std::uint32_t, std::uint32_t>, std::string>>;

Outcome RereadShown(const std::string &first, const std::string &second) {
  const std::uint32_t grid = GridNode();
  Harness harness;
  SheetDocument document(harness.App(), solibre::memory::HeapMemory());
  ReadAndShow(document, first);
  bool taken = false;
  harness.App().Post(
      [&] { taken = document.Read(BytesOf(second)).has_value(); });
  Expect(harness.Run({Messages(app::CellsSet{.window = 1, .node = grid}),
                      Messages()}) == 1);
  return {taken, CellsSent(harness)};
}

// Covers: file-tracking R33: a read of a shown sheet gives its cells to the
// grid, the cells the file no longer has emptied.
void TestAReadOfAShownSheetReplacesItsCells() {
  const auto [taken, cells] = RereadShown("1,2\r\n", "9\r\n");

  Expect(taken);
  Expect(cells.at({0, 0}) == "9");
  Expect(cells.at({0, 1}).empty());
}

// Covers: file-tracking R33: it pushes no step and removes none, and the
// clean mark is the framework's to move.
void TestAReadOfAShownSheetLeavesTheUndoStackAsItWas() {
  Harness harness;
  SheetDocument document(harness.App(), solibre::memory::HeapMemory());
  ReadAndShow(document, "1\r\n");
  // A step the stack already holds, as an edit of a cell leaves.
  bool held = false;
  bool kept = false;
  harness.App().Post([&] {
    solibre::undo::UndoStack &stack = document.UndoStack();
    Expect(stack
               .Register("Typing",
                         [] { return solibre::undo::UndoResult::kNothing; })
               .has_value());
    stack.EndTurn();
    held = stack.CanUndo() && !stack.IsClean();
    Expect(document.Read(BytesOf("2\r\n")).has_value());
    kept = stack.CanUndo() && !stack.IsClean() && stack.UndoName() == "Typing";
  });

  Expect(harness.Run({Messages()}) == 1);

  Expect(held);
  Expect(kept);
}

// Covers: file-tracking R33: a read that can't be held leaves the sheet and
// the grid as they were.
void TestAReadTheSheetCannotHoldLeavesTheSheetAsItWas() {
  solibre::testing::FailingMemory memory;
  Harness harness;
  SheetDocument document(harness.App(), memory);
  ReadAndShow(document, "1,2\r\n");
  std::expected<void, solibre::appframework::Refusal> result;
  harness.App().Post([&] {
    memory.FailFrom(0);
    result = document.Read(BytesOf("9\r\n"));
    memory.FailFrom(-1);
  });

  Expect(harness.Run({Messages()}) == 1);

  Expect(!result.has_value());
  const auto cells = CellsSent(harness);
  Expect(cells.at({0, 0}) == "1");
  Expect(cells.at({0, 1}) == "2");
}

// Covers: file-tracking R33: the window tells its owner once that the grid
// holds its first cells, and no more when later cells are held.
void TestTheWindowsFirstHeldAnswerIsToldOnce() {
  struct NoSteps final : solibre::spreadsheet::StepSink {
    solibre::spreadsheet::PreparedChange *Keep(
        solibre::spreadsheet::PreparedChange & /*change*/,
        solibre::spreadsheet::StepKind /*kind*/,
        solibre::spreadsheet::Address /*cell*/) override {
      return nullptr;
    }
  };
  const std::uint32_t grid = GridNode();
  Harness harness;
  NoSteps steps;
  auto sheet =
      solibre::spreadsheet::Sheet::Create(solibre::memory::HeapMemory());
  Expect(sheet.has_value());
  solibre::spreadsheet::SheetSession session(
      std::move(*sheet), solibre::memory::HeapMemory(), steps);
  auto records =
      solibre::spreadsheet::ReadCsv("1\r\n", solibre::memory::HeapMemory());
  Expect(records.has_value());
  Expect(session.Load(records->fields()).has_value());
  int held = 0;
  solibre::spreadsheet::SheetWindow::Handlers handlers;
  handlers.on_held = [&held] { ++held; };
  solibre::spreadsheet::SheetWindow window(harness.App(), session,
                                           std::move(handlers));
  Expect(window.Show("t").has_value());

  Expect(harness.Run({Messages(app::CellsSet{.window = 1, .node = grid}),
                      Messages(app::CellsSet{.window = 1, .node = grid})}) ==
         1);

  Expect(held == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestAReadOfAShownSheetReplacesItsCells();
  TestAReadOfAShownSheetLeavesTheUndoStackAsItWas();
  TestAReadTheSheetCannotHoldLeavesTheSheetAsItWas();
  TestTheWindowsFirstHeldAnswerIsToldOnce();
  return check_status();
}
