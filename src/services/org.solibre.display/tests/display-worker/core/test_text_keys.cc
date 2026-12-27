// Covers: text-editor R42
//
// The Text keys and Area keys tables: each row with its modifiers, Super
// either Super key and Alt either Alt key, AltGr and Meta not Alt, a Control
// combination none, and the Area keys only for an area.
#include "scene/text_keys.h"

#include <cstdint>
#include <optional>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "scene/keysyms.h"

namespace {

using solibre::display::Modifiers;
using solibre::display::TextCommand;
using solibre::display::TextCommandOf;
using solibre::display::TextTarget;
using solibre::testing::Expect;
namespace keysym = solibre::display::keysym;

Modifiers None() { return {}; }
Modifiers Alt() { return {.alt = true}; }
Modifiers Super() { return {.super = true}; }
Modifiers Shift() { return {.shift = true}; }
Modifiers Control() { return {.control = true}; }

std::optional<TextCommand> Field(std::uint32_t key, const Modifiers &held) {
  return TextCommandOf(key, held, TextTarget::kField);
}

std::optional<TextCommand> Area(std::uint32_t key, const Modifiers &held) {
  return TextCommandOf(key, held, TextTarget::kArea);
}

void TestLeftAndRightMoveByGraphemesAndWithAltByWords() {
  Expect(Field(keysym::kLeft, None()) == TextCommand::kLeft);
  Expect(Field(keysym::kRight, None()) == TextCommand::kRight);
  Expect(Field(keysym::kLeft, Alt()) == TextCommand::kWordLeft);
  Expect(Field(keysym::kRight, Alt()) == TextCommand::kWordRight);
  Expect(Area(keysym::kLeft, Alt()) == TextCommand::kWordLeft);
}

void TestHomeEndAndSuperLeftRightGoToTheEndsOfTheVisualLine() {
  Expect(Field(keysym::kHome, None()) == TextCommand::kLineStart);
  Expect(Field(keysym::kEnd, None()) == TextCommand::kLineEnd);
  Expect(Field(keysym::kLeft, Super()) == TextCommand::kLineStart);
  Expect(Field(keysym::kRight, Super()) == TextCommand::kLineEnd);
  Expect(Area(keysym::kHome, None()) == TextCommand::kLineStart);
  Expect(Area(keysym::kRight, Super()) == TextCommand::kLineEnd);
}

void TestSuperUpAndDownGoToTheEndsOfTheText() {
  Expect(Field(keysym::kUp, Super()) == TextCommand::kTextStart);
  Expect(Field(keysym::kDown, Super()) == TextCommand::kTextEnd);
  Expect(Area(keysym::kUp, Super()) == TextCommand::kTextStart);
  Expect(Area(keysym::kDown, Super()) == TextCommand::kTextEnd);
}

void TestDeletionsByGraphemeAndWithAltByWord() {
  Expect(Field(keysym::kBackSpace, None()) == TextCommand::kBackspace);
  Expect(Field(keysym::kDelete, None()) == TextCommand::kDelete);
  Expect(Field(keysym::kBackSpace, Alt()) == TextCommand::kWordBackspace);
  Expect(Field(keysym::kDelete, Alt()) == TextCommand::kWordDelete);
}

void TestSuperASelectsAllAndSuperZAndSuperShiftZUndoAndRedo() {
  Expect(Field(keysym::kLowerA, Super()) == TextCommand::kSelectAll);
  Expect(Field(keysym::kUpperA, Super()) == TextCommand::kSelectAll);
  Expect(Field(keysym::kLowerZ, Super()) == TextCommand::kUndo);
  Expect(Field(keysym::kUpperZ, Super()) == TextCommand::kUndo);
  Modifiers redo = Super();
  redo.shift = true;
  Expect(Field(keysym::kUpperZ, redo) == TextCommand::kRedo);
  Expect(Field(keysym::kLowerZ, redo) == TextCommand::kRedo);
  Expect(Area(keysym::kLowerZ, redo) == TextCommand::kRedo);
}

void TestShiftWithAMoveIsStillThatMove() {
  Expect(Field(keysym::kLeft, Shift()) == TextCommand::kLeft);
  Modifiers word = Alt();
  word.shift = true;
  Expect(Field(keysym::kRight, word) == TextCommand::kWordRight);
  Modifiers line = Super();
  line.shift = true;
  Expect(Field(keysym::kLeft, line) == TextCommand::kLineStart);
  Expect(Field(keysym::kEnd, Shift()) == TextCommand::kLineEnd);
}

void TestTheAreaKeysAreAnAreasAlone() {
  Expect(Area(keysym::kUp, None()) == TextCommand::kUp);
  Expect(Area(keysym::kDown, None()) == TextCommand::kDown);
  Expect(Area(keysym::kPageUp, None()) == TextCommand::kPageUp);
  Expect(Area(keysym::kPageDown, None()) == TextCommand::kPageDown);
  Expect(Area(keysym::kUp, Shift()) == TextCommand::kUp);
  Expect(!Field(keysym::kUp, None()).has_value());
  Expect(!Field(keysym::kDown, None()).has_value());
  Expect(!Field(keysym::kPageUp, None()).has_value());
  Expect(!Field(keysym::kPageDown, None()).has_value());
}

void TestAControlCombinationIsNone() {
  for (const std::uint32_t key :
       {keysym::kLeft, keysym::kRight, keysym::kHome, keysym::kEnd,
        keysym::kBackSpace, keysym::kDelete, keysym::kLowerA, keysym::kLowerZ,
        keysym::kUp, keysym::kDown, keysym::kPageUp, keysym::kPageDown}) {
    Expect(!Field(key, Control()).has_value());
    Expect(!Area(key, Control()).has_value());
    Modifiers mixed = Super();
    mixed.control = true;
    Expect(!Area(key, mixed).has_value());
    mixed = Alt();
    mixed.control = true;
    Expect(!Area(key, mixed).has_value());
  }
}

void TestACombinationOfSuperAndAltIsNone() {
  Modifiers both = Super();
  both.alt = true;
  Expect(!Area(keysym::kLeft, both).has_value());
  Expect(!Area(keysym::kLowerA, both).has_value());
  Expect(!Area(keysym::kBackSpace, both).has_value());
}

void TestKeysTheTablesDoNotNameAreNone() {
  Expect(!Field(keysym::kHome, Alt()).has_value());
  Expect(!Field(keysym::kHome, Super()).has_value());
  Expect(!Field(keysym::kBackSpace, Super()).has_value());
  Expect(!Field(keysym::kLowerA, None()).has_value());
  Expect(!Field(keysym::kLowerZ, None()).has_value());
  Expect(!Field(keysym::kLowerA, Alt()).has_value());
  Expect(!Area(keysym::kUp, Alt()).has_value());
  Expect(!Area(keysym::kPageUp, Super()).has_value());
  Expect(!Field(keysym::kSpace, None()).has_value());
  Expect(!Field(keysym::kReturn, Super()).has_value());
  Modifiers all_a = Super();
  all_a.shift = true;
  Expect(!Field(keysym::kLowerA, all_a).has_value());
}

}  // namespace

int main() {
  TestLeftAndRightMoveByGraphemesAndWithAltByWords();
  TestHomeEndAndSuperLeftRightGoToTheEndsOfTheVisualLine();
  TestSuperUpAndDownGoToTheEndsOfTheText();
  TestDeletionsByGraphemeAndWithAltByWord();
  TestSuperASelectsAllAndSuperZAndSuperShiftZUndoAndRedo();
  TestShiftWithAMoveIsStillThatMove();
  TestTheAreaKeysAreAnAreasAlone();
  TestAControlCombinationIsNone();
  TestACombinationOfSuperAndAltIsNone();
  TestKeysTheTablesDoNotNameAreNone();
  return check_status();
}
