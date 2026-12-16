// Covers: spreadsheet R18, R19, R20, R22, R23, R27, R49
//
// A document's session: the grid's events in, plain grid operations out,
// against a fake grid that records them, with a memory that can fail.
#include "core/sheet_session.h"

#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <solibre/toolkit/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/address.h"
#include "core/document_sheet.h"
#include "core/sheet.h"
#include "sheet_fixtures.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

// jscpd:ignore-start (the usings of a test program)
using solibre::spreadsheet::Address;
using solibre::spreadsheet::AddressText;
using solibre::spreadsheet::DocumentSheet;
using solibre::spreadsheet::InputRecord;
using solibre::spreadsheet::SessionOps;
using solibre::spreadsheet::SheetSession;
using solibre::spreadsheet::testing::At;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::toolkit::FallibleText;
using solibre::toolkit::HeapMemory;
using solibre::toolkit::MemoryPort;
// jscpd:ignore-end

// A grid that records what it is asked, and refuses the cells it is told to.
class FakeGrid final : public SessionOps {
 public:
  explicit FakeGrid(const SheetSession *&session) : session_(&session) {}

  bool SetCell(Address cell) override {
    const std::string name = AddressText(cell);
    log += "set " + name + "\n";
    if (refuse.contains(name)) {
      return false;
    }
    shown[name] = std::string((*session_)->sheet().ShownAt(cell).text());
    return true;
  }
  void Select(Address cell) override {
    log += "select " + AddressText(cell) + "\n";
  }
  // jscpd:ignore-start (the logging fakes write their lines alike)
  void OpenEdit(bool in_bar, std::string_view text) override {
    log += std::string(in_bar ? "open bar [" : "open [") + std::string(text) +
           "]\n";
  }
  // jscpd:ignore-end
  void EndEdit() override { log += "end\n"; }
  void ShowAddress(Address cell) override { address = AddressText(cell); }
  void ShowBar(std::string_view text) override { bar = std::string(text); }
  void Settled(bool ok) override { log += ok ? "settled\n" : "unsettled\n"; }
  void RequestPost() override { log += "post\n"; }
  void Changed() override { ++changes; }

  std::string Take() {
    std::string taken = std::move(log);
    log.clear();
    return taken;
  }

  std::string log;
  std::set<std::string> refuse;
  std::map<std::string, std::string> shown;
  std::string address;
  std::string bar;
  int changes = 0;

 private:
  const SheetSession **session_;
};

struct Fixture {
  explicit Fixture(MemoryPort &memory = HeapMemory())
      : grid(handle), session(*DocumentSheet::Create(memory), memory) {
    handle = &session;
    session.Attach(grid);
  }
  const SheetSession *handle = nullptr;
  FakeGrid grid;
  SheetSession session;
};

void TypeAndCommit(Fixture &f, const char *cell, const char *text) {
  f.session.OnPending(At(cell), text);
  f.session.OnOpened(At(cell), false);
  f.grid.Take();
  f.session.OnCommit(At(cell), false, text);
}

void TestATypedCommitSetsTheCellAndEveryCellItChangedTheCommittedOneFirst() {
  Fixture f;
  TypeAndCommit(f, "A1", "2");
  f.grid.Take();
  f.session.OnPending(At("B1"), "=A1*3");
  f.session.OnOpened(At("B1"), false);
  f.grid.Take();
  f.session.OnCommit(At("B1"), false, "=A1*3");
  Expect(f.grid.Take() == "set B1\n");
  Expect(f.grid.shown["B1"] == "6");
  f.session.OnPending(At("A1"), "5");
  f.session.OnOpened(At("A1"), false);
  f.grid.Take();
  f.session.OnCommit(At("A1"), false, "5");
  Expect(f.grid.Take() == "set A1\nset B1\n");
  Expect(f.grid.shown["B1"] == "15");
  Expect(f.grid.changes >= 3);
}

void TestAnUnchangedCommitStillSetsItsCellAndAddsNoStep() {
  Fixture f;
  f.session.OnClear(At("C3"));
  Expect(f.grid.Take() == "set C3\n");
  Expect(!f.session.CanUndo());
  TypeAndCommit(f, "C3", "x");
  f.grid.Take();
  f.session.OnOpened(At("C3"), false);
  f.session.OnCommit(At("C3"), false, "x");
  Expect(f.grid.Take() == "set C3\n");
  Expect(f.session.CanUndo());
  Expect(f.session.Undo());
  Expect(!f.session.CanUndo());
}

void TestTheAddressBoxAndBarFollowEverySelectionMoveAndCommit() {
  Fixture f;
  TypeAndCommit(f, "A1", "=1+2");
  f.session.OnSelected(At("A2"));
  Expect(f.grid.address == "A2" && f.grid.bar.empty());
  f.session.OnSelected(At("A1"));
  Expect(f.grid.address == "A1" && f.grid.bar == "=1+2");
  f.session.OnClear(At("A1"));
  Expect(f.grid.bar.empty());
}

