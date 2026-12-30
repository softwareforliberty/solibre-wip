// Covers: spreadsheet R16, R19, R20, R22, R34
//
// A grid's selection, pending edit, open edit and the events it tells the
// app, with no app: every key and press, the serial rules of the app's calls,
// and the room the outbox has.
#include "core/grid_editor.h"
#include "scene/grid_keys.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "scene/grid_geometry.h"

// The numbers are the cases' cells, serials and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// An `Expect` on `has_value` stops the test before an optional is read, which
// the checker can't see.
// NOLINTBEGIN(bugprone-unchecked-optional-access)

using solibre::display::GridEditor;
using solibre::display::GridEffects;
using solibre::display::GridEvent;
using solibre::display::GridEventKind;
using solibre::display::GridField;
using solibre::display::GridFocus;
using solibre::display::GridKey;
using solibre::display::scene::CellPos;
using solibre::display::scene::GridHit;
using solibre::testing::Expect;

constexpr std::size_t kRoom = 100;

const char *NameOf(GridEventKind kind) {
  switch (kind) {
    case GridEventKind::kSelected:
      return "selected";
    case GridEventKind::kStartEdit:
      return "start-edit";
    case GridEventKind::kPending:
      return "pending";
    case GridEventKind::kDropped:
      return "dropped";
    case GridEventKind::kOpened:
      return "opened";
    case GridEventKind::kCommitted:
      return "committed";
    case GridEventKind::kCancelled:
      return "cancelled";
    case GridEventKind::kCleared:
      return "cleared";
  }
  return "?";
}

// The events as `kind@row,column` joined by spaces.
std::string Events(const GridEffects &effects) {
  std::string out;
  for (const GridEvent &event : effects.events) {
    out += out.empty() ? "" : " ";
    out += NameOf(event.kind);
    out += "@" + std::to_string(event.cell.row) + "," +
           std::to_string(event.cell.column);
  }
  return out;
}

std::string At(const GridEditor &editor) {
  return std::to_string(editor.Selected().row) + "," +
         std::to_string(editor.Selected().column);
}

GridEffects Press(GridEditor &editor, CellPos cell, int count = 1,
                  std::size_t room = kRoom) {
  return editor.Press({.kind = GridHit::Kind::kCell, .cell = cell}, count, "",
                      room);
}

GridEffects Type(GridEditor &editor, std::string_view text,
                 std::size_t room = kRoom) {
  return editor.Key(GridKey::kText, text, room);
}

// A grid of 10 by 5 with C3 selected.
GridEditor Centered() {
  GridEditor editor(10, 5);
  Expect(Press(editor, {.row = 2, .column = 2}).events.size() == 1);
  return editor;
}

// ---- Selection, keys and clears (R16, R22, R34) -------------------------

void TestANewGridSelectsA1() {
  const GridEditor editor(10, 5);
  Expect(At(editor) == "0,0");
  Expect(editor.Serial() == 0);
}

void TestArrowsTabAndEnterMoveTheSelection() {
  GridEditor editor = Centered();
  Expect(Events(editor.Key(GridKey::kLeft, "", kRoom)) == "selected@2,1");
  Expect(At(editor) == "2,1");
  Expect(Events(editor.Key(GridKey::kRight, "", kRoom)) == "selected@2,2");
  Expect(Events(editor.Key(GridKey::kUp, "", kRoom)) == "selected@1,2");
  Expect(Events(editor.Key(GridKey::kDown, "", kRoom)) == "selected@2,2");
  Expect(Events(editor.Key(GridKey::kTab, "", kRoom)) == "selected@2,3");
  Expect(Events(editor.Key(GridKey::kShiftTab, "", kRoom)) == "selected@2,2");
  Expect(Events(editor.Key(GridKey::kEnter, "", kRoom)) == "selected@3,2");
  Expect(Events(editor.Key(GridKey::kShiftEnter, "", kRoom)) == "selected@2,2");
}

void TestAMoveRevealsAndRedraws() {
  GridEditor editor = Centered();
  const GridEffects effects = editor.Key(GridKey::kDown, "", kRoom);
  Expect(effects.reveal);
  Expect(effects.redraw);
  Expect(effects.focus == GridFocus::kNone);
}

void TestAMovePastTheSheetsEdgeLeavesTheSelectionAndTellsNothing() {
  GridEditor editor(3, 3);
  const auto back = std::to_array<GridKey>(
      {GridKey::kLeft, GridKey::kUp, GridKey::kShiftTab, GridKey::kShiftEnter});
  for (const GridKey key : back) {
    const GridEffects effects = editor.Key(key, "", kRoom);
    Expect(effects.events.empty());
    Expect(At(editor) == "0,0");
  }
  Expect(Press(editor, {.row = 2, .column = 2}).events.size() == 1);
  const auto forward = std::to_array<GridKey>(
      {GridKey::kRight, GridKey::kDown, GridKey::kTab, GridKey::kEnter});
  for (const GridKey key : forward) {
    Expect(editor.Key(key, "", kRoom).events.empty());
    Expect(At(editor) == "2,2");
  }
  Expect(editor.Serial() == 1);
}

void TestAPressOnACellSelectsItAndTakesTheFocus() {
  GridEditor editor(10, 5);
  const GridEffects effects = Press(editor, {.row = 4, .column = 3});
  Expect(Events(effects) == "selected@4,3");
  Expect(effects.focus == GridFocus::kGrid);
  Expect(effects.reveal);
  Expect(At(editor) == "4,3");
}

