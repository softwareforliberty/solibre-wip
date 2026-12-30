// Covers: grid-cell-editor R12
//
// The demo grid's edits against the toolkit's fake worker: F2 and a press of
// count 2 open an edit holding the cell's shown text, typing opens one holding
// the typed text, a commit sets the cell (joined with the shown text after
// input, cut at 256 bytes, a number or else text, an empty one clearing it),
// Escape leaves it, and BackSpace with nothing open clears it.
// jscpd:ignore-start (a test names the headers and symbols it uses)
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "pages/grid_edits.h"
#include "protocol/app.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/grid.h"
#include "solibre/toolkit/types.h"

namespace {

namespace app = solibre::display::protocol::app;
using solibre::demo::CommittedText;
using solibre::demo::DemoGridCells;
using solibre::demo::WatchGridEdits;
using solibre::testing::Expect;
using solibre::toolkit::CellKind;
using solibre::toolkit::Column;
using solibre::toolkit::Grid;
using solibre::toolkit::testing::Batch;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

// The column is node 1, the grid 2 and its cell editor 3.
constexpr std::uint32_t kGrid = 2;
constexpr std::uint32_t kCellEditor = 3;
constexpr std::uint32_t kF2 = 0xffbf;
constexpr std::uint32_t kEnter = 0xff0d;
constexpr std::uint32_t kEscape = 0xff1b;
constexpr std::uint32_t kBackSpace = 0xff08;
constexpr std::uint32_t kLetter = 'x';

// jscpd:ignore-start (a test names what it sets up, and the toolkit's tests
// have the same rig)
// A grid of 10 by 10 whose cell 0, 0 shows `first`, watched by the demo.
class DemoSheet {
 public:
  explicit DemoSheet(const std::string &first)
      : cells_(std::make_shared<DemoGridCells>()) {
    Expect(grid_.SetSize(10, 10).has_value());
    // A cell the tests leave alone is the seed's group on its own.
    Expect(grid_.SetCell(9, 9, "1", CellKind::kNumber).has_value());
    if (!first.empty()) {
      Expect(grid_.SetCell(0, 0, first, CellKind::kStart).has_value());
      cells_->Set(0, 0, first);
    }
    WatchGridEdits(grid_, cells_);
  }

  // The nodes are announced first, then the worker holds the cells, then
  // each of `input` comes in a turn of its own.
  void Run(std::vector<Batch> input) {
    input.insert(input.begin(),
                 Messages(app::CellsSet{.window = 1, .node = kGrid}));
    Expect(harness_.Run(input) == 1);
  }

  // What the app last gave the cell editor to hold.
  [[nodiscard]] std::string EditorText() {
    return LastFor<app::SetFieldText>(harness_.Platform(), kCellEditor).text;
  }

  [[nodiscard]] std::vector<app::OpenEdit> Opens() {
    return SentOf<app::OpenEdit>(harness_.Platform());
  }

  // The cell sets the app sent after the seed's, in order.
  [[nodiscard]] std::vector<app::SetCells> Sets() {
    auto sets = SentOf<app::SetCells>(harness_.Platform());
    if (!sets.empty()) {
      sets.erase(sets.begin());
    }
    return sets;
  }

