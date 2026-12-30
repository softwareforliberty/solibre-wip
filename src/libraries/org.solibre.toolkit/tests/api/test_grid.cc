// Covers: spreadsheet R33, R34, R49
//
// The grid through the public API: its default look, size and bounds, each
// call's errors, the cells it sends as groups of `set-cells` in the turn's
// transaction, one group outstanding at a time and sent again when refused or
// in a new session, and each handler given the cell its event happened on.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "api/core_access.h"
#include "core/grid_editor.h"
#include "core/node_state.h"
#include "edit_field.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "scene/grid_geometry.h"
#include "scene/grid_keys.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/grid.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/text_field.h"
#include "solibre/toolkit/types.h"

// The numbers are ids, cells and serials: the column is node 1, the grid 2,
// its cell editor 3 and the linked field 4.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Cell;
using solibre::toolkit::CellKind;
using solibre::toolkit::Column;
using solibre::toolkit::EditPlace;
using solibre::toolkit::Error;
using solibre::toolkit::Grid;
using solibre::toolkit::GridCommit;
using solibre::toolkit::Label;
using solibre::toolkit::TextField;
using solibre::toolkit::detail::CoreAccess;
// jscpd:ignore-end
// jscpd:ignore-start (each file names the harness symbols it uses)
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

constexpr std::uint32_t kGrid = 2;
constexpr std::uint32_t kCellEditor = 3;
constexpr std::uint32_t kLinkedField = 4;

// A window holding a column of the grid and a linked field, which the tests
// reach.
struct Sheet {
  Harness harness;
  Column &column = ContentOf<Column>(harness);
  Grid &grid = column.Add(std::make_unique<Grid>(harness.App())).value().get();
  TextField &linked = column.Add(std::make_unique<TextField>()).value().get();
};

// The worker's report of a Down key on the focused grid, which the grid's own
// input takes as a selection move.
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

app::Key KeyOnTheGrid(std::uint32_t keysym, std::string text) {
  return KeyOn(kGrid, keysym, std::move(text));
}

app::Key DownKey() {
  constexpr std::uint32_t kDown = 0xff54;
  return KeyOnTheGrid(kDown, "");
}

// The worker's report of a press of count 1 on `node`, a node of the grid.
app::GridPointer PressOn(std::uint32_t node) {
  return app::GridPointer{.window = 1,
                          .node = node,
                          .row = 0,
                          .column = 0,
                          .header = false,
                          .count = 1,
                          .modifiers = 0,
                          .time = 0};
}

void TestAGridIsOneByOneWithItsDefaultLookAndRole() {
  Sheet sheet;

  Expect(sheet.harness.Run() == 1);

  const auto adds = SentOf<app::NodeAdd>(sheet.harness.Platform());
  Expect(adds.at(1).node == kGrid && adds.at(1).kind == app::NodeKind::kGrid);
  const auto set = LastFor<app::SetGrid>(sheet.harness.Platform(), kGrid);
  Expect(set.item.role == "grid");
  Expect(set.rows == 1 && set.columns == 1);
  Expect(set.item.enabled && set.linked_field == -1);
  Expect(sheet.grid.Selected() == Cell{.row = 0, .column = 0});
}

// Covers: toolkit-polish R21, R24: a grid asks the display to use its inner
// selection as its focus indicator.
void TestAGridAsksForItsSelectionAsItsFocusIndicator() {
  Sheet sheet;

  Expect(sheet.harness.Run() == 1);

  const auto set = LastFor<app::SetGrid>(sheet.harness.Platform(), kGrid);
  Expect(set.item.selection_focus);
}

void TestTheSizeIsOneToAMillionRowsAndOneTo1024Columns() {
  Sheet sheet;
  Expect(Is(sheet.grid.SetSize(0, 1), Error::kOutOfRange));
  Expect(Is(sheet.grid.SetSize(1, 0), Error::kOutOfRange));
  Expect(Is(sheet.grid.SetSize(1000001, 1), Error::kOutOfRange));
  Expect(Is(sheet.grid.SetSize(1, 1025), Error::kOutOfRange));
  Expect(sheet.grid.SetSize(1000000, 1024).has_value());
  Expect(sheet.grid.SetSize(1, 1).has_value());
  Expect(sheet.grid.SetSize(1000, 26).has_value());

  Expect(sheet.harness.Run() == 1);

  const auto set = LastFor<app::SetGrid>(sheet.harness.Platform(), kGrid);
  Expect(set.rows == 1000 && set.columns == 26);
}

void TestASmallerSizeDropsTheCellsPastItAndMovesTheSelection() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(100, 100).has_value());
  Expect(sheet.grid.SetCell(50, 2, "far", CellKind::kStart).has_value());
  Expect(sheet.grid.SetCell(1, 1, "near", CellKind::kStart).has_value());
  Expect(sheet.grid.Select(60, 70).has_value());
  Expect(sheet.grid.Selected() == Cell{.row = 60, .column = 70});

  Expect(sheet.grid.SetSize(10, 20).has_value());

  Expect(sheet.grid.Selected() == Cell{.row = 9, .column = 19});
  Expect(
      Is(sheet.grid.SetCell(50, 2, "x", CellKind::kStart), Error::kOutOfRange));
  Expect(sheet.harness.Run() == 1);
  const auto sets = SentOf<app::SetCells>(sheet.harness.Platform());
  Expect(sets.size() == 1 && sets.at(0).cells.size() == 1);
  Expect(sets.at(0).texts == "near");
}