void TestAPressOnTheSelectedCellOnlyFocuses() {
  GridEditor editor = Centered();
  const GridEffects effects = Press(editor, {.row = 2, .column = 2});
  Expect(effects.events.empty());
  Expect(effects.focus == GridFocus::kGrid);
}

void TestAPressOnAHeaderOrPastTheSheetChangesNothingButTheFocus() {
  GridEditor editor = Centered();
  for (const auto kind : {GridHit::Kind::kHeader, GridHit::Kind::kNone}) {
    const GridEffects effects = editor.Press(
        {.kind = kind, .cell = {.row = 0, .column = 0}}, 1, "", kRoom);
    Expect(effects.events.empty());
    Expect(effects.focus == GridFocus::kGrid);
    Expect(At(editor) == "2,2");
  }
}

void TestOtherKeysChangeNothing() {
  GridEditor editor = Centered();
  const std::uint32_t serial = editor.Serial();
  const GridEffects effects = editor.Key(GridKey::kOther, "", kRoom);
  Expect(effects.events.empty());
  Expect(!effects.redraw);
  Expect(!effects.reveal);
  Expect(editor.Serial() == serial);
  Expect(!editor.Pending().has_value());
  // Escape with nothing to drop.
  Expect(editor.Key(GridKey::kEscape, "", kRoom).events.empty());
}

void TestBackSpaceAndDeleteClearTheSelectedCell() {
  GridEditor editor = Centered();
  Expect(Events(editor.Key(GridKey::kBackSpace, "", kRoom)) == "cleared@2,2");
  Expect(Events(editor.Key(GridKey::kDelete, "", kRoom)) == "cleared@2,2");
  Expect(At(editor) == "2,2");
  Expect(!editor.Pending().has_value());
}

void TestEachEventNamesItsCellAndTakesTheNextSerial() {
  GridEditor editor(10, 5);
  Expect(editor.Key(GridKey::kDown, "", kRoom).events.at(0).serial == 1);
  Expect(editor.Key(GridKey::kBackSpace, "", kRoom).events.at(0).serial == 2);
  const GridEffects effects = Press(editor, {.row = 7, .column = 1});
  Expect(effects.events.at(0).serial == 3);
  Expect(effects.events.at(0).cell == CellPos{.row = 7, .column = 1});
  Expect(editor.Serial() == 3);
}

void TestAKeyWithLessRoomThanItNeedsTakesNoEffect() {
  GridEditor editor = Centered();
  const std::uint32_t serial = editor.Serial();
  Expect(editor.Key(GridKey::kDown, "", 0).events.empty());
  Expect(editor.Key(GridKey::kBackSpace, "", 0).events.empty());
  Expect(Type(editor, "a", 0).events.empty());
  Expect(editor.Key(GridKey::kF2, "", 0).events.empty());
  Expect(Press(editor, {.row = 0, .column = 0}, 1, 0).events.empty());
  Expect(Press(editor, {.row = 0, .column = 0}, 1, 0).focus ==
         GridFocus::kNone);
  Expect(At(editor) == "2,2");
  Expect(editor.Serial() == serial);
  Expect(!editor.Pending().has_value());
  // One event of room is enough for one event.
  Expect(editor.Key(GridKey::kDown, "", 1).events.size() == 1);
}

// ---- The pending edit (R19) ---------------------------------------------

void TestTypingStartsAPendingEditAndTellsTheWholeTextEachTime() {
  GridEditor editor = Centered();
  const GridEffects first = Type(editor, "a");
  Expect(Events(first) == "pending@2,2");
  Expect(first.events.at(0).text == "a");
  Expect(Events(Type(editor, "bc")) == "pending@2,2");
  Expect(editor.Pending().has_value());
  Expect(editor.Pending()->text == "abc");
  Expect(editor.Pending()->by_typing);
  Expect(!editor.Pending()->in_linked_field);
  Expect(Type(editor, "d").events.at(0).text == "abcd");
  Expect(At(editor) == "2,2");
}

void TestF2StartsAPendingEditHoldingNoText() {
  GridEditor editor = Centered();
  Expect(Events(editor.Key(GridKey::kF2, "", kRoom)) == "start-edit@2,2");
  Expect(editor.Pending().has_value());
  Expect(editor.Pending()->text.empty());
  Expect(!editor.Pending()->by_typing);
}

void TestAPressOfCount2StartsAPendingEditOnTheSelectedCell() {
  GridEditor editor = Centered();
  Expect(Events(Press(editor, {.row = 2, .column = 2}, 2)) == "start-edit@2,2");
  Expect(editor.Pending().has_value());
  Expect(!editor.Pending()->by_typing);
  // Count 2 on another cell only selects it.
  GridEditor other = Centered();
  Expect(Events(Press(other, {.row = 3, .column = 3}, 2)) == "selected@3,3");
  Expect(!other.Pending().has_value());
}

void TestALinkedFieldPressStartsAPendingEditInTheLinkedField() {
  GridEditor editor = Centered();
  const GridEffects effects = editor.LinkedFieldPressed(kRoom);
  Expect(Events(effects) == "start-edit@2,2");
  Expect(effects.events.at(0).in_linked_field);
  Expect(editor.Pending().has_value());
  Expect(editor.Pending()->in_linked_field);
}

void TestALinkedFieldPressDuringAPendingEditTellsAgainAndKeepsTheText() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, "5")) == "pending@2,2");
  const GridEffects effects = editor.LinkedFieldPressed(kRoom);
  Expect(Events(effects) == "start-edit@2,2");
  Expect(effects.events.at(0).in_linked_field);
  Expect(editor.Pending()->text == "5");
  Expect(editor.Pending()->in_linked_field);
}

