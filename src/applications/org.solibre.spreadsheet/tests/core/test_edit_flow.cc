// Covers: spreadsheet R19, R20, R21, R22, R27, R49
//
// The app's view of the grid's editing: from each event, on the event's own
// cell, what to ask of the grid next.
#include "core/edit_flow.h"

#include <string>

#include <solibre/memory/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "edit_fixtures.h"
#include "sheet_fixtures.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

using solibre::memory::HeapMemory;
using solibre::spreadsheet::EditFlow;
using solibre::spreadsheet::EditIn;
using solibre::spreadsheet::testing::At;
using solibre::spreadsheet::testing::LoggingSink;
using solibre::spreadsheet::testing::Typed;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;

// A sheet with `A1` holding `=1+2` and `B2` holding two lines.
struct Fixture {
  Fixture() : flow(t.sheet(), HeapMemory()) {
    t.Put("A1", "=1+2");
    t.Put("B2", "one\r\ntwo\nthree\rfour");
  }
  Typed t;
  EditFlow flow;
  LoggingSink sink;
};

void TestAnEditStartedOnACellOpensWithItsInputAndLineBreaksAsSpaces() {
  Fixture f;
  f.flow.OnSelected(At("B2"), f.sink);
  f.flow.OnStartEdit(At("B2"), EditIn::kCell, f.sink);
  Expect(f.sink.Take() == "open [one two three four]\n");
  Fixture g;
  g.flow.OnSelected(At("A1"), g.sink);
  g.flow.OnStartEdit(At("A1"), EditIn::kFormulaBar, g.sink);
  Expect(g.sink.Take() == "open bar [=1+2]\n");
}

void TestAnEditStartedOnAnEventsCellNeverUsesAnotherSelection() {
  Fixture f;
  f.flow.OnSelected(At("C3"), f.sink);
  f.flow.OnStartEdit(At("A1"), EditIn::kCell, f.sink);
  Expect(f.sink.Take() == "open [=1+2]\n");
}

void TestTypingOpensAnEmptyEditOnceForTheCell() {
  Fixture f;
  f.flow.OnPending(At("A1"), "5", f.sink);
  Expect(f.sink.Take() == "open []\n");
  f.flow.OnPending(At("A1"), "56", f.sink);
  Expect(f.sink.Take().empty());
  f.flow.OnOpened(At("A1"), f.sink);
  f.flow.OnPending(At("A1"), "567", f.sink);
  Expect(f.sink.Take().empty());
}

void TestAnEditStartedWhileOneIsAskedOrOpenIsLeftToTheWorker() {
  Fixture f;
  f.flow.OnStartEdit(At("A1"), EditIn::kCell, f.sink);
  f.sink.Take();
  f.flow.OnStartEdit(At("A1"), EditIn::kFormulaBar, f.sink);
  Expect(f.sink.Take().empty());
  f.flow.OnOpened(At("A1"), f.sink);
  f.flow.OnStartEdit(At("A1"), EditIn::kFormulaBar, f.sink);
  Expect(f.sink.Take().empty());
}

void TestACommitIsTheTextOnTheEventsCell() {
  Fixture f;
  f.flow.OnOpened(At("C3"), f.sink);
  f.flow.OnCommit(At("C3"), false, "hello", f.sink);
  Expect(f.sink.Take() == "commit C3 [hello]\n");
  f.flow.OnSelected(At("C4"), f.sink);
  Expect(f.sink.Take().empty());
}

void TestACommitAfterInputFollowsTheInputAndIsCutAt1024OnACharacter() {
  Fixture f;
  f.flow.OnCommit(At("A1"), true, "+4", f.sink);
  Expect(f.sink.Take() == "commit A1 [=1+2+4]\n");
  // Only past 1,024 bytes is it cut, on a character boundary.
  Typed t;
  t.Put("A1", std::string(1020, 'x'));
  EditFlow flow(t.sheet(), HeapMemory());
  flow.OnCommit(At("A1"), true, "abcd", f.sink);
  Expect(f.sink.Take() == "commit A1 [" + std::string(1020, 'x') + "abcd]\n");
  flow.OnCommit(At("A1"), true, "abcde", f.sink);
  Expect(f.sink.Take() == "commit A1 [" + std::string(1020, 'x') + "abcd]\n");
  flow.OnCommit(At("A1"), true, "abc\xC3\xA9", f.sink);
  Expect(f.sink.Take() == "commit A1 [" + std::string(1020, 'x') + "abc]\n");
  flow.OnCommit(At("A1"), false, std::string(1100, 'y'), f.sink);
  Expect(f.sink.Take() == "commit A1 [" + std::string(1024, 'y') + "]\n");
}