void TestSetCellRefusesWhatTheWorkerWouldReject() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(
      Is(sheet.grid.SetCell(10, 0, "x", CellKind::kStart), Error::kOutOfRange));
  Expect(
      Is(sheet.grid.SetCell(0, 10, "x", CellKind::kStart), Error::kOutOfRange));
  Expect(Is(sheet.grid.SetCell(0, 0, std::string(257, 'x'), CellKind::kStart),
            Error::kTooLong));
  Expect(Is(sheet.grid.SetCell(0, 0, "a\xff", CellKind::kStart),
            Error::kTextInvalid));
  Expect(Is(sheet.grid.SetCell(0, 0, "1,5", CellKind::kNumber),
            Error::kTextInvalid));
  Expect(
      Is(sheet.grid.SetCell(0, 0, "", CellKind::kNumber), Error::kTextInvalid));
  Expect(sheet.grid.SetCell(0, 0, std::string(256, 'x'), CellKind::kStart)
             .has_value());
  Expect(sheet.grid.SetCell(0, 1, "-1.5e3", CellKind::kNumber).has_value());
  Expect(sheet.grid.SetCell(0, 2, "", CellKind::kStart).has_value());

  Expect(sheet.harness.Run() == 1);

  // Only what was taken went.
  const auto sets = SentOf<app::SetCells>(sheet.harness.Platform());
  Expect(sets.size() == 1 && sets.at(0).cells.size() == 3);
  Expect(sets.at(0).cells.at(1).kind == app::CellKind::kNumber);
  Expect(sets.at(0).cells.at(2).bytes == 0);
}

void TestACellsTextsAreJoinedInTheOrderOfTheCells() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetCell(2, 0, "cc", CellKind::kEnd).has_value());
  Expect(sheet.grid.SetCell(0, 1, "b", CellKind::kStart).has_value());
  Expect(sheet.grid.SetCell(0, 0, "aaa", CellKind::kStart).has_value());

  Expect(sheet.harness.Run() == 1);

  const auto sets = SentOf<app::SetCells>(sheet.harness.Platform());
  Expect(sets.size() == 1);
  const app::SetCells &set = sets.at(0);
  Expect(set.window == 1 && set.node == kGrid);
  Expect(set.texts == "aaabcc");
  Expect(set.cells.size() == 3);
  Expect(set.cells.at(0).row == 0 && set.cells.at(0).column == 0 &&
         set.cells.at(0).bytes == 3);
  Expect(set.cells.at(1).row == 0 && set.cells.at(1).column == 1 &&
         set.cells.at(1).bytes == 1);
  Expect(set.cells.at(2).row == 2 &&
         set.cells.at(2).kind == app::CellKind::kEnd);
}

// jscpd:ignore-start (a test names what it sets up)
void TestAGroupOfMoreThan256CellsGoesAsSeveralSetsInOneTransaction() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 1024).has_value());
  for (std::uint32_t column = 0; column < 300; ++column) {
    Expect(sheet.grid.SetCell(0, column, "x", CellKind::kStart).has_value());
  }

  Expect(sheet.harness.Run() == 1);

  const auto sets = SentOf<app::SetCells>(sheet.harness.Platform());
  Expect(sets.size() == 2);
  Expect(sets.at(0).cells.size() == 256 && sets.at(1).cells.size() == 44);
}
// jscpd:ignore-end

// jscpd:ignore-start (a test names what it sets up)
void TestASetEndsAt8192BytesOfText() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 100).has_value());
  for (std::uint32_t column = 0; column < 40; ++column) {
    Expect(
        sheet.grid.SetCell(0, column, std::string(256, 'y'), CellKind::kStart)
            .has_value());
  }

  Expect(sheet.harness.Run() == 1);

  const auto sets = SentOf<app::SetCells>(sheet.harness.Platform());
  Expect(sets.size() == 2);
  Expect(sets.at(0).cells.size() == 32 && sets.at(0).texts.size() == 8192);
}
// jscpd:ignore-end

void TestAnEqualCellIsSentAgainAsTheAppSetIt() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetCell(0, 0, "same", CellKind::kStart).has_value());
  std::uint32_t turn = 0;
  sheet.grid.OnSelected([&](Cell) {
    ++turn;
    Expect(sheet.grid.SetCell(0, 0, "same", CellKind::kStart).has_value());
  });

  Expect(sheet.harness.Run({Messages(app::CellsSet{.window = 1, .node = kGrid}),
                            Messages(DownKey())}) == 1);

  Expect(turn == 1);
  Expect(SentOf<app::SetCells>(sheet.harness.Platform()).size() == 2);
}

void TestOneGroupIsOutstandingAndTheNextWaitsForTheAnswer() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetCell(0, 0, "first", CellKind::kStart).has_value());
  sheet.grid.OnSelected([&](Cell cell) {
    Expect(sheet.grid.SetCell(cell.row, cell.column, "later", CellKind::kStart)
               .has_value());
  });

  // The first group goes; a selection makes the app set another cell while it
  // is unanswered, which waits; then the answer lets it go.
  const int status =
      sheet.harness.Run({Messages(DownKey()), Messages(DownKey()),
                         Messages(app::CellsSet{.window = 1, .node = kGrid})});

  Expect(status == 1);
  const auto sets = SentOf<app::SetCells>(sheet.harness.Platform());
  Expect(sets.size() == 2);
  Expect(sets.at(0).texts == "first");
  Expect(sets.at(1).cells.size() == 2 && sets.at(1).texts == "laterlater");
}