void TestBackSpaceRemovesTheLastCharacterOfThePendingText() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, "ab\xC3\xA9")) == "pending@2,2");
  Expect(Events(editor.Key(GridKey::kBackSpace, "", kRoom)) == "pending@2,2");
  Expect(editor.Pending()->text == "ab");
  Expect(editor.Key(GridKey::kBackSpace, "", kRoom).events.at(0).text == "a");
  Expect(editor.Key(GridKey::kBackSpace, "", kRoom).events.at(0).text.empty());
  // An emptied pending edit stays, drawn as nothing; a BackSpace on it does
  // nothing.
  Expect(editor.Pending().has_value());
  Expect(editor.Key(GridKey::kBackSpace, "", kRoom).events.empty());
  Expect(editor.Pending().has_value());
}

void TestDeleteAndF2DoNothingDuringAPendingEdit() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, "x")) == "pending@2,2");
  Expect(editor.Key(GridKey::kDelete, "", kRoom).events.empty());
  Expect(editor.Key(GridKey::kF2, "", kRoom).events.empty());
  Expect(editor.Key(GridKey::kOther, "", kRoom).events.empty());
  Expect(editor.Pending()->text == "x");
}

void TestAPressOnTheSelectedCellDuringAPendingEditChangesNothing() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, "x")) == "pending@2,2");
  for (const int count : {1, 2, 3}) {
    const GridEffects effects = Press(editor, {.row = 2, .column = 2}, count);
    Expect(effects.events.empty());
  }
  Expect(editor.Pending()->text == "x");
}

void TestEscapeDropsAPendingEdit() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, "x")) == "pending@2,2");
  Expect(Events(editor.Key(GridKey::kEscape, "", kRoom)) == "dropped@2,2");
  Expect(!editor.Pending().has_value());
  Expect(editor.Commits() == 0);
}

void TestPendingTextStopsAt1024Bytes() {
  GridEditor editor = Centered();
  std::string last;
  int told = 0;
  for (int i = 0; i < 1100; ++i) {
    const GridEffects effects = Type(editor, "a");
    told += static_cast<int>(effects.events.size());
    if (!effects.events.empty()) {
      last = effects.events.back().text;
    }
  }
  Expect(told == 1024);
  Expect(last.size() == 1024);
  Expect(editor.Pending()->text.size() == 1024);
}

void TestTextPastTheLimitIsTakenToACharacterBoundary() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, std::string(1022, 'a'))) == "pending@2,2");
  // Two bytes of room: a 3-byte character doesn't fit, a 2-byte one does.
  Expect(Type(editor, "\xE2\x82\xAC").events.empty());
  Expect(editor.Pending()->text.size() == 1022);
  Expect(Events(Type(editor, "\xC3\xA9")) == "pending@2,2");
  Expect(editor.Pending()->text.size() == 1024);
  // A text of several characters is taken as far as whole characters go.
  GridEditor second = Centered();
  Expect(Events(Type(second, std::string(1021, 'a'))) == "pending@2,2");
  Expect(Events(Type(second, "b\xE2\x82\xAC")) == "pending@2,2");
  Expect(second.Pending()->text.size() == 1022);
  // Typing's first text is cut the same way.
  GridEditor third = Centered();
  const std::string long_text = std::string(1023, 'a') + "\xC3\xA9";
  Expect(Type(third, long_text).events.at(0).text.size() == 1023);
}

void TestAMoveEndsAPendingEditByTypingWithItsTextThenMoves() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, "5")) == "pending@2,2");
  const GridEffects effects = editor.Key(GridKey::kEnter, "", kRoom);
  Expect(Events(effects) == "committed@2,2 selected@3,2");
  Expect(effects.events.at(0).text == "5");
  Expect(!effects.events.at(0).after_input);
  Expect(At(editor) == "3,2");
  Expect(!editor.Pending().has_value());
  // The commit's text is drawn in its cell until the app sets it.
  Expect(editor.CommitText({.row = 2, .column = 2}).has_value());
  Expect(editor.CommitText({.row = 2, .column = 2})->text == "5");
  Expect(!editor.CommitText({.row = 2, .column = 2})->after_input);
  Expect(!editor.CommitText({.row = 3, .column = 2}).has_value());
}

void TestAMoveCommitsAnEmptyTypedEditToo() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, "5")) == "pending@2,2");
  Expect(editor.Key(GridKey::kBackSpace, "", kRoom).events.size() == 1);
  const GridEffects effects = editor.Key(GridKey::kTab, "", kRoom);
  Expect(Events(effects) == "committed@2,2 selected@2,3");
  Expect(effects.events.at(0).text.empty());
  Expect(editor.CommitText({.row = 2, .column = 2})->text.empty());
}

void TestAMoveEndsAnF2EditAsACommitFollowingTheInput() {
  GridEditor editor = Centered();
  Expect(Events(editor.Key(GridKey::kF2, "", kRoom)) == "start-edit@2,2");
  Expect(Events(Type(editor, "4")) == "pending@2,2");
  const GridEffects effects = editor.Key(GridKey::kEnter, "", kRoom);
  Expect(Events(effects) == "committed@2,2 selected@3,2");
  Expect(effects.events.at(0).text == "4");
  Expect(effects.events.at(0).after_input);
  Expect(editor.CommitText({.row = 2, .column = 2})->after_input);
  Expect(editor.CommitText({.row = 2, .column = 2})->text == "4");
}

void TestAnF2EditWithNoTextCommitsUnchanged() {
  GridEditor editor = Centered();
  Expect(Events(editor.Key(GridKey::kF2, "", kRoom)) == "start-edit@2,2");
  const GridEffects effects = editor.Key(GridKey::kDown, "", kRoom);
  Expect(effects.events.at(0).text.empty());
  Expect(effects.events.at(0).after_input);
}

