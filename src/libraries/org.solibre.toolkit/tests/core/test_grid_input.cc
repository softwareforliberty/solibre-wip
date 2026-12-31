// Covers: spreadsheet R16, R19, R20, R22, file-tracking R39
//
// The toolkit's input of a grid: the worker's keys mapped to the keys a grid
// acts on, and given with the presses to the grid's editor.
#include "core/grid_input.h"

#include <cstdint>
#include <optional>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/grid_editor.h"
#include "protocol/app.h"
#include "scene/grid_geometry.h"
#include "scene/grid_keys.h"
#include "scene/keysyms.h"

// The bits of a key's modifiers, as the protocol gives them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,bugprone-unchecked-optional-access)
namespace {

namespace app = solibre::display::protocol::app;
namespace keysym = solibre::display::keysym;
using solibre::display::GridEventKind;
using solibre::display::GridKey;
using solibre::display::scene::CellPos;
using solibre::testing::Expect;
using solibre::toolkit::detail::EditKeyOf;
using solibre::toolkit::detail::GridInput;
using solibre::toolkit::detail::GridKeyOf;

constexpr std::uint8_t kSuper = 1;
constexpr std::uint8_t kShift = 2;
constexpr std::uint8_t kAlt = 4;
constexpr std::uint8_t kControl = 8;

app::Key KeyOf(std::uint32_t keysym, std::uint8_t modifiers = 0,
               const std::string &text = {}) {
  app::Key key;
  key.keysym = keysym;
  key.modifiers = modifiers;
  key.text = text;
  return key;
}

void TestAnArrowIsAGridKey() {
  Expect(GridKeyOf(KeyOf(keysym::kLeft)) == GridKey::kLeft);
}

void TestEveryArrowIsAGridKey() {
  Expect(GridKeyOf(KeyOf(keysym::kRight)) == GridKey::kRight);
  Expect(GridKeyOf(KeyOf(keysym::kUp)) == GridKey::kUp);
  Expect(GridKeyOf(KeyOf(keysym::kDown)) == GridKey::kDown);
}

void TestTabAndEnterMoveWithOrWithoutShift() {
  Expect(GridKeyOf(KeyOf(keysym::kTab)) == GridKey::kTab);
  Expect(GridKeyOf(KeyOf(keysym::kTab, kShift)) == GridKey::kShiftTab);
  Expect(GridKeyOf(KeyOf(keysym::kIsoLeftTab)) == GridKey::kShiftTab);
  Expect(GridKeyOf(KeyOf(keysym::kReturn)) == GridKey::kEnter);
  Expect(GridKeyOf(KeyOf(keysym::kKeypadEnter, kShift)) ==
         GridKey::kShiftEnter);
}

void TestEditingKeysAreGridKeys() {
  Expect(GridKeyOf(KeyOf(keysym::kBackSpace)) == GridKey::kBackSpace);
  Expect(GridKeyOf(KeyOf(keysym::kDelete)) == GridKey::kDelete);
  Expect(GridKeyOf(KeyOf(keysym::kF2)) == GridKey::kF2);
  Expect(GridKeyOf(KeyOf(keysym::kEscape)) == GridKey::kEscape);
}

void TestPrintableTextIsAGridKeyAndOtherKeysAreNot() {
  Expect(GridKeyOf(KeyOf(0x61, 0, "a")) == GridKey::kText);
  Expect(GridKeyOf(KeyOf(0x61, kShift, "A")) == GridKey::kText);
  Expect(!GridKeyOf(KeyOf(0xffbe)));
  Expect(!GridKeyOf(KeyOf(0x61, 0, "\x01")));
}

void TestAHeldControlSuperOrAltMakesNoGridKey() {
  Expect(!GridKeyOf(KeyOf(keysym::kLeft, kControl)));
  Expect(!GridKeyOf(KeyOf(keysym::kReturn, kSuper)));
  Expect(!GridKeyOf(KeyOf(keysym::kEscape, kAlt)));
  Expect(!GridKeyOf(KeyOf(0x61, kControl, "a")));
}

void TestAnOpenEditsFieldTakesOnlyTheKeysThatEndOrLeaveIt() {
  Expect(EditKeyOf(KeyOf(keysym::kReturn)) == GridKey::kEnter);
  Expect(EditKeyOf(KeyOf(keysym::kTab, kShift)) == GridKey::kShiftTab);
  Expect(EditKeyOf(KeyOf(keysym::kEscape)) == GridKey::kEscape);
  Expect(EditKeyOf(KeyOf(keysym::kUp)) == GridKey::kUp);
  Expect(EditKeyOf(KeyOf(keysym::kDown)) == GridKey::kDown);
  Expect(!EditKeyOf(KeyOf(keysym::kLeft)));
  Expect(!EditKeyOf(KeyOf(keysym::kDown, kShift)));
  Expect(!EditKeyOf(KeyOf(keysym::kBackSpace)));
  Expect(!EditKeyOf(KeyOf(0x61, 0, "a")));
  Expect(!EditKeyOf(KeyOf(keysym::kReturn, kControl)));
}

void TestAKeyOnTheGridMovesTheSelectionAndIsHeard() {
  GridInput input(10, 10);
  const auto effects = input.Key(KeyOf(keysym::kRight));
  Expect(effects.has_value());
  Expect(input.Editor().Selected() == CellPos{.row = 0, .column = 1});
  Expect(effects->events.size() == 1 &&
         effects->events[0].kind == GridEventKind::kSelected);
  Expect(effects->reveal);
}

void TestAKeyTheGridDoesNotTakeChangesNothing() {
  GridInput input(10, 10);
  Expect(!input.Key(KeyOf(0xffbe)).has_value());
  Expect(!input.Key(KeyOf(keysym::kLeft, kShift)).has_value());
  Expect(input.Editor().Serial() == 0);
}

void TestTypingOnTheGridStartsAPendingEdit() {
  GridInput input(10, 10);
  const auto effects = input.Key(KeyOf(0x61, 0, "a"));
  Expect(effects.has_value());
  const auto pending = input.Editor().Pending();
  Expect(pending.has_value() && pending->text == "a" && pending->by_typing);
}

// Opens an edit of the selected cell in its field, holding `text`.
void OpenEdit(GridInput &input, const std::string &text) {
  const auto opened = input.Editor().OpenEdit(
      input.Editor().Selected(), solibre::display::GridField::kCellEditor, text,
      input.Editor().Serial(), /*linked_usable=*/true);
  Expect(opened.has_value());
}

void TestEnterInAnOpenEditsFieldCommitsItAndMovesDown() {
  GridInput input(10, 10);
  OpenEdit(input, "7");
  const auto effects = input.EditKey(KeyOf(keysym::kReturn), "7");
  Expect(effects.has_value());
  Expect(!input.Editor().OpenField().has_value());
  Expect(input.Editor().Selected() == CellPos{.row = 1, .column = 0});
  Expect(effects->events.size() == 2 &&
         effects->events[0].kind == GridEventKind::kCommitted &&
         effects->events[0].text == "7");
}

void TestAKeyTheFieldDoesNotTakeIsNotTaken() {
  GridInput input(10, 10);
  OpenEdit(input, "7");
  Expect(!input.EditKey(KeyOf(keysym::kLeft), "7").has_value());
  Expect(input.Editor().OpenField().has_value());
}

void TestAPressOnAnotherCellMovesTheSelectionThere() {
  GridInput input(10, 10);
  const solibre::display::scene::GridHit hit{
      .kind = solibre::display::scene::GridHit::Kind::kCell,
      .cell = CellPos{.row = 3, .column = 2}};
  const auto effects = input.Press(hit, 1, "");
  Expect(input.Editor().Selected() == CellPos{.row = 3, .column = 2});
  Expect(effects.focus == solibre::display::GridFocus::kGrid);
}

// Passed at once: LinkedFieldPress and FieldPress hand the editor's calls on.
void TestPressesOnTheLinkedFieldAndTheOpenEditsFieldAreTheEditors() {
  GridInput input(10, 10);
  const auto started = input.LinkedFieldPress();
  Expect(started.events.size() == 1 &&
         started.events[0].kind == GridEventKind::kStartEdit &&
         started.events[0].in_linked_field);
  Expect(input.FieldPress(solibre::display::GridField::kLinkedField).focus ==
         solibre::display::GridFocus::kNone);
  OpenEdit(input, "7");
  Expect(input.FieldPress(solibre::display::GridField::kCellEditor).focus ==
         solibre::display::GridFocus::kCellEditor);
}

void TestShiftWithAnArrowIsNoGridKey() {
  Expect(!GridKeyOf(KeyOf(keysym::kLeft, kShift)));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,bugprone-unchecked-optional-access)

int main() {
  TestAnArrowIsAGridKey();
  TestEveryArrowIsAGridKey();
  TestTabAndEnterMoveWithOrWithoutShift();
  TestEditingKeysAreGridKeys();
  TestPrintableTextIsAGridKeyAndOtherKeysAreNot();
  TestAHeldControlSuperOrAltMakesNoGridKey();
  TestAnOpenEditsFieldTakesOnlyTheKeysThatEndOrLeaveIt();
  TestAKeyOnTheGridMovesTheSelectionAndIsHeard();
  TestAKeyTheGridDoesNotTakeChangesNothing();
  TestTypingOnTheGridStartsAPendingEdit();
  TestEnterInAnOpenEditsFieldCommitsItAndMovesDown();
  TestAKeyTheFieldDoesNotTakeIsNotTaken();
  TestAPressOnAnotherCellMovesTheSelectionThere();
  TestPressesOnTheLinkedFieldAndTheOpenEditsFieldAreTheEditors();
  TestShiftWithAnArrowIsNoGridKey();
  return check_status();
}