void TestARefusedGroupWaitsForTheAppsNextCellAndTheAppHearsNoMemory() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetCell(0, 0, "kept", CellKind::kEnd).has_value());
  std::vector<Error> refusals;
  sheet.grid.OnRefused([&refusals](Error error) { refusals.push_back(error); });

  Expect(sheet.harness.Run(
             {Messages(app::CellsRefused{.window = 1, .node = kGrid})}) == 1);

  // Sent again at once, a worker short of memory would refuse it again
  // without end; the cells wait for the app's next set.
  Expect(refusals == std::vector<Error>{Error::kNoMemory});
  Expect(SentOf<app::SetCells>(sheet.harness.Platform()).size() == 1);
}

// Covers: spreadsheet R33, R49
void TestARefusedGroupGoesAgainAsTheAppLastSetItWithTheNextCell() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetCell(0, 0, "kept", CellKind::kEnd).has_value());
  sheet.grid.OnRefused([&sheet](Error /*error*/) {
    Expect(sheet.grid.SetCell(1, 1, "next", CellKind::kStart).has_value());
  });

  Expect(sheet.harness.Run(
             {Messages(app::CellsRefused{.window = 1, .node = kGrid})}) == 1);

  const auto sets = SentOf<app::SetCells>(sheet.harness.Platform());
  Expect(sets.size() == 2);
  Expect(sets.at(1).cells.size() == 2 && sets.at(1).texts == "keptnext");
  Expect(sets.at(1).cells.at(0).kind == app::CellKind::kEnd);
}

// Covers: spreadsheet R26, R49
void TestAHeldGroupIsToldToTheAppAndARefusedOneIsNot() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetCell(0, 0, "a", CellKind::kStart).has_value());
  int held = 0;
  int refused = 0;
  sheet.grid.OnHeld([&held] { ++held; });
  sheet.grid.OnRefused([&refused](Error /*error*/) { ++refused; });

  Expect(sheet.harness.Run(
             {Messages(app::CellsSet{.window = 1, .node = kGrid})}) == 1);

  Expect(held == 1 && refused == 0);
}

void TestANewSessionSendsEveryCellAgainAndTheSelectionAndHearsNothingStale() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetCell(0, 0, "a", CellKind::kStart).has_value());
  Expect(sheet.grid.SetCell(3, 3, "b", CellKind::kStart).has_value());

  Expect(sheet.harness.Run({Messages(app::CellsSet{.window = 1, .node = kGrid}),
                            Messages(DownKey()), Messages(app::Session{2})}) ==
         1);

  const auto sets = SentOf<app::SetCells>(sheet.harness.Platform());
  Expect(sets.size() == 2);
  Expect(sets.at(1).cells.size() == 2 && sets.at(1).texts == "ab");
  const auto selects = SentOf<app::SelectCell>(sheet.harness.Platform());
  Expect(!selects.empty());
  Expect(selects.back().row == 1 && selects.back().column == 0);
}

// Covers: file-tracking R39: the app's Select goes to the grid's own input,
// which tells the worker to draw the selection and tells the app's handler.
void TestSelectGoesToTheInputWhichDrawsItAndTellsTheApp() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  std::vector<Cell> selected;
  sheet.grid.OnSelected([&](Cell cell) { selected.push_back(cell); });
  Expect(sheet.grid.Select(7, 8).has_value());

  Expect(sheet.harness.Run() == 1);

  const auto selects = SentOf<app::SelectCell>(sheet.harness.Platform());
  Expect(selects.size() == 1);
  Expect(selects.at(0).window == 1 && selects.at(0).node == kGrid);
  Expect(selects.at(0).row == 7 && selects.at(0).column == 8);
  Expect(sheet.grid.Selected() == Cell{.row = 7, .column = 8});
  // The app made the move, so it is told nothing of it.
  Expect(selected.empty());
}

void TestSelectOutsideTheGridIsOutOfRange() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(5, 5).has_value());
  Expect(Is(sheet.grid.Select(5, 0), Error::kOutOfRange));
  Expect(Is(sheet.grid.Select(0, 5), Error::kOutOfRange));
  Expect(sheet.grid.Select(4, 4).has_value());
  Expect(sheet.grid.Selected() == Cell{.row = 4, .column = 4});
}