void TestEveryMoveKeyEndsAPendingEdit() {
  const auto keys =
      std::to_array<GridKey>({GridKey::kLeft, GridKey::kRight, GridKey::kUp,
                              GridKey::kDown, GridKey::kTab, GridKey::kShiftTab,
                              GridKey::kEnter, GridKey::kShiftEnter});
  for (const GridKey key : keys) {
    GridEditor editor = Centered();
    Expect(Events(Type(editor, "x")) == "pending@2,2");
    const GridEffects effects = editor.Key(key, "", kRoom);
    Expect(effects.events.size() == 2);
    Expect(effects.events.at(0).kind == GridEventKind::kCommitted);
    Expect(effects.events.at(1).kind == GridEventKind::kSelected);
    Expect(!editor.Pending().has_value());
  }
}

void TestAMoveAtTheEdgeCommitsAndTheSelectionStays() {
  GridEditor editor(1000, 26);
  Expect(Press(editor, {.row = 999, .column = 0}).events.size() == 1);
  Expect(Events(Type(editor, "5")) == "pending@999,0");
  const GridEffects effects = editor.Key(GridKey::kEnter, "", kRoom);
  Expect(Events(effects) == "committed@999,0");
  Expect(At(editor) == "999,0");
  Expect(editor.CommitText({.row = 999, .column = 0})->text == "5");
  Expect(!editor.Pending().has_value());
}

void TestAPressOnAnotherCellEndsAPendingEditAndSelectsIt() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, "7")) == "pending@2,2");
  const GridEffects effects = Press(editor, {.row = 5, .column = 1});
  Expect(Events(effects) == "committed@2,2 selected@5,1");
  Expect(At(editor) == "5,1");
  Expect(effects.focus == GridFocus::kGrid);
}

void TestAPressOnAHeaderDuringAPendingEditChangesNothing() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, "7")) == "pending@2,2");
  const GridEffects effects = editor.Press(
      {.kind = GridHit::Kind::kHeader, .cell = {.row = 0, .column = 0}}, 1, "",
      kRoom);
  Expect(effects.events.empty());
  Expect(editor.Pending().has_value());
}

void TestAMoveEndingAPendingEditNeedsRoomForBothEvents() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, "7")) == "pending@2,2");
  Expect(editor.Key(GridKey::kDown, "", 1).events.empty());
  Expect(Press(editor, {.row = 0, .column = 0}, 1, 1).events.empty());
  Expect(editor.Pending().has_value());
  Expect(At(editor) == "2,2");
  Expect(editor.Key(GridKey::kDown, "", 2).events.size() == 2);
}

void TestAMoveAtTheEdgeNeedsRoomForTheCommitAlone() {
  GridEditor editor(2, 2);
  Expect(Events(Type(editor, "7")) == "pending@0,0");
  Expect(editor.Key(GridKey::kLeft, "", 0).events.empty());
  Expect(editor.Pending().has_value());
  Expect(Events(editor.Key(GridKey::kLeft, "", 1)) == "committed@0,0");
}

void TestTypedTextAndBackSpaceNeedOneEventOfRoom() {
  GridEditor editor = Centered();
  Expect(Type(editor, "a", 0).events.empty());
  Expect(Events(Type(editor, "a", 1)) == "pending@2,2");
  Expect(Type(editor, "b", 0).events.empty());
  Expect(editor.Key(GridKey::kBackSpace, "", 0).events.empty());
  Expect(editor.Key(GridKey::kEscape, "", 0).events.empty());
  Expect(editor.Pending()->text == "a");
  Expect(Events(editor.Key(GridKey::kEscape, "", 1)) == "dropped@2,2");
}

void TestACommitTextIsReplacedByTheNextCommitOfItsCellAndDroppedOnItsSet() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, "1")) == "pending@2,2");
  Expect(editor.Key(GridKey::kEnter, "", kRoom).events.size() == 2);
  Expect(Events(editor.Key(GridKey::kShiftEnter, "", kRoom)) == "selected@2,2");
  Expect(Events(Type(editor, "2")) == "pending@2,2");
  Expect(editor.Key(GridKey::kEnter, "", kRoom).events.size() == 2);
  Expect(editor.Commits() == 1);
  Expect(editor.CommitText({.row = 2, .column = 2})->text == "2");
  const auto set = std::to_array<CellPos>(
      {{.row = 9, .column = 9}, {.row = 1, .column = 1}});
  editor.CellsSet(set);
  Expect(editor.Commits() == 1);
  const auto set_it = std::to_array<CellPos>({{.row = 2, .column = 2}});
  editor.CellsSet(set_it);
  Expect(editor.Commits() == 0);
}

void TestAfterAMoveBackSpaceActsOnTheNewlySelectedCell() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, "5")) == "pending@2,2");
  Expect(editor.Key(GridKey::kEnter, "", kRoom).events.size() == 2);
  Expect(Events(editor.Key(GridKey::kBackSpace, "", kRoom)) == "cleared@3,2");
}

// ---- The open edit and the app's calls (R20, R23, R34, R49) -------------

