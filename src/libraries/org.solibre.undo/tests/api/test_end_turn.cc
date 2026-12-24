// Covers: app-framework R4
//
// The stack knows no event loop: its owner ends each turn, and what
// toolkit-parts R44 and R47 say of one event-loop turn holds of the time
// between two such calls: a turn's registrations make one step, groups still
// open close, and `OnChanged` runs once when can-undo, can-redo, either name
// or clean changed.
#include <functional>
#include <string>

#include <solibre/undo/error.h>
#include <solibre/undo/undo_stack.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/turns.h"

namespace {

using solibre::testing::Expect;
using solibre::undo::Error;
using solibre::undo::UndoResult;
using solibre::undo::UndoStack;
using solibre::undo::testing::InTurns;

// A reversal that changes a count, which the cases read.
std::function<UndoResult()> Counts(int &count) {
  return [&count] {
    ++count;
    return UndoResult::kChanged;
  };
}

void TestATurnsRegistrationsMakeOneStepOnceTheTurnEnds() {
  UndoStack stack;
  int undone = 0;
  Expect(stack.Register("First", Counts(undone)).has_value());
  Expect(stack.Register("Second", Counts(undone)).has_value());
  // Nothing joins the stack before the turn ends.
  Expect(!stack.CanUndo());
  stack.EndTurn();
  Expect(stack.CanUndo() && stack.UndoName() == "First");
  Expect(stack.Undo().has_value());
  // One step undid both reversals.
  Expect(undone == 2 && !stack.CanUndo());
}

void TestAGroupStillOpenAtTheTurnsEndIsClosed() {
  UndoStack stack;
  int undone = 0;
  Expect(stack.BeginGroup().has_value());
  Expect(stack.Register("Grouped", Counts(undone)).has_value());
  stack.EndTurn();
  Expect(stack.CanUndo());
  // The group is closed: there is none to end, and Undo is no longer refused.
  Expect(stack.EndGroup().error() == Error::kOutOfRange);
  Expect(stack.Undo().has_value() && undone == 1);
}

void TestOnChangedRunsOnceATurnForEachKindOfChange() {
  UndoStack stack;
  int undone = 0;
  int calls = 0;
  stack.OnChanged([&calls] { ++calls; });
  std::string seen;
  InTurns(stack, {[&] {
                    // A step: can-undo changes.
                    Expect(stack.Register("A", Counts(undone)).has_value());
                    Expect(stack.Register("B", Counts(undone)).has_value());
                  },
                  [&] {
                    seen += std::to_string(calls);
                    // Another step: only the name changes.
                    Expect(stack.Register("C", Counts(undone)).has_value());
                  },
                  [&] {
                    seen += std::to_string(calls);
                    // Undo: can-redo and the names change.
                    Expect(stack.Undo().has_value());
                  },
                  [&] {
                    seen += std::to_string(calls);
                    // A clean mark: only clean changes.
                    Expect(stack.SetClean().has_value());
                  },
                  [&] { seen += std::to_string(calls); }});
  // One call at the end of each turn that changed something.
  Expect(seen == "1234");
  Expect(calls == 4);
}

void TestAQuietTurnRunsNoOnChanged() {
  UndoStack stack;
  int calls = 0;
  stack.OnChanged([&calls] { ++calls; });
  // Neither a new stack nor a turn in which nothing happened changed anything.
  InTurns(stack, {[] {}, [] {}});
  Expect(calls == 0);
}

}  // namespace

int main() {
  TestATurnsRegistrationsMakeOneStepOnceTheTurnEnds();
  TestAGroupStillOpenAtTheTurnsEndIsClosed();
  TestOnChangedRunsOnceATurnForEachKindOfChange();
  TestAQuietTurnRunsNoOnChanged();
  return check_status();
}