// Covers: file-tracking R39: the app's OpenEdit goes to the grid's input,
// which opens the edit if the cell is the selected one: the worker is told the
// cell and field, and the field's text is set.
void TestOpenEditNamesItsCellAndFieldAndSetsTheFieldsText() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetLinkedField(sheet.linked).has_value());
  std::vector<Cell> opened;
  sheet.grid.OnOpened([&](Cell cell, EditPlace) { opened.push_back(cell); });
  // The nodes are announced first: a field's text then goes by itself.
  Expect(sheet.harness.Run() == 1);
  Expect(sheet.grid.Select(2, 3).has_value());
  Expect(sheet.grid.OpenEdit(2, 3, EditPlace::kCell, "=1+2").has_value());

  Expect(sheet.harness.Run() == 1);

  const auto set = LastFor<app::SetGrid>(sheet.harness.Platform(), kGrid);
  Expect(std::cmp_equal(set.linked_field, kLinkedField));
  const auto opens = SentOf<app::OpenEdit>(sheet.harness.Platform());
  Expect(opens.size() == 1);
  Expect(opens.at(0).node == kGrid && opens.at(0).row == 2 &&
         opens.at(0).column == 3 && opens.at(0).field == kCellEditor);
  Expect(
      LastFor<app::SetFieldText>(sheet.harness.Platform(), kCellEditor).text ==
      "=1+2");
  Expect(opened.size() == 1 && opened.at(0) == Cell{.row = 2, .column = 3});
}

// Where each edit the app is told of started, in order, with the linked
// field set.
std::vector<EditPlace> StartPlaces(
    Sheet &sheet, const std::vector<solibre::toolkit::testing::Batch> &input) {
  Expect(sheet.grid.SetLinkedField(sheet.linked).has_value());
  std::vector<EditPlace> places;
  sheet.grid.OnStartEdit(
      [&](Cell, EditPlace place) { places.push_back(place); });
  Expect(sheet.harness.Run(input) == 1);
  return places;
}

// Covers: grid-cell-editor R16: a start by F2 is in the cell.
void TestAnEditStartedByF2IsInTheCell() {
  constexpr std::uint32_t kF2 = 0xffbf;
  Sheet sheet;

  const auto places = StartPlaces(sheet, {Messages(KeyOnTheGrid(kF2, ""))});

  Expect(places == std::vector<EditPlace>{EditPlace::kCell});
}

// Covers: grid-cell-editor R16: a press on the linked field during a pending
// edit starts the edit there.
void TestAPressOnTheLinkedFieldDuringAPendingEditStartsItThere() {
  Sheet sheet;

  const auto places = StartPlaces(sheet, {Messages(KeyOnTheGrid('5', "5")),
                                          Messages(PressOn(kLinkedField))});

  Expect(!places.empty() && places.back() == EditPlace::kLinkedField);
}

// Covers: file-tracking R39: an open of a cell that isn't the selected one is
// ignored.
void TestOpenEditOnACellThatIsNotSelectedIsIgnored() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.OpenEdit(2, 3, EditPlace::kCell, "x").has_value());

  Expect(sheet.harness.Run() == 1);

  Expect(SentOf<app::OpenEdit>(sheet.harness.Platform()).empty());
  Expect(SentOf<app::SetFieldText>(sheet.harness.Platform()).empty());
}

void TestOpenEditCutsItsTextAt1024BytesOnACharacterBoundary() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  // 1,023 bytes, then a two byte character that would end at 1,025.
  const std::string text = std::string(1023, 'a') + "\xc3\xa9" + "tail";
  Expect(sheet.harness.Run() == 1);
  Expect(sheet.grid.OpenEdit(0, 0, EditPlace::kCell, text).has_value());

  Expect(sheet.harness.Run() == 1);

  const auto texts = SentOf<app::SetFieldText>(sheet.harness.Platform());
  Expect(texts.size() == 1 && texts.at(0).node == kCellEditor &&
         texts.at(0).text == std::string(1023, 'a'));
}

void TestOpenEditOutsideTheGridOrTheWindowIsOutOfRange() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(5, 5).has_value());
  TextField stray;
  Expect(
      Is(sheet.grid.OpenEdit(5, 0, EditPlace::kCell, ""), Error::kOutOfRange));
  Expect(
      Is(sheet.grid.OpenEdit(0, 5, EditPlace::kCell, ""), Error::kOutOfRange));
  Expect(Is(sheet.grid.SetLinkedField(stray), Error::kOutOfRange));
}

// Covers: file-tracking R39: EndEdit commits the open edit with the field's
// text, which the app hears and the worker is told of; with no edit open it
// sends nothing.
void TestEndEditCommitsTheOpenEditAndTellsTheWorker() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  std::vector<std::string> committed;
  sheet.grid.OnCommit([&](Cell, const GridCommit &commit) {
    committed.push_back(commit.text);
  });
  sheet.grid.EndEdit();
  Expect(sheet.grid.OpenEdit(0, 0, EditPlace::kCell, "=7").has_value());
  sheet.grid.EndEdit();

  Expect(sheet.harness.Run() == 1);

  const auto ends = SentOf<app::EndEdit>(sheet.harness.Platform());
  Expect(ends.size() == 1 && ends.at(0).node == kGrid &&
         ends.at(0).window == 1);
  const auto draws = SentOf<app::GridDrawCommit>(sheet.harness.Platform());
  Expect(draws.size() == 1 && draws.at(0).text == "=7");
  Expect(committed.size() == 1 && committed.at(0) == "=7");
}

// Covers: grid-cell-editor R1: the grid makes its cell editor, a field, as
// its one child, before any app sees the grid.
void TestAGridMakesItsCellEditorAsItsOneFieldChild() {
  Sheet sheet;

  Expect(sheet.harness.Run() == 1);

  const auto adds = SentOf<app::NodeAdd>(sheet.harness.Platform());
  Expect(adds.size() == 4);
  if (adds.size() < 4) {
    return;
  }
  Expect(adds.at(2).node == kCellEditor && adds.at(2).parent == kGrid &&
         adds.at(2).kind == app::NodeKind::kField);
  Expect(adds.at(3).node == kLinkedField && adds.at(3).parent == 1);
}