// A grid with C3 selected and an edit opened on it in the cell editor, the
// app having seen every event so far.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Opened {
  GridEditor editor = Centered();
  Opened() {
    const auto opened = editor.OpenEdit(
        {.row = 2, .column = 2}, GridField::kCellEditor, "=1", editor.Serial());
    Expect(opened.has_value());
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestOpenEditOpensAFieldHoldingTheTextAndTakesTheFocus() {
  GridEditor editor = Centered();
  const auto opened = editor.OpenEdit(
      {.row = 2, .column = 2}, GridField::kCellEditor, "=1+2", editor.Serial());
  Expect(opened.has_value());
  Expect(opened->field == GridField::kCellEditor);
  Expect(opened->text == "=1+2");
  Expect(opened->effects.focus == GridFocus::kCellEditor);
  Expect(Events(opened->effects) == "opened@2,2");
  Expect(!opened->effects.events.at(0).in_linked_field);
  Expect(editor.OpenField() == GridField::kCellEditor);
}

void TestOpenEditInTheLinkedFieldFocusesIt() {
  GridEditor editor = Centered();
  const auto opened = editor.OpenEdit(
      {.row = 2, .column = 2}, GridField::kLinkedField, "x", editor.Serial());
  Expect(opened.has_value());
  Expect(opened->field == GridField::kLinkedField);
  Expect(opened->effects.focus == GridFocus::kLinkedField);
  Expect(opened->effects.events.at(0).in_linked_field);
  Expect(editor.OpenField() == GridField::kLinkedField);
}

void TestOpenEditTakesEveryBitOfThePendingText() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, "5")) == "pending@2,2");
  // The app saw the first event, then more was typed.
  const std::uint32_t seen = editor.Serial();
  Expect(Events(Type(editor, "67")) == "pending@2,2");
  const auto opened = editor.OpenEdit({.row = 2, .column = 2},
                                      GridField::kCellEditor, "", seen);
  Expect(opened.has_value());
  Expect(opened->text == "567");
  Expect(!editor.Pending().has_value());
}

void TestOpenEditPutsThePendingTextAfterTheAppsText() {
  GridEditor editor = Centered();
  Expect(Events(editor.Key(GridKey::kF2, "", kRoom)) == "start-edit@2,2");
  Expect(Events(Type(editor, "4")) == "pending@2,2");
  const auto opened =
      editor.OpenEdit({.row = 2, .column = 2}, GridField::kCellEditor, "=1+2",
                      editor.Serial() - 1);
  Expect(opened.has_value());
  Expect(opened->text == "=1+24");
}

void TestOpenEditCutsEachTextAt1024BytesOnACharacterBoundary() {
  GridEditor editor = Centered();
  const std::string app_text = std::string(1023, 'a') + "\xC3\xA9";
  const auto opened =
      editor.OpenEdit({.row = 2, .column = 2}, GridField::kCellEditor, app_text,
                      editor.Serial());
  Expect(opened.has_value());
  Expect(opened->text.size() == 1023);
  // A text of exactly 1,024 bytes is whole.
  GridEditor exact = Centered();
  const auto whole =
      exact.OpenEdit({.row = 2, .column = 2}, GridField::kCellEditor,
                     std::string(1022, 'a') + "\xC3\xA9", exact.Serial());
  Expect(whole->text.size() == 1024);
  // The pending text is cut by the room the app's text leaves, the same way.
  GridEditor third = Centered();
  Expect(Events(Type(third, "\xE2\x82\xAC")) == "pending@2,2");
  const auto joined =
      third.OpenEdit({.row = 2, .column = 2}, GridField::kCellEditor,
                     std::string(1022, 'a'), third.Serial());
  Expect(joined.has_value());
  Expect(joined->text.size() == 1022);
}

// An editor with a pending edit typed on C3 and the linked field pressed
// since, and the serial the app had when it asked to open it.
std::uint32_t PressTheLinkedFieldDuringPending(GridEditor &editor) {
  Expect(Events(Type(editor, "5")) == "pending@2,2");
  const std::uint32_t seen = editor.Serial();
  Expect(Events(editor.LinkedFieldPressed(kRoom)) == "start-edit@2,2");
  return seen;
}

void TestOpenEditOpensInTheLinkedFieldWhenItWasPressedDuringPending() {
  GridEditor editor = Centered();
  const std::uint32_t seen = PressTheLinkedFieldDuringPending(editor);
  const auto opened = editor.OpenEdit({.row = 2, .column = 2},
                                      GridField::kCellEditor, "", seen);
  Expect(opened.has_value());
  Expect(opened->field == GridField::kLinkedField);
  Expect(opened->text == "5");
  Expect(opened->effects.focus == GridFocus::kLinkedField);
  Expect(opened->effects.events.at(0).in_linked_field);
}

// Covers: grid-cell-editor R2: with no usable linked field, a press on it
// during the pending edit opens the edit in the cell editor, so the editor and
// its fields agree.
void TestOpenEditStaysInTheCellEditorWhenTheLinkedFieldIsUnusable() {
  GridEditor editor = Centered();
  const std::uint32_t seen = PressTheLinkedFieldDuringPending(editor);
  const auto opened =
      editor.OpenEdit({.row = 2, .column = 2}, GridField::kCellEditor, "", seen,
                      /*linked_usable=*/false);
  Expect(opened.has_value());
  Expect(opened->field == GridField::kCellEditor);
  Expect(editor.OpenField() == GridField::kCellEditor);
  Expect(opened->effects.focus == GridFocus::kCellEditor);
}

void TestOpenEditIsIgnoredOnAnotherCell() {
  GridEditor editor = Centered();
  Expect(!editor
              .OpenEdit({.row = 2, .column = 3}, GridField::kCellEditor, "x",
                        editor.Serial())
              .has_value());
  Expect(!editor.OpenField().has_value());
}