void TestUndoAndRedoSetTheCellsSelectItAndAreRefusedWhileEditing() {
  Fixture f;
  TypeAndCommit(f, "A1", "1");
  TypeAndCommit(f, "B1", "=A1+1");
  f.grid.Take();
  f.session.OnPending(At("C1"), "x");
  Expect(!f.session.CanUndo() && !f.session.CanRedo());
  Expect(!f.session.Undo());
  f.session.OnDropped(At("C1"));
  f.grid.Take();
  Expect(f.session.CanUndo());
  Expect(f.session.Undo());
  Expect(f.grid.Take() == "set B1\nselect B1\n");
  Expect(f.grid.address == "B1");
  Expect(f.session.CanRedo());
  Expect(f.session.Redo());
  Expect(f.grid.Take() == "set B1\nselect B1\n");
  Expect(f.grid.shown["B1"] == "2");
}

// Covers: spreadsheet R23: the menu's Undo and Redo follow whether an edit is
// under way, so the owner is told when an edit begins and when it ends in any
// way.
void TestTheOwnerIsToldWhenAnEditBeginsAndEndsSoTheMenuFollows() {
  Fixture f;
  TypeAndCommit(f, "A1", "1");
  const int before = f.grid.changes;
  f.session.OnPending(At("A2"), "x");
  Expect(f.grid.changes == before + 1);
  f.session.OnOpened(At("A2"), false);
  Expect(f.grid.changes == before + 1);
  f.session.OnCancel(At("A2"));
  Expect(f.grid.changes == before + 2);
  f.session.OnPending(At("A2"), "y");
  f.session.OnDropped(At("A2"));
  Expect(f.grid.changes == before + 4);
  // Nothing changed, nothing said.
  f.session.OnSelected(At("A3"));
  Expect(f.grid.changes == before + 4);
}

void TestUndoWithNothingToUndoDoesNothing() {
  Fixture f;
  Expect(!f.session.Undo());
  Expect(!f.session.Redo());
  Expect(f.grid.Take().empty());
}

void TestACommitThatCannotBeHeldSetsItsCellThenOpensItAgainFromThePost() {
  FailingMemory memory;
  Fixture f(memory);
  TypeAndCommit(f, "A1", "1");
  f.grid.Take();
  f.session.OnOpened(At("B2"), false);
  memory.FailFrom(1);
  f.session.OnCommit(At("B2"), false, "typed");
  memory.FailFrom(-1);
  Expect(f.grid.Take() == "set B2\npost\n");
  f.session.OnSelected(At("B3"));
  f.grid.Take();
  f.session.OnPost();
  Expect(f.grid.Take() == "select B2\nopen [typed]\n");
  Expect(f.session.sheet().Input(At("B2")).empty());
}

// jscpd:ignore-start (each failing commit is set up alike)
void TestACommitThatCannotBeHeldIsLostWhenTheUserTypedOnBeforeThePost() {
  FailingMemory memory;
  Fixture f(memory);
  f.session.OnOpened(At("B2"), false);
  memory.FailFrom(1);
  f.session.OnCommit(At("B2"), false, "typed");
  memory.FailFrom(-1);
  f.grid.Take();
  f.session.OnPending(At("B3"), "n");
  f.grid.Take();
  f.session.OnPost();
  Expect(f.grid.Take().empty());
}

void TestACommitIsNeverPutIntoAnotherCellWhenTheSelectWasIgnored() {
  FailingMemory memory;
  Fixture f(memory);
  f.session.OnOpened(At("B2"), false);
  memory.FailFrom(1);
  f.session.OnCommit(At("B2"), false, "typed");
  memory.FailFrom(-1);
  f.session.OnPost();
  f.grid.Take();
  // The worker ignored the Select: a commit comes on the cell it was on.
  f.session.OnCommit(At("D4"), false, "elsewhere");
  Expect(f.session.sheet().Input(At("D4")) == "elsewhere");
  Expect(f.session.sheet().Input(At("B2")).empty());
}

// jscpd:ignore-end

void TestASetCellTheGridRefusedIsGivenAgainWithTheNextSets() {
  Fixture f;
  f.grid.refuse = {"A1"};
  TypeAndCommit(f, "A1", "7");
  Expect(f.grid.Take() == "set A1\n");
  f.grid.refuse.clear();
  TypeAndCommit(f, "B1", "8");
  Expect(f.grid.Take() == "set A1\nset B1\n");
  Expect(f.grid.shown["A1"] == "7");
  TypeAndCommit(f, "C1", "9");
  Expect(f.grid.Take() == "set C1\n");
}

void TestARefusedCellStaysKeptUntilItTakes() {
  Fixture f;
  f.grid.refuse = {"A1", "B1"};
  TypeAndCommit(f, "A1", "1");
  TypeAndCommit(f, "B1", "2");
  f.grid.Take();
  f.grid.refuse = {"B1"};
  TypeAndCommit(f, "C1", "3");
  Expect(f.grid.Take() == "set A1\nset B1\nset C1\n");
  f.grid.refuse.clear();
  TypeAndCommit(f, "D1", "4");
  Expect(f.grid.Take() == "set B1\nset D1\n");
}