// Covers: grid-cell-editor R5: the cell editor has the cell's look.
void TestTheCellEditorHasTheCellsLookAndNoRing() {
  Sheet sheet;

  Expect(sheet.harness.Run() == 1);

  const auto set =
      LastFor<app::SetField>(sheet.harness.Platform(), kCellEditor);
  Expect(set.item.role == "text-field" && !set.item.focus_ring);
  Expect(set.container.fill == "grid.fill");
  Expect(set.container.border_width == 0 && set.container.radius.empty());
  Expect(set.container.padding_top == "0" &&
         set.container.padding_bottom == "0");
  Expect(set.container.padding_left == "4" &&
         set.container.padding_right == "4");
  Expect(set.font == "font.body" && set.colour == "text.body");
}

// Covers: grid-cell-editor R3: no traversal focus while no edit is open in it.
void TestTheCellEditorIsOutOfTheFirstFocus() {
  Sheet sheet;

  Expect(sheet.harness.Run() == 1);

  Expect(!LastFor<app::SetField>(sheet.harness.Platform(), kCellEditor)
              .first_focus);
}

// Covers: grid-cell-editor R1: a grid leaving its window takes its cell editor
// with it, in the one change that removes it; a linked field stays, holding
// its text.
void TestAGridLeavingItsWindowTakesItsCellEditorAndKeepsTheLinkedField() {
  Sheet sheet;
  Expect(sheet.grid.SetLinkedField(sheet.linked).has_value());
  Expect(sheet.linked.SetText("=1").has_value());
  Expect(sheet.harness.Run() == 1);
  auto removed = sheet.column.Remove(sheet.grid);
  Expect(removed.has_value());
  removed->reset();

  Expect(sheet.harness.Run() == 1);

  const auto gone = SentOf<app::NodeRemove>(sheet.harness.Platform());
  Expect(gone.size() == 1 && gone.at(0).node == kGrid);
  Expect(sheet.linked.Text() == "=1");
}

// Covers: grid-cell-editor R4: typing in the cell editor joins no undo stack.
void TestTheCellEditorJoinsNoUndoStack() {
  const Sheet sheet;

  const solibre::toolkit::detail::NodeState *editor =
      CoreAccess::StateOf(sheet.grid).CellEditor();

  Expect(editor != nullptr && !editor->Props().joins_undo);
}

// Covers: grid-cell-editor R1: joining a grid counts its cell editor, so a
// grid with one node's room left is refused with the window unchanged.
void TestAGridIsRefusedWithTooManyNodesWhenItsCellEditorHasNoRoom() {
  Harness harness;
  Column &column = ContentOf<Column>(harness);
  std::vector<std::reference_wrapper<Label>> labels;
  labels.reserve(5000);
  Error refusal = Error::kOutOfRange;
  Error grid_refusal = Error::kOutOfRange;
  constexpr int kPerTurn = 800;
  const std::function<void()> fill = [&] {
    for (int i = 0; i < kPerTurn && refusal == Error::kOutOfRange; ++i) {
      auto added = column.Add(std::make_unique<Label>("x"));
      if (!added) {
        refusal = added.error();
        return;
      }
      labels.emplace_back(added->get());
    }
  };
  std::vector<std::function<void()>> turns(6, fill);
  // Frees one node of room, which a grid and its cell editor need two of.
  turns.emplace_back([&] {
    const auto removed = column.Remove(labels.back().get());
    Expect(removed.has_value());
  });
  turns.emplace_back([&] {
    const auto grid = column.Add(std::make_unique<Grid>(harness.App()));
    Expect(!grid.has_value());
    if (!grid.has_value()) {
      grid_refusal = grid.error();
    }
    Expect(column.Add(std::make_unique<Label>("last")).has_value());
  });

  InTurns(harness, std::move(turns));

  Expect(refusal == Error::kTooManyNodes);
  Expect(grid_refusal == Error::kTooManyNodes);
}

// Covers: grid-cell-editor R9: a key typed into the open edit before the
// worker moved the focus is a user edit, so the field's handler runs and its
// amendment applies.
void TestATextTypedIntoTheOpenEditBeforeTheFocusMovesIsAmendedByTheHandler() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetLinkedField(sheet.linked).has_value());
  sheet.linked.OnEdited([](const std::string &text) {
    return std::optional<std::string>(text + "!");
  });

  InTurns(sheet.harness,
          {[] {},
           [&] {
             Expect(sheet.grid.OpenEdit(0, 0, EditPlace::kLinkedField, "ab")
                        .has_value());
           },
           [&] { Expect(sheet.linked.Text() == "abc!"); }},
          {Messages(), Messages(KeyOnTheGrid('c', "c"))});
}

// The text the toolkit last set in the cell editor, as the worker heard it.
std::string CellEditorText(Sheet &sheet) {
  return LastFor<app::SetFieldText>(sheet.harness.Platform(), kCellEditor).text;
}