void TestOpenEditIsIgnoredAfterAnUnseenMoveOrDrop() {
  GridEditor editor = Centered();
  const std::uint32_t seen = editor.Serial();
  Expect(Events(editor.Key(GridKey::kDown, "", kRoom)) == "selected@3,2");
  Expect(
      !editor
           .OpenEdit({.row = 2, .column = 2}, GridField::kCellEditor, "", seen)
           .has_value());
  Expect(
      !editor
           .OpenEdit({.row = 3, .column = 2}, GridField::kCellEditor, "", seen)
           .has_value());
  GridEditor dropping = Centered();
  Expect(Events(Type(dropping, "a")) == "pending@2,2");
  const std::uint32_t heard = dropping.Serial();
  Expect(Events(dropping.Key(GridKey::kEscape, "", kRoom)) == "dropped@2,2");
  Expect(
      !dropping
           .OpenEdit({.row = 2, .column = 2}, GridField::kCellEditor, "", heard)
           .has_value());
  // Having seen the drop, the app may open an edit.
  Expect(dropping
             .OpenEdit({.row = 2, .column = 2}, GridField::kCellEditor, "",
                       dropping.Serial())
             .has_value());
}

void TestOpenEditIsNotIgnoredForAnUnseenPendingChangeOrCommitOnTheCell() {
  GridEditor editor = Centered();
  const std::uint32_t seen = editor.Serial();
  Expect(Events(Type(editor, "a")) == "pending@2,2");
  Expect(
      editor.OpenEdit({.row = 2, .column = 2}, GridField::kCellEditor, "", seen)
          .has_value());
}

void TestOpenEditWhileOpenIsIgnored() {
  Opened open;
  Expect(!open.editor
              .OpenEdit({.row = 2, .column = 2}, GridField::kLinkedField,
                        "again", open.editor.Serial())
              .has_value());
  Expect(open.editor.OpenField() == GridField::kCellEditor);
}

void TestSelectMovesTheSelectionAndRevealsItWithNoEvent() {
  GridEditor editor = Centered();
  const GridEffects effects =
      editor.Select({.row = 6, .column = 4}, editor.Serial());
  Expect(effects.events.empty());
  Expect(effects.reveal);
  Expect(effects.redraw);
  Expect(At(editor) == "6,4");
}

void TestSelectDropsAPendingEditAndTellsIt() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, "a")) == "pending@2,2");
  const GridEffects effects =
      editor.Select({.row = 6, .column = 4}, editor.Serial());
  Expect(Events(effects) == "dropped@2,2");
  Expect(!editor.Pending().has_value());
  Expect(At(editor) == "6,4");
}

void TestSelectIsIgnoredAfterAnUnseenMoveEditStartOrPendingChange() {
  {
    GridEditor editor = Centered();
    const std::uint32_t seen = editor.Serial();
    Expect(editor.Key(GridKey::kDown, "", kRoom).events.size() == 1);
    Expect(editor.Select({.row = 0, .column = 0}, seen).events.empty());
    Expect(At(editor) == "3,2");
  }
  {
    GridEditor editor = Centered();
    const std::uint32_t seen = editor.Serial();
    Expect(editor.Key(GridKey::kF2, "", kRoom).events.size() == 1);
    const GridEffects effects = editor.Select({.row = 0, .column = 0}, seen);
    Expect(!effects.reveal);
    Expect(At(editor) == "2,2");
    Expect(editor.Pending().has_value());
  }
  {
    GridEditor editor = Centered();
    const std::uint32_t seen = editor.Serial();
    Expect(Events(Type(editor, "a")) == "pending@2,2");
    Expect(!editor.Select({.row = 0, .column = 0}, seen).reveal);
    Expect(At(editor) == "2,2");
    Expect(editor.Pending()->text == "a");
  }
}

void TestSelectIsIgnoredOutsideTheGridAndWhileAnEditIsOpen() {
  GridEditor editor = Centered();
  Expect(!editor.Select({.row = 10, .column = 0}, editor.Serial()).reveal);
  Expect(!editor.Select({.row = 0, .column = 5}, editor.Serial()).reveal);
  Opened open;
  Expect(!open.editor.Select({.row = 0, .column = 0}, open.editor.Serial())
              .reveal);
  Expect(At(open.editor) == "2,2");
}

void TestEditKeysCommitAndMoveWithTheFieldsText() {
  struct Case {
    GridKey key;
    const char *events;
    const char *at;
  };
  const auto cases = std::to_array<Case>({
      {.key = GridKey::kEnter,
       .events = "committed@2,2 selected@3,2",
       .at = "3,2"},
      {.key = GridKey::kShiftEnter,
       .events = "committed@2,2 selected@1,2",
       .at = "1,2"},
      {.key = GridKey::kDown,
       .events = "committed@2,2 selected@3,2",
       .at = "3,2"},
      {.key = GridKey::kUp,
       .events = "committed@2,2 selected@1,2",
       .at = "1,2"},
      {.key = GridKey::kTab,
       .events = "committed@2,2 selected@2,3",
       .at = "2,3"},
      {.key = GridKey::kShiftTab,
       .events = "committed@2,2 selected@2,1",
       .at = "2,1"},
  });
  for (const Case &one : cases) {
    Opened open;
    const GridEffects effects = open.editor.EditKey(one.key, "=A1", kRoom);
    Expect(Events(effects) == one.events);
    Expect(effects.events.at(0).text == "=A1");
    Expect(!effects.events.at(0).after_input);
    Expect(effects.focus == GridFocus::kGrid);
    Expect(At(open.editor) == one.at);
    Expect(!open.editor.OpenField().has_value());
    Expect(open.editor.CommitText({.row = 2, .column = 2})->text == "=A1");
    Expect(!open.editor.CommitText({.row = 2, .column = 2})->after_input);
  }
}

