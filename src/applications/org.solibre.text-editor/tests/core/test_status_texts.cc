// Covers: toolkit-polish R36
//
// The texts of Text Editor's status bar: the caret's position, the line count
// and the selection's length, in digits with no grouping.
#include "core/status_texts.h"

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are the ones the texts show.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::texteditor::LineCountText;
using solibre::texteditor::PositionText;
using solibre::texteditor::SelectionText;

void TestThePositionIsLnAndCol() {
  Expect(PositionText(4, 12) == "Ln 4, Col 12");
  Expect(PositionText(1, 1) == "Ln 1, Col 1");
}

void TestOneLineIsSingular() { Expect(LineCountText(1) == "1 line"); }

void TestOtherCountsArePlural() {
  Expect(LineCountText(2) == "2 lines");
  Expect(LineCountText(0) == "0 lines");
}

void TestASelectionIsItsLengthSelected() {
  Expect(SelectionText(12) == "12 selected");
  Expect(SelectionText(1) == "1 selected");
}

void TestNoSelectionIsEmpty() { Expect(SelectionText(0).empty()); }

void TestDigitsHaveNoGrouping() {
  Expect(LineCountText(12000) == "12000 lines");
  Expect(PositionText(1234567, 8901) == "Ln 1234567, Col 8901");
  Expect(SelectionText(1000000) == "1000000 selected");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestThePositionIsLnAndCol();
  TestOneLineIsSingular();
  TestOtherCountsArePlural();
  TestASelectionIsItsLengthSelected();
  TestNoSelectionIsEmpty();
  TestDigitsHaveNoGrouping();
  return check_status();
}