// jscpd:ignore-start (each test names what it sets up)
// Covers: grid-cell-editor R2: the new OpenEdit refuses a cell outside the
// grid, a grid in no window, and the linked field when none is set.
void TestOpenEditByPlaceRefusesWhatR2Says() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(5, 5).has_value());
  Grid loose(sheet.harness.App());
  Expect(loose.SetSize(5, 5).has_value());
  Expect(sheet.harness.Run() == 1);

  Expect(
      Is(sheet.grid.OpenEdit(5, 0, EditPlace::kCell, ""), Error::kOutOfRange));
  Expect(
      Is(sheet.grid.OpenEdit(0, 5, EditPlace::kCell, ""), Error::kOutOfRange));
  Expect(Is(sheet.grid.OpenEdit(0, 0, EditPlace::kLinkedField, "x"),
            Error::kOutOfRange));
  Expect(Is(loose.OpenEdit(0, 0, EditPlace::kCell, "x"), Error::kOutOfRange));

  Expect(sheet.harness.Run() == 1);
  Expect(SentOf<app::OpenEdit>(sheet.harness.Platform()).empty());
}

// Covers: grid-cell-editor R2: a linked field taken out of the window since it
// was set is no place to open an edit, so the call is refused and nothing is
// sent.
void TestOpenEditInALinkedFieldThatLeftTheWindowIsOutOfRange() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(5, 5).has_value());
  Expect(sheet.grid.SetLinkedField(sheet.linked).has_value());
  Expect(sheet.harness.Run() == 1);
  const auto removed = sheet.column.Remove(sheet.linked);
  Expect(removed.has_value());

  Expect(Is(sheet.grid.OpenEdit(0, 0, EditPlace::kLinkedField, "x"),
            Error::kOutOfRange));

  Expect(sheet.harness.Run() == 1);
  Expect(SentOf<app::OpenEdit>(sheet.harness.Platform()).empty());
}

// Covers: grid-cell-editor R2: an edit pressed in the linked field during a
// pending edit opens in the cell editor when the linked field has left the
// window since, holding the pending text.
void TestAPendingLinkedFieldPressOpensInTheCellEditorOnceItLeftTheWindow() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetLinkedField(sheet.linked).has_value());
  bool opened = false;
  // A start handler, as an app has, which leaves the edit to the test.
  sheet.grid.OnStartEdit([](Cell, EditPlace) {});

  InTurns(sheet.harness,
          {[] {}, [] {},
           [&] {
             Expect(sheet.column.Remove(sheet.linked).has_value());
             opened =
                 sheet.grid.OpenEdit(0, 0, EditPlace::kCell, "").has_value();
           },
           [] {}},
          {Messages(KeyOnTheGrid('5', "5")), Messages(PressOn(kLinkedField)),
           Messages(), Messages()});

  Expect(opened);
  const auto opens = SentOf<app::OpenEdit>(sheet.harness.Platform());
  Expect(opens.size() == 1 && opens.at(0).field == kCellEditor);
  Expect(CellEditorText(sheet) == "5");
}

// Covers: grid-cell-editor R2, R8: an edit opened in the cell editor opens
// there, and the linked field is set to its text.
void TestAnEditOpenedInTheCellEditorSetsTheLinkedFieldToo() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetLinkedField(sheet.linked).has_value());
  Expect(sheet.harness.Run() == 1);
  Expect(sheet.grid.Select(2, 3).has_value());
  Expect(sheet.grid.OpenEdit(2, 3, EditPlace::kCell, "=1+2").has_value());

  Expect(sheet.harness.Run() == 1);

  const auto opens = SentOf<app::OpenEdit>(sheet.harness.Platform());
  Expect(opens.size() == 1 && opens.at(0).field == kCellEditor);
  Expect(CellEditorText(sheet) == "=1+2" && sheet.linked.Text() == "=1+2");
}

// Covers: grid-cell-editor R2, R8: an edit opened in the linked field opens
// there, and the cell editor is set to its text.
void TestAnEditOpenedInTheLinkedFieldSetsTheCellEditorToo() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetLinkedField(sheet.linked).has_value());
  Expect(sheet.harness.Run() == 1);
  Expect(sheet.grid.OpenEdit(0, 0, EditPlace::kLinkedField, "=2").has_value());

  Expect(sheet.harness.Run() == 1);

  const auto opens = SentOf<app::OpenEdit>(sheet.harness.Platform());
  Expect(opens.size() == 1 && opens.at(0).field == kLinkedField);
  Expect(CellEditorText(sheet) == "=2" && sheet.linked.Text() == "=2");
}

// Covers: grid-cell-editor R8: a linked field that can't hold the text stays
// as it was.
void TestALinkedFieldThatCannotHoldTheTextStaysAsItWas() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetLinkedField(sheet.linked).has_value());
  Expect(sheet.linked.SetMaxLength(3).has_value());
  Expect(sheet.linked.SetText("xy").has_value());
  Expect(sheet.harness.Run() == 1);
  Expect(sheet.grid.OpenEdit(0, 0, EditPlace::kCell, "abcd").has_value());

  Expect(sheet.harness.Run() == 1);

  Expect(CellEditorText(sheet) == "abcd" && sheet.linked.Text() == "xy");
}