void TestEditKeysAtTheEdgeCommitAndTheSelectionStays() {
  GridEditor editor(3, 3);
  Expect(editor.OpenEdit({.row = 0, .column = 0}, GridField::kCellEditor, "", 0)
             .has_value());
  const GridEffects effects = editor.EditKey(GridKey::kUp, "5", kRoom);
  Expect(Events(effects) == "committed@0,0");
  Expect(effects.focus == GridFocus::kGrid);
  Expect(!editor.OpenField().has_value());
  Expect(At(editor) == "0,0");
}

void TestEscapeCancelsTheOpenEditAndGivesTheGridTheFocus() {
  Opened open;
  const GridEffects effects = open.editor.EditKey(GridKey::kEscape, "x", kRoom);
  Expect(Events(effects) == "cancelled@2,2");
  Expect(effects.focus == GridFocus::kGrid);
  Expect(!open.editor.OpenField().has_value());
  Expect(open.editor.Commits() == 0);
}

void TestLeftRightAndOtherKeysAreLeftToTheField() {
  Opened open;
  for (const GridKey key :
       {GridKey::kLeft, GridKey::kRight, GridKey::kBackSpace, GridKey::kF2,
        GridKey::kOther, GridKey::kText, GridKey::kDelete}) {
    const GridEffects effects = open.editor.EditKey(key, "x", kRoom);
    Expect(effects.events.empty());
    Expect(effects.focus == GridFocus::kNone);
  }
  Expect(open.editor.OpenField().has_value());
}

void TestEditKeysNeedRoomForTheirEvents() {
  Opened open;
  Expect(open.editor.EditKey(GridKey::kEnter, "x", 1).events.empty());
  Expect(open.editor.EditKey(GridKey::kEscape, "x", 0).events.empty());
  Expect(open.editor.OpenField().has_value());
  Expect(Events(open.editor.EditKey(GridKey::kEscape, "x", 1)) ==
         "cancelled@2,2");
}

void TestEditKeysWhileNoEditIsOpenDoNothing() {
  GridEditor editor = Centered();
  Expect(editor.EditKey(GridKey::kEnter, "x", kRoom).events.empty());
  Expect(editor.EditKey(GridKey::kEscape, "x", kRoom).events.empty());
}

void TestAPressOnAnotherCellCommitsTheOpenEditAndSelectsIt() {
  Opened open;
  const GridEffects effects = open.editor.Press(
      {.kind = GridHit::Kind::kCell, .cell = {.row = 4, .column = 4}}, 1, "=B2",
      kRoom);
  Expect(Events(effects) == "committed@2,2 selected@4,4");
  Expect(effects.events.at(0).text == "=B2");
  Expect(effects.focus == GridFocus::kGrid);
  Expect(!open.editor.OpenField().has_value());
  Expect(open.editor.CommitText({.row = 2, .column = 2})->text == "=B2");
  Expect(At(open.editor) == "4,4");
}

void TestAPressElsewhereDuringAnOpenEditChangesNothingNotEvenTheFocus() {
  Opened open;
  const std::uint32_t serial = open.editor.Serial();
  const GridEffects on_cell = open.editor.Press(
      {.kind = GridHit::Kind::kCell, .cell = {.row = 2, .column = 2}}, 2, "x",
      kRoom);
  Expect(on_cell.events.empty());
  Expect(on_cell.focus == GridFocus::kNone);
  for (const auto kind : {GridHit::Kind::kHeader, GridHit::Kind::kNone}) {
    const GridEffects effects = open.editor.Press(
        {.kind = kind, .cell = {.row = 0, .column = 0}}, 1, "x", kRoom);
    Expect(effects.events.empty());
    Expect(effects.focus == GridFocus::kNone);
  }
  Expect(open.editor.OpenField().has_value());
  Expect(open.editor.Serial() == serial);
}

void TestAPressOnAnotherCellDuringAnOpenEditNeedsRoomForTwoEvents() {
  Opened open;
  const GridEffects effects = open.editor.Press(
      {.kind = GridHit::Kind::kCell, .cell = {.row = 4, .column = 4}}, 1, "x",
      1);
  Expect(effects.events.empty());
  Expect(effects.focus == GridFocus::kNone);
  Expect(open.editor.OpenField().has_value());
}

void TestAPressOnAFieldFocusesIt() {
  Opened open;
  Expect(open.editor.FieldPressed(GridField::kLinkedField).focus ==
         GridFocus::kLinkedField);
  Expect(open.editor.FieldPressed(GridField::kCellEditor).focus ==
         GridFocus::kCellEditor);
  GridEditor editor = Centered();
  Expect(editor.FieldPressed(GridField::kLinkedField).focus ==
         GridFocus::kNone);
}

void TestEndEditCommitsTheOpenEditWithNoMove() {
  Opened open;
  const GridEffects effects = open.editor.EndEdit("=9");
  Expect(Events(effects) == "committed@2,2");
  Expect(effects.events.at(0).text == "=9");
  Expect(effects.focus == GridFocus::kGrid);
  Expect(At(open.editor) == "2,2");
  Expect(!open.editor.OpenField().has_value());
  Expect(open.editor.CommitText({.row = 2, .column = 2})->text == "=9");
}

void TestEndEditWithNoEditOpenDoesNothing() {
  GridEditor editor = Centered();
  Expect(editor.EndEdit("x").events.empty());
}

void TestAfterACommitTypingStartsAnEditOnTheNewlySelectedCell() {
  Opened open;
  Expect(open.editor.EditKey(GridKey::kEnter, "5", kRoom).events.size() == 2);
  Expect(Events(Type(open.editor, "6")) == "pending@3,2");
}