void TestAClearCommitsNothingToTheEventsCell() {
  Fixture f;
  f.flow.OnClear(At("A1"), f.sink);
  Expect(f.sink.Take() == "commit A1 []\n");
}

// Covers: spreadsheet R49
void TestAClearThatIsNotHeldShowsTheCellAgainAndReopensNothing() {
  Fixture f;
  f.sink.holds = false;
  f.flow.OnClear(At("A1"), f.sink);
  Expect(f.sink.Take() == "commit A1 []\nagain A1\n");
  f.flow.OnSelected(At("B1"), f.sink);
  f.flow.OnPost(f.sink);
  Expect(f.sink.Take().empty());
  Expect(!f.flow.Busy());
}

void TestAMoveOrADropEndsWhatWasAskedAndAnswersASettle() {
  Fixture f;
  f.flow.OnPending(At("A1"), "x", f.sink);
  Expect(f.flow.Busy());
  f.sink.Take();
  f.flow.Settle(f.sink);
  Expect(f.sink.Take().empty());  // an edit is asked: it waits for the open
  f.flow.OnSelected(At("A2"), f.sink);
  Expect(f.sink.Take() == "settled\n");
  Expect(!f.flow.Busy());

  Fixture g;
  g.flow.OnPending(At("A1"), "x", g.sink);
  g.sink.Take();
  g.flow.Settle(g.sink);
  g.flow.OnDropped(At("A1"), g.sink);
  Expect(g.sink.Take() == "settled\n");
}

void TestAnEventOnAnotherCellMeansTheAskedOpenWasIgnored() {
  Fixture f;
  f.flow.OnPending(At("A1"), "x", f.sink);
  f.sink.Take();
  f.flow.Settle(f.sink);
  f.flow.OnPending(At("B1"), "y", f.sink);
  Expect(f.sink.Take() == "settled\nopen []\n");
}

void TestASettleWithNothingOpenOrAskedIsAnsweredAtOnce() {
  Fixture f;
  f.flow.Settle(f.sink);
  Expect(f.sink.Take() == "settled\n");
  f.flow.Settle(f.sink);
  Expect(f.sink.Take() == "settled\n");
}

void TestASettleWithAnEditOpenEndsItAndIsAnsweredByTheCommitOrCancel() {
  Fixture f;
  f.flow.OnOpened(At("A1"), f.sink);
  f.flow.Settle(f.sink);
  Expect(f.sink.Take() == "end\n");
  f.flow.OnCommit(At("A1"), false, "7", f.sink);
  Expect(f.sink.Take() == "commit A1 [7]\nsettled\n");

  Fixture g;
  g.flow.OnOpened(At("A1"), g.sink);
  g.flow.Settle(g.sink);
  g.sink.Take();
  g.flow.OnCancel(At("A1"), g.sink);
  Expect(g.sink.Take() == "settled\n");
}

void TestASettleWhileAnEditIsAskedEndsItAsSoonAsItOpens() {
  Fixture f;
  f.flow.OnStartEdit(At("A1"), EditIn::kCell, f.sink);
  f.sink.Take();
  f.flow.Settle(f.sink);
  Expect(f.sink.Take().empty());
  f.flow.OnOpened(At("A1"), f.sink);
  Expect(f.sink.Take() == "end\n");
  f.flow.OnCommit(At("A1"), true, "", f.sink);
  Expect(f.sink.Take() == "commit A1 [=1+2]\nsettled\n");
}