// Covers: grid-cell-editor R8: each edit the user makes in either field sets
// the other, before the next key.
void TestEachUserEditOfEitherFieldSetsTheOther() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetLinkedField(sheet.linked).has_value());
  InTurns(
      sheet.harness,
      {[] {},
       [&] {
         Expect(sheet.grid.OpenEdit(0, 0, EditPlace::kCell, "a").has_value());
       },
       [&] {
         solibre::toolkit::testing::EditField(sheet.harness, 1, kCellEditor,
                                              "a", "ab");
       },
       [&] {
         Expect(sheet.linked.Text() == "ab");
         solibre::toolkit::testing::EditField(sheet.harness, 1, kLinkedField,
                                              "ab", "abc");
       },
       [&] { Expect(CellEditorText(sheet) == "abc"); }});
}

// Covers: grid-cell-editor R8: a text the linked field refuses leaves it as
// it was.
void TestAUserEditTheLinkedFieldRefusesLeavesItAsItWas() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetLinkedField(sheet.linked).has_value());
  Expect(sheet.linked.SetMaxLength(3).has_value());
  InTurns(
      sheet.harness,
      {[] {},
       [&] {
         Expect(sheet.grid.OpenEdit(0, 0, EditPlace::kCell, "a").has_value());
       },
       [&] {
         solibre::toolkit::testing::EditField(sheet.harness, 1, kCellEditor,
                                              "a", "abcd");
       },
       [&] { Expect(sheet.linked.Text() == "a"); }});
}

// Covers: grid-cell-editor R8: a grid with no linked field keeps nothing in
// step.
void TestAGridWithNoLinkedFieldKeepsNothingInStep() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  InTurns(
      sheet.harness,
      {[] {},
       [&] {
         Expect(sheet.grid.OpenEdit(0, 0, EditPlace::kCell, "a").has_value());
       },
       [&] {
         solibre::toolkit::testing::EditField(sheet.harness, 1, kCellEditor,
                                              "a", "ab");
       },
       [&] { Expect(CellEditorText(sheet) == "ab"); }});
  const auto texts = SentOf<app::SetFieldText>(sheet.harness.Platform());
  for (const auto &text : texts) {
    Expect(text.node != kLinkedField);
  }
}

// Covers: grid-cell-editor R9: the linked field's handler runs for the user's
// edits in it and not when the grid sets its text; its replacement reaches
// the cell editor.
void TestTheLinkedFieldsHandlerRunsForUserEditsAndItsReplacementIsMirrored() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  Expect(sheet.grid.SetLinkedField(sheet.linked).has_value());
  int runs = 0;
  sheet.linked.OnEdited([&runs](const std::string &text) {
    ++runs;
    return std::optional<std::string>(text + "!");
  });
  InTurns(
      sheet.harness,
      {[] {},
       [&] {
         Expect(sheet.grid.OpenEdit(0, 0, EditPlace::kCell, "a").has_value());
       },
       [&] {
         Expect(runs == 0);
         solibre::toolkit::testing::EditField(sheet.harness, 1, kLinkedField,
                                              "a", "ab");
       },
       [&] {
         Expect(runs == 1);
         Expect(CellEditorText(sheet) == "ab!");
       }});
}

// Covers: grid-cell-editor R3: Enter in the cell editor commits its text.
void TestEnterInTheCellEditorCommitsItsText() {
  constexpr std::uint32_t kEnter = 0xff0d;
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  std::vector<std::string> committed;
  sheet.grid.OnCommit([&](Cell, const GridCommit &commit) {
    committed.push_back(commit.text);
  });
  InTurns(
      sheet.harness,
      {[] {},
       [&] {
         Expect(sheet.grid.OpenEdit(0, 0, EditPlace::kCell, "=7").has_value());
       },
       [&] {}},
      {Messages(), Messages(KeyOn(kCellEditor, kEnter, "\r"))});

  Expect(committed == std::vector<std::string>{"=7"});
}

// Covers: grid-cell-editor R3: Escape in the cell editor cancels the edit.
void TestEscapeInTheCellEditorCancels() {
  constexpr std::uint32_t kEscape = 0xff1b;
  Sheet sheet;
  Expect(sheet.grid.SetSize(10, 10).has_value());
  std::vector<std::string> committed;
  int cancelled = 0;
  sheet.grid.OnCommit([&](Cell, const GridCommit &commit) {
    committed.push_back(commit.text);
  });
  sheet.grid.OnCancel([&](Cell) { ++cancelled; });
  InTurns(
      sheet.harness,
      {[] {},
       [&] {
         Expect(sheet.grid.OpenEdit(0, 0, EditPlace::kCell, "=8").has_value());
       },
       [&] {}},
      {Messages(), Messages(KeyOn(kCellEditor, kEscape, ""))});

  Expect(committed.empty());
  Expect(cancelled == 1);
}

// jscpd:ignore-end

void TestSetEnabledIsInTheRecord() {
  Sheet sheet;
  Expect(sheet.grid.SetEnabled(false).has_value());

  Expect(sheet.harness.Run() == 1);

  Expect(!LastFor<app::SetGrid>(sheet.harness.Platform(), kGrid).item.enabled);
}

void TestASecondGridInAWindowIsRefusedWithLimitAndNotPlaced() {
  Sheet sheet;

  const auto second =
      sheet.column.Add(std::make_unique<Grid>(sheet.harness.App()));

  Expect(Is(second, Error::kLimit));
  Expect(sheet.harness.Run() == 1);
  Expect(SentOf<app::SetGrid>(sheet.harness.Platform()).size() == 1);
}