void TestResizeKeepsTheSelectionInsideAndDropsCommitTextsPastIt() {
  GridEditor editor = Centered();
  Expect(Events(Type(editor, "5")) == "pending@2,2");
  Expect(editor.Key(GridKey::kEnter, "", kRoom).events.size() == 2);
  editor.Resize(3, 5);
  Expect(At(editor) == "2,2");
  Expect(editor.CommitText({.row = 2, .column = 2}).has_value());
  editor.Resize(2, 1);
  Expect(At(editor) == "1,0");
  Expect(editor.Commits() == 0);
  Expect(editor.Key(GridKey::kDown, "", kRoom).events.empty());
}

// NOLINTEND(bugprone-unchecked-optional-access)
}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestANewGridSelectsA1();
  TestArrowsTabAndEnterMoveTheSelection();
  TestAMoveRevealsAndRedraws();
  TestAMovePastTheSheetsEdgeLeavesTheSelectionAndTellsNothing();
  TestAPressOnACellSelectsItAndTakesTheFocus();
  TestAPressOnTheSelectedCellOnlyFocuses();
  TestAPressOnAHeaderOrPastTheSheetChangesNothingButTheFocus();
  TestOtherKeysChangeNothing();
  TestBackSpaceAndDeleteClearTheSelectedCell();
  TestEachEventNamesItsCellAndTakesTheNextSerial();
  TestAKeyWithLessRoomThanItNeedsTakesNoEffect();
  TestTypingStartsAPendingEditAndTellsTheWholeTextEachTime();
  TestF2StartsAPendingEditHoldingNoText();
  TestAPressOfCount2StartsAPendingEditOnTheSelectedCell();
  TestALinkedFieldPressStartsAPendingEditInTheLinkedField();
  TestALinkedFieldPressDuringAPendingEditTellsAgainAndKeepsTheText();
  TestBackSpaceRemovesTheLastCharacterOfThePendingText();
  TestDeleteAndF2DoNothingDuringAPendingEdit();
  TestAPressOnTheSelectedCellDuringAPendingEditChangesNothing();
  TestEscapeDropsAPendingEdit();
  TestPendingTextStopsAt1024Bytes();
  TestTextPastTheLimitIsTakenToACharacterBoundary();
  TestAMoveEndsAPendingEditByTypingWithItsTextThenMoves();
  TestAMoveCommitsAnEmptyTypedEditToo();
  TestAMoveEndsAnF2EditAsACommitFollowingTheInput();
  TestAnF2EditWithNoTextCommitsUnchanged();
  TestEveryMoveKeyEndsAPendingEdit();
  TestAMoveAtTheEdgeCommitsAndTheSelectionStays();
  TestAPressOnAnotherCellEndsAPendingEditAndSelectsIt();
  TestAPressOnAHeaderDuringAPendingEditChangesNothing();
  TestAMoveEndingAPendingEditNeedsRoomForBothEvents();
  TestAMoveAtTheEdgeNeedsRoomForTheCommitAlone();
  TestTypedTextAndBackSpaceNeedOneEventOfRoom();
  TestACommitTextIsReplacedByTheNextCommitOfItsCellAndDroppedOnItsSet();
  TestAfterAMoveBackSpaceActsOnTheNewlySelectedCell();
  TestOpenEditOpensAFieldHoldingTheTextAndTakesTheFocus();
  TestOpenEditInTheLinkedFieldFocusesIt();
  TestOpenEditTakesEveryBitOfThePendingText();
  TestOpenEditPutsThePendingTextAfterTheAppsText();
  TestOpenEditCutsEachTextAt1024BytesOnACharacterBoundary();
  TestOpenEditOpensInTheLinkedFieldWhenItWasPressedDuringPending();
  TestOpenEditStaysInTheCellEditorWhenTheLinkedFieldIsUnusable();
  TestOpenEditIsIgnoredOnAnotherCell();
  TestOpenEditIsIgnoredAfterAnUnseenMoveOrDrop();
  TestOpenEditIsNotIgnoredForAnUnseenPendingChangeOrCommitOnTheCell();
  TestOpenEditWhileOpenIsIgnored();
  TestSelectMovesTheSelectionAndRevealsItWithNoEvent();
  TestSelectDropsAPendingEditAndTellsIt();
  TestSelectIsIgnoredAfterAnUnseenMoveEditStartOrPendingChange();
  TestSelectIsIgnoredOutsideTheGridAndWhileAnEditIsOpen();
  TestEditKeysCommitAndMoveWithTheFieldsText();
  TestEditKeysAtTheEdgeCommitAndTheSelectionStays();
  TestEscapeCancelsTheOpenEditAndGivesTheGridTheFocus();
  TestLeftRightAndOtherKeysAreLeftToTheField();
  TestEditKeysNeedRoomForTheirEvents();
  TestEditKeysWhileNoEditIsOpenDoNothing();
  TestAPressOnAnotherCellCommitsTheOpenEditAndSelectsIt();
  TestAPressElsewhereDuringAnOpenEditChangesNothingNotEvenTheFocus();
  TestAPressOnAnotherCellDuringAnOpenEditNeedsRoomForTwoEvents();
  TestAPressOnAFieldFocusesIt();
  TestEndEditCommitsTheOpenEditWithNoMove();
  TestEndEditWithNoEditOpenDoesNothing();
  TestAfterACommitTypingStartsAnEditOnTheNewlySelectedCell();
  TestResizeKeepsTheSelectionInsideAndDropsCommitTextsPastIt();
  return check_status();
}
