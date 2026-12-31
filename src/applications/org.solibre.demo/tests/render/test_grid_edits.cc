// Covers: grid-cell-editor R12
//
// The demo grid's edits against the toolkit's fake worker: F2 and a press of
// count 2 open an edit holding the cell's shown text, typing opens one holding
// the typed text, a commit sets the cell (joined with the shown text after
// input, cut at 256 bytes, a number or else text, an empty one clearing it),
// Escape leaves it, and BackSpace with nothing open clears it.
// jscpd:ignore-start (a test names the headers and symbols it uses)
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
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
using solibre::toolkit::testing::KeyOn;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::PressOnTheFirstCell;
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

  // F2 opens an edit and Enter commits it; the one cell set it made, as
  // `OnlySet`.
  [[nodiscard]] std::optional<app::SetCells> CommitAnEdit() {
    Run({Messages(KeyOn(kGrid, kF2, "")),
         Messages(KeyOn(kCellEditor, kEnter, "\r"))});
    return OnlySet();
  }

  // The test fails unless an edit of the cell editor opened holding `text`.
  void ExpectAnEditHolding(const std::string &text, std::size_t opens_count) {
    const auto opens = Opens();
    Expect(opens.size() == opens_count && opens.at(0).field == kCellEditor);
    Expect(EditorText() == text);
  }

  // The one cell set the app sent after the seed's, the test failing for any
  // other number of sets or cells; none then.
  [[nodiscard]] std::optional<app::SetCells> OnlySet() {
    const auto sets = Sets();
    Expect(sets.size() == 1 && sets.at(0).cells.size() == 1);
    if (sets.empty() || sets.at(0).cells.empty()) {
      return std::nullopt;
    }
    return sets.at(0);
  }

 private:
  Harness harness_;
  Column &column_ = ContentOf<Column>(harness_);
  Grid &grid_ =
      column_.Add(std::make_unique<Grid>(harness_.App())).value().get();
  std::shared_ptr<DemoGridCells> cells_;
};

// Covers: grid-cell-editor R12: F2 opens an edit over the cell holding its
// shown text.
void TestF2OpensAnEditHoldingTheShownText() {
  DemoSheet sheet("7");

  sheet.Run({Messages(KeyOn(kGrid, kF2, ""))});

  sheet.ExpectAnEditHolding("7", 1);
}

// Covers: grid-cell-editor R12: a press of count 2, two within 500 ms, opens an
// edit holding the shown text.
void TestAPressOfCount2OpensAnEditHoldingTheShownText() {
  DemoSheet sheet("7");

  sheet.Run({Messages(PressOnTheFirstCell(kGrid, 0),
                      PressOnTheFirstCell(kGrid, 100))});

  sheet.ExpectAnEditHolding("7", 1);
}

// Covers: grid-cell-editor R12: typing on a cell opens an edit holding the
// typed text, not the shown text.
void TestTypingOpensAnEditHoldingTheTypedText() {
  DemoSheet sheet("7");

  sheet.Run({Messages(KeyOn(kGrid, kLetter, "x"))});

  sheet.ExpectAnEditHolding("x", 1);
}

// Covers: grid-cell-editor R12: a commit sets the cell to the committed text,
// as a number when it is one.
void TestACommitSetsTheCellAsANumber() {
  DemoSheet sheet("7");

  const auto set = sheet.CommitAnEdit();
  if (!set) {
    return;
  }
  Expect(set->texts == "7");
  Expect(set->cells.at(0).kind == app::CellKind::kNumber);
}

// Covers: grid-cell-editor R12: a text that is no number is set as text.
void TestACommitOfATextSetsTheCellAsText() {
  DemoSheet sheet("abc");

  const auto set = sheet.CommitAnEdit();
  if (!set) {
    return;
  }
  Expect(set->texts == "abc");
  Expect(set->cells.at(0).kind == app::CellKind::kStart);
}

// Covers: grid-cell-editor R12: a commit of nothing clears the cell.
void TestACommitOfNothingClearsTheCell() {
  DemoSheet sheet("");

  const auto set = sheet.CommitAnEdit();
  if (!set) {
    return;
  }
  Expect(set->cells.at(0).bytes == 0);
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

  const auto set = sheet.OnlySet();
  if (!set) {
    return;
  }
  Expect(set->cells.at(0).bytes == 0);
}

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