 private:
  Harness harness_;
  Column &column_ = ContentOf<Column>(harness_);
  Grid &grid_ =
      column_.Add(std::make_unique<Grid>(harness_.App())).value().get();
  std::shared_ptr<DemoGridCells> cells_;
};

app::Key KeyOn(std::uint32_t node, std::uint32_t keysym, std::string text) {
  return app::Key{.window = 1,
                  .keysym = keysym,
                  .text = std::move(text),
                  .pressed = true,
                  .repeat = false,
                  .modifiers = 0,
                  .focus = static_cast<std::int32_t>(node),
                  .time = 0};
}

// The worker's report of a press on the grid's cell 0, 0 at `time`
// milliseconds; the toolkit counts presses from their times.
app::GridPointer PressOnTheFirstCell(std::uint64_t time) {
  return app::GridPointer{.window = 1,
                          .node = kGrid,
                          .row = 0,
                          .column = 0,
                          .header = false,
                          .count = 1,
                          .modifiers = 0,
                          .time = time};
}

// Covers: grid-cell-editor R12: F2 opens an edit over the cell holding its
// shown text.
void TestF2OpensAnEditHoldingTheShownText() {
  DemoSheet sheet("7");

  sheet.Run({Messages(KeyOn(kGrid, kF2, ""))});

  Expect(sheet.Opens().size() == 1 && sheet.Opens().at(0).field == kCellEditor);
  Expect(sheet.EditorText() == "7");
}

// Covers: grid-cell-editor R12: a press of count 2, two within 500 ms, opens an
// edit holding the shown text.
void TestAPressOfCount2OpensAnEditHoldingTheShownText() {
  DemoSheet sheet("7");

  sheet.Run({Messages(PressOnTheFirstCell(0), PressOnTheFirstCell(100))});

  Expect(sheet.Opens().size() == 1 && sheet.Opens().at(0).field == kCellEditor);
  Expect(sheet.EditorText() == "7");
}

// Covers: grid-cell-editor R12: typing on a cell opens an edit holding the
// typed text, not the shown text.
void TestTypingOpensAnEditHoldingTheTypedText() {
  DemoSheet sheet("7");

  sheet.Run({Messages(KeyOn(kGrid, kLetter, "x"))});

  Expect(!sheet.Opens().empty() && sheet.Opens().at(0).field == kCellEditor);
  Expect(sheet.EditorText() == "x");
}

// Covers: grid-cell-editor R12: a commit sets the cell to the committed text,
// as a number when it is one.
void TestACommitSetsTheCellAsANumber() {
  DemoSheet sheet("7");

  sheet.Run({Messages(KeyOn(kGrid, kF2, "")),
             Messages(KeyOn(kCellEditor, kEnter, "\r"))});

  const auto sets = sheet.Sets();
  Expect(sets.size() == 1 && sets.at(0).cells.size() == 1);
  if (sets.empty() || sets.at(0).cells.empty()) {
    return;
  }
  Expect(sets.at(0).texts == "7");
  Expect(sets.at(0).cells.at(0).kind == app::CellKind::kNumber);
}

// Covers: grid-cell-editor R12: a text that is no number is set as text.
void TestACommitOfATextSetsTheCellAsText() {
  DemoSheet sheet("abc");

  sheet.Run({Messages(KeyOn(kGrid, kF2, "")),
             Messages(KeyOn(kCellEditor, kEnter, "\r"))});

  const auto sets = sheet.Sets();
  Expect(sets.size() == 1 && sets.at(0).cells.size() == 1);
  if (sets.empty() || sets.at(0).cells.empty()) {
    return;
  }
  Expect(sets.at(0).texts == "abc");
  Expect(sets.at(0).cells.at(0).kind == app::CellKind::kStart);
}

// Covers: grid-cell-editor R12: a commit of nothing clears the cell.
void TestACommitOfNothingClearsTheCell() {
  DemoSheet sheet("");

  sheet.Run({Messages(KeyOn(kGrid, kF2, "")),
             Messages(KeyOn(kCellEditor, kEnter, "\r"))});

  const auto sets = sheet.Sets();
  Expect(sets.size() == 1 && sets.at(0).cells.size() == 1);
  if (sets.empty() || sets.at(0).cells.empty()) {
    return;
  }
  Expect(sets.at(0).cells.at(0).bytes == 0);
}

// Covers: grid-cell-editor R12: a commit with `after_input` sets the cell's
// shown text followed by the commit's text, and one without sets its text
// alone. The demo opens every edit as it starts, so no edit reaches a commit
// before it opens: the rule is checked on its own.
void TestACommitAfterInputJoinsTheShownTextAndTheInput() {
  Expect(CommittedText("7", {.text = "5", .after_input = true}) == "75");
  Expect(CommittedText("7", {.text = "5", .after_input = false}) == "5");
}

// Covers: grid-cell-editor R12: the text is cut at 256 bytes on a character
// boundary.
void TestACommitIsCutAt256BytesOnACharacterBoundary() {
  // 255 bytes, then a two byte character that would end at 257.
  DemoSheet sheet(std::string(255, 'a'));

  sheet.Run({Messages(KeyOn(kGrid, kF2, "")),
             Messages(KeyOn(kGrid, kLetter, "\xc3\xa9")),
             Messages(KeyOn(kGrid, kEnter, "\r"))});

  const auto sets = sheet.Sets();
  Expect(!sets.empty());
  Expect(!sets.empty() && sets.back().texts == std::string(255, 'a'));
}

// Covers: grid-cell-editor R12: Escape cancels the edit and leaves the cell.
void TestEscapeLeavesTheCell() {
  DemoSheet sheet("7");

  sheet.Run({Messages(KeyOn(kGrid, kF2, "")),
             Messages(KeyOn(kCellEditor, kEscape, ""))});

  Expect(sheet.Sets().empty());
}

// Covers: grid-cell-editor R12: BackSpace with no edit open clears the cell.
void TestBackSpaceWithNothingOpenClearsTheCell() {
  DemoSheet sheet("7");

  sheet.Run({Messages(KeyOn(kGrid, kBackSpace, ""))});

  const auto sets = sheet.Sets();
  Expect(sets.size() == 1 && sets.at(0).cells.size() == 1);
  if (sets.empty() || sets.at(0).cells.empty()) {
    return;
  }
  Expect(sets.at(0).cells.at(0).bytes == 0);
}

// jscpd:ignore-end

}  // namespace

int main() {
  TestF2OpensAnEditHoldingTheShownText();
  TestAPressOfCount2OpensAnEditHoldingTheShownText();
  TestTypingOpensAnEditHoldingTheTypedText();
  TestACommitSetsTheCellAsANumber();
  TestACommitOfATextSetsTheCellAsText();
  TestACommitOfNothingClearsTheCell();
  TestACommitAfterInputJoinsTheShownTextAndTheInput();
  TestACommitIsCutAt256BytesOnACharacterBoundary();
  TestEscapeLeavesTheCell();
  TestBackSpaceWithNothingOpenClearsTheCell();
  return check_status();
}