void TestEveryCellOfALoadedFileIsSetAndTheDocumentIsNotEdited() {
  Fixture f;
  std::vector<InputRecord> records;
  FallibleText a(HeapMemory());
  Expect(a.Assign("1"));
  records.push_back({At("A1"), std::move(a)});
  FallibleText b(HeapMemory());
  Expect(b.Assign("=A1+1"));
  records.push_back({At("C5"), std::move(b)});
  Expect(f.session.Load(records).has_value());
  f.session.SetAllCells();
  Expect(f.grid.Take() == "set A1\nset C5\n");
  Expect(f.grid.shown["C5"] == "2");
  Expect(!f.session.Edited(false));
  Expect(f.session.Edited(true));
}

void TestASettleIsAnsweredOnEveryPath() {
  Fixture f;
  f.session.Settle();
  Expect(f.grid.Take() == "settled\n");
  f.session.OnOpened(At("A1"), false);
  f.session.Settle();
  Expect(f.grid.Take() == "end\n");
  f.session.OnCommit(At("A1"), false, "5");
  Expect(f.grid.Take() == "set A1\nsettled\n");

  FailingMemory memory;
  Fixture g(memory);
  g.session.OnOpened(At("A1"), false);
  g.session.Settle();
  g.grid.Take();
  memory.FailFrom(0);
  g.session.OnCommit(At("A1"), false, "5");
  memory.FailFrom(-1);
  Expect(g.grid.Take() == "set A1\nunsettled\npost\n");
}

void TestADetachedSessionKeepsTheSheetAndAnswersASettle() {
  Fixture f;
  TypeAndCommit(f, "A1", "3");
  f.session.Detach();
  f.grid.Take();
  f.session.OnOpened(At("A1"), false);
  f.session.OnCommit(At("A1"), false, "4");
  f.session.Settle();
  Expect(f.grid.Take().empty());
  Expect(f.session.sheet().Input(At("A1")) == "4");
}

void TestEditedAndMarkSavedFollowTheCommits() {
  Fixture f;
  TypeAndCommit(f, "A1", "3");
  Expect(f.session.Edited(false));
  f.session.MarkSaved();
  Expect(!f.session.Edited(false));
  Expect(f.session.Undo());
  Expect(f.session.Edited(false));
}

void TestEveryAllocationFailingInTurnLeavesTheDocumentAsItWas() {
  long allocations = 0;
  {
    FailingMemory counter;
    {
      Fixture f(counter);
      TypeAndCommit(f, "A1", "1");
      counter.FailFrom(-1);
      f.session.OnOpened(At("B1"), false);
      f.session.OnCommit(At("B1"), false, "=A1+1");
      Expect(f.session.Undo());
      allocations = counter.count();
    }
    Expect(counter.live() == 0);
  }
  for (long at = 0; at < allocations; ++at) {
    FailingMemory memory;
    {
      Fixture f(memory);
      TypeAndCommit(f, "A1", "1");
      memory.FailFrom(at);
      f.session.OnOpened(At("B1"), false);
      f.session.OnCommit(At("B1"), false, "=A1+1");
      (void)f.session.Undo();
      memory.FailFrom(-1);
      // Whatever failed, the document still works.
      f.session.OnPost();
      f.session.OnOpened(At("C1"), false);
      f.session.OnCommit(At("C1"), false, "=A1+5");
      Expect(f.session.sheet().ValueAt(At("C1")).number == 6);
    }
    Expect(memory.live() == 0);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestTheOwnerIsToldWhenAnEditBeginsAndEndsSoTheMenuFollows();
  TestATypedCommitSetsTheCellAndEveryCellItChangedTheCommittedOneFirst();
  TestAnUnchangedCommitStillSetsItsCellAndAddsNoStep();
  TestTheAddressBoxAndBarFollowEverySelectionMoveAndCommit();
  TestUndoAndRedoSetTheCellsSelectItAndAreRefusedWhileEditing();
  TestUndoWithNothingToUndoDoesNothing();
  TestACommitThatCannotBeHeldSetsItsCellThenOpensItAgainFromThePost();
  TestACommitThatCannotBeHeldIsLostWhenTheUserTypedOnBeforeThePost();
  TestACommitIsNeverPutIntoAnotherCellWhenTheSelectWasIgnored();
  TestASetCellTheGridRefusedIsGivenAgainWithTheNextSets();
  TestARefusedCellStaysKeptUntilItTakes();
  TestEveryCellOfALoadedFileIsSetAndTheDocumentIsNotEdited();
  TestASettleIsAnsweredOnEveryPath();
  TestADetachedSessionKeepsTheSheetAndAnswersASettle();
  TestEditedAndMarkSavedFollowTheCommits();
  TestEveryAllocationFailingInTurnLeavesTheDocumentAsItWas();
  return check_status();
}