void TestAGridThatIsRemovedLetsAnotherBePlaced() {
  Sheet sheet;
  auto removed = sheet.column.Remove(sheet.grid);
  Expect(removed.has_value());
  removed->reset();

  const auto again =
      sheet.column.Add(std::make_unique<Grid>(sheet.harness.App()));

  Expect(again.has_value());
}

// A cell typed into and committed shows its typed text until the app sets the
// cell; a smaller size drops the cells past it.
void TestSettingACellDropsItsCommitTextAndAResizeKeepsTheEditorInStep() {
  Sheet sheet;
  Expect(sheet.grid.SetSize(100, 100).has_value());
  solibre::display::GridEditor &editor =
      CoreAccess::StateOf(sheet.grid).Input()->Editor();
  static_cast<void>(
      editor.Key(solibre::display::GridKey::kText, "7", SIZE_MAX));
  static_cast<void>(
      editor.Key(solibre::display::GridKey::kEnter, "", SIZE_MAX));
  Expect(editor.CommitText({.row = 0, .column = 0}).has_value());

  Expect(sheet.grid.SetCell(0, 0, "7", CellKind::kNumber).has_value());
  Expect(!editor.CommitText({.row = 0, .column = 0}).has_value());

  static_cast<void>(editor.Select({.row = 60, .column = 70}, 99));
  Expect(sheet.grid.SetSize(10, 20).has_value());
  Expect(editor.Selected() ==
         solibre::display::scene::CellPos{.row = 9, .column = 19});
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestSettingACellDropsItsCommitTextAndAResizeKeepsTheEditorInStep();
  TestAGridIsOneByOneWithItsDefaultLookAndRole();
  TestAGridAsksForItsSelectionAsItsFocusIndicator();
  TestTheSizeIsOneToAMillionRowsAndOneTo1024Columns();
  TestASmallerSizeDropsTheCellsPastItAndMovesTheSelection();
  TestSetCellRefusesWhatTheWorkerWouldReject();
  TestACellsTextsAreJoinedInTheOrderOfTheCells();
  TestAGroupOfMoreThan256CellsGoesAsSeveralSetsInOneTransaction();
  TestASetEndsAt8192BytesOfText();
  TestAnEqualCellIsSentAgainAsTheAppSetIt();
  TestOneGroupIsOutstandingAndTheNextWaitsForTheAnswer();
  TestARefusedGroupWaitsForTheAppsNextCellAndTheAppHearsNoMemory();
  TestARefusedGroupGoesAgainAsTheAppLastSetItWithTheNextCell();
  TestAHeldGroupIsToldToTheAppAndARefusedOneIsNot();
  TestANewSessionSendsEveryCellAgainAndTheSelectionAndHearsNothingStale();
  TestSelectGoesToTheInputWhichDrawsItAndTellsTheApp();
  TestSelectOutsideTheGridIsOutOfRange();
  TestOpenEditNamesItsCellAndFieldAndSetsTheFieldsText();
  TestAnEditStartedByF2IsInTheCell();
  TestAPressOnTheLinkedFieldDuringAPendingEditStartsItThere();
  TestOpenEditOnACellThatIsNotSelectedIsIgnored();
  TestOpenEditCutsItsTextAt1024BytesOnACharacterBoundary();
  TestOpenEditOutsideTheGridOrTheWindowIsOutOfRange();
  TestEndEditCommitsTheOpenEditAndTellsTheWorker();
  TestAGridMakesItsCellEditorAsItsOneFieldChild();
  TestTheCellEditorHasTheCellsLookAndNoRing();
  TestTheCellEditorIsOutOfTheFirstFocus();
  TestAGridLeavingItsWindowTakesItsCellEditorAndKeepsTheLinkedField();
  TestTheCellEditorJoinsNoUndoStack();
  TestAGridIsRefusedWithTooManyNodesWhenItsCellEditorHasNoRoom();
  TestATextTypedIntoTheOpenEditBeforeTheFocusMovesIsAmendedByTheHandler();
  TestOpenEditByPlaceRefusesWhatR2Says();
  TestOpenEditInALinkedFieldThatLeftTheWindowIsOutOfRange();
  TestAPendingLinkedFieldPressOpensInTheCellEditorOnceItLeftTheWindow();
  TestAnEditOpenedInTheCellEditorSetsTheLinkedFieldToo();
  TestAnEditOpenedInTheLinkedFieldSetsTheCellEditorToo();
  TestALinkedFieldThatCannotHoldTheTextStaysAsItWas();
  TestEachUserEditOfEitherFieldSetsTheOther();
  TestAUserEditTheLinkedFieldRefusesLeavesItAsItWas();
  TestAGridWithNoLinkedFieldKeepsNothingInStep();
  TestTheLinkedFieldsHandlerRunsForUserEditsAndItsReplacementIsMirrored();
  TestEnterInTheCellEditorCommitsItsText();
  TestEscapeInTheCellEditorCancels();
  TestSetEnabledIsInTheRecord();
  TestASecondGridInAWindowIsRefusedWithLimitAndNotPlaced();
  TestAGridThatIsRemovedLetsAnotherBePlaced();
  return check_status();
}