void TestACommitThatIsNotHeldAnswersASettleFalseAndAsksForAPost() {
  Fixture f;
  f.flow.OnOpened(At("A1"), f.sink);
  f.flow.Settle(f.sink);
  f.sink.Take();
  f.sink.holds = false;
  f.flow.OnCommit(At("A1"), false, "9", f.sink);
  Expect(f.sink.Take() == "commit A1 [9]\nagain A1\nunsettled\npost\n");
}

void TestAFailedCommitReopensOnItsCellWhenNothingCameAfterIt() {
  Fixture f;
  f.sink.holds = false;
  f.flow.OnCommit(At("B3"), false, "lost?", f.sink);
  f.flow.OnSelected(At("B4"), f.sink);
  f.sink.Take();
  f.flow.OnPost(f.sink);
  Expect(f.sink.Take() == "select B3\nopen [lost?]\n");
  // The edit was asked, so the worker's open is awaited.
  Expect(f.flow.Busy());
}

void TestAFailedCommitIsNotReopenedAfterALaterCommitEditOrPendingText() {
  for (int later = 0; later < 4; ++later) {
    Fixture f;
    f.sink.holds = false;
    f.flow.OnCommit(At("B3"), false, "lost", f.sink);
    f.sink.holds = true;
    f.sink.Take();
    switch (later) {
      case 0:
        f.flow.OnCommit(At("B4"), false, "next", f.sink);
        break;
      case 1:
        f.flow.OnStartEdit(At("B4"), EditIn::kCell, f.sink);
        break;
      case 2:
        f.flow.OnPending(At("B4"), "t", f.sink);
        break;
      default:
        f.flow.OnClear(At("B4"), f.sink);
        break;
    }
    f.sink.Take();
    f.flow.OnPost(f.sink);
    Expect(f.sink.Take().empty());
  }
}

void TestAPostWithNothingFailedDoesNothing() {
  Fixture f;
  f.flow.OnPost(f.sink);
  Expect(f.sink.Take().empty());
}

void TestWhatCannotBeBuiltIsNotAskedAndASettleIsStillAnswered() {
  FailingMemory memory;
  Typed t;
  t.Put("A1", "=1+2");
  EditFlow flow(t.sheet(), memory);
  LoggingSink sink;
  memory.FailFrom(0);
  flow.OnStartEdit(At("A1"), EditIn::kCell, sink);
  Expect(sink.Take().empty());
  Expect(!flow.Busy());
  flow.Settle(sink);
  Expect(sink.Take() == "settled\n");
  // A commit's text that cannot be built is a commit that cannot be held.
  flow.OnCommit(At("A1"), false, "x", sink);
  Expect(sink.Take() == "again A1\npost\n");
  memory.FailFrom(-1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestAnEditStartedOnACellOpensWithItsInputAndLineBreaksAsSpaces();
  TestAnEditStartedOnAnEventsCellNeverUsesAnotherSelection();
  TestTypingOpensAnEmptyEditOnceForTheCell();
  TestAnEditStartedWhileOneIsAskedOrOpenIsLeftToTheWorker();
  TestACommitIsTheTextOnTheEventsCell();
  TestACommitAfterInputFollowsTheInputAndIsCutAt1024OnACharacter();
  TestAClearCommitsNothingToTheEventsCell();
  TestAClearThatIsNotHeldShowsTheCellAgainAndReopensNothing();
  TestAMoveOrADropEndsWhatWasAskedAndAnswersASettle();
  TestAnEventOnAnotherCellMeansTheAskedOpenWasIgnored();
  TestASettleWithNothingOpenOrAskedIsAnsweredAtOnce();
  TestASettleWithAnEditOpenEndsItAndIsAnsweredByTheCommitOrCancel();
  TestASettleWhileAnEditIsAskedEndsItAsSoonAsItOpens();
  TestACommitThatIsNotHeldAnswersASettleFalseAndAsksForAPost();
  TestAFailedCommitReopensOnItsCellWhenNothingCameAfterIt();
  TestAFailedCommitIsNotReopenedAfterALaterCommitEditOrPendingText();
  TestAPostWithNothingFailedDoesNothing();
  TestWhatCannotBeBuiltIsNotAskedAndASettleIsStillAnswered();
  return check_status();
}
