// Covers: spreadsheet R20, R22, R23, R27, R49
//
// A document's sheet with its undo steps and what was saved: each commit,
// clear, undo and redo happens whole, with its step and its edited state, or
// changes nothing.
#include "core/document_sheet.h"

#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/address.h"
#include "core/sheet.h"
#include "core/value.h"
#include "sheet_fixtures.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

// jscpd:ignore-start (the usings of a test program)
using solibre::spreadsheet::DocumentSheet;
using solibre::spreadsheet::InputRecord;
using solibre::spreadsheet::Value;
using solibre::spreadsheet::testing::At;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::toolkit::FallibleText;
using solibre::toolkit::HeapMemory;
using solibre::toolkit::MemoryPort;
// jscpd:ignore-end

DocumentSheet Fresh(MemoryPort &memory = HeapMemory()) {
  return *DocumentSheet::Create(memory);
}

std::vector<InputRecord> Records(
    MemoryPort &memory,
    const std::vector<std::pair<const char *, const char *>> &cells) {
  std::vector<InputRecord> records;
  for (const auto &[address, input] : cells) {
    FallibleText text(memory);
    Expect(text.Assign(input));
    records.push_back({At(address), std::move(text)});
  }
  return records;
}

double Num(const DocumentSheet &doc, const char *address) {
  return doc.sheet().ValueAt(At(address)).number;
}

void TestALoadedDocumentIsNotEditedAndHasNothingToUndo() {
  DocumentSheet doc = Fresh();
  std::vector<InputRecord> records =
      Records(HeapMemory(), {{"A1", "1"}, {"B1", "=A1+1"}});
  Expect(doc.Load(records).has_value());
  Expect(Num(doc, "B1") == 2);
  Expect(!doc.Edited(false));
  Expect(!doc.CanUndo() && !doc.CanRedo());
}

void TestACommitIsOneStepAndMakesTheDocumentEdited() {
  DocumentSheet doc = Fresh();
  std::vector<InputRecord> records = Records(HeapMemory(), {{"A1", "1"}});
  Expect(doc.Load(records).has_value());
  const auto changed = doc.Commit(At("A1"), "2");
  Expect(changed.has_value() && !changed->unchanged);
  Expect(doc.Edited(false));
  Expect(doc.CanUndo() && !doc.CanRedo());
  Expect(Num(doc, "A1") == 2);
}

void TestUndoAndRedoSetTheInputBackAndRecalculate() {
  DocumentSheet doc = Fresh();
  Expect(doc.Commit(At("A1"), "1").has_value());
  Expect(doc.Commit(At("B1"), "=A1*10").has_value());
  Expect(doc.Commit(At("A1"), "5").has_value());
  Expect(Num(doc, "B1") == 50);
  const auto undone = doc.Undo();
  Expect(undone.has_value() && undone->done);
  Expect(undone->address == At("A1"));
  Expect(Num(doc, "A1") == 1 && Num(doc, "B1") == 10);
  Expect(doc.CanRedo());
  const auto redone = doc.Redo();
  Expect(redone->done && redone->address == At("A1"));
  Expect(Num(doc, "B1") == 50);
  Expect(!doc.CanRedo());
}

void TestUndoOrRedoWithNothingToDoDoesNothing() {
  DocumentSheet doc = Fresh();
  const auto undo = doc.Undo();
  Expect(undo.has_value() && !undo->done);
  const auto redo = doc.Redo();
  Expect(redo.has_value() && !redo->done);
}

void TestUndoingEveryChangeMakesTheDocumentNotEditedAgain() {
  DocumentSheet doc = Fresh();
  std::vector<InputRecord> records = Records(HeapMemory(), {{"A1", "file"}});
  Expect(doc.Load(records).has_value());
  Expect(doc.Commit(At("A1"), "one").has_value());
  Expect(doc.Commit(At("B1"), "two").has_value());
  Expect(doc.Edited(false));
  Expect(doc.Undo()->done);
  Expect(doc.Edited(false));
  Expect(doc.Undo()->done);
  Expect(!doc.Edited(false));
  Expect(doc.Redo()->done);
  Expect(doc.Edited(false));
}

void TestACellTypedBackToTheFilesInputIsNotEdited() {
  DocumentSheet doc = Fresh();
  std::vector<InputRecord> records = Records(HeapMemory(), {{"A1", "file"}});
  Expect(doc.Load(records).has_value());
  Expect(doc.Commit(At("A1"), "changed").has_value());
  Expect(doc.Commit(At("A1"), "file").has_value());
  Expect(!doc.Edited(false));
  Expect(doc.CanUndo());  // each commit was a step all the same
}

void TestAnUnchangedCommitAddsNoStepAndLeavesEditedAsItWas() {
  DocumentSheet doc = Fresh();
  const auto first = doc.Commit(At("A1"), "x");
  Expect(first.has_value());
  Expect(doc.Undo()->done);
  Expect(!doc.Edited(false) && doc.CanRedo());
  const auto same = doc.Commit(At("B1"), "");
  Expect(same.has_value() && same->unchanged);
  Expect(!doc.Edited(false));
  Expect(doc.CanRedo());  // an unchanged commit drops no redo
  Expect(doc.Commit(At("A1"), "y").has_value());
  const auto again = doc.Commit(At("A1"), "y");
  Expect(again->unchanged);
  Expect(doc.Edited(false));
  Expect(doc.Undo()->done);
  Expect(!doc.CanUndo());
}

void TestAnUntitledDocumentIsEditedWhileAnyCellIsNotEmpty() {
  DocumentSheet doc = Fresh();
  Expect(!doc.Edited(true));
  Expect(doc.Commit(At("C3"), "x").has_value());
  Expect(doc.Edited(true));
  Expect(doc.Commit(At("C3"), "").has_value());
  Expect(!doc.Edited(true));
  Expect(!doc.Edited(false));
}

void TestSavingKeepsTheStepsAndEditedFollowsTheNewFile() {
  DocumentSheet doc = Fresh();
  Expect(doc.Commit(At("A1"), "one").has_value());
  Expect(doc.Edited(false));
  doc.MarkSaved();
  Expect(!doc.Edited(false));
  Expect(doc.CanUndo());
  Expect(doc.Undo()->done);
  Expect(doc.Edited(false));
  Expect(doc.Redo()->done);
  Expect(!doc.Edited(false));
}

void TestAHundredStepsAreKept() {
  DocumentSheet doc = Fresh();
  for (int i = 0; i < 130; ++i) {
    Expect(doc.Commit(At("A1"), std::to_string(i + 1)).has_value());
  }
  int undone = 0;
  while (doc.CanUndo()) {
    Expect(doc.Undo()->done);
    ++undone;
  }
  Expect(undone == 100);
  Expect(Num(doc, "A1") == 30);
}

void TestANewCommitDropsEveryRedo() {
  DocumentSheet doc = Fresh();
  Expect(doc.Commit(At("A1"), "1").has_value());
  Expect(doc.Commit(At("A1"), "2").has_value());
  Expect(doc.Undo()->done);
  Expect(doc.CanRedo());
  Expect(doc.Commit(At("B1"), "x").has_value());
  Expect(!doc.CanRedo());
}

void TestChangedGivesTheCellsToShowAfterUndo() {
  DocumentSheet doc = Fresh();
  Expect(doc.Commit(At("A1"), "1").has_value());
  Expect(doc.Commit(At("B1"), "=A1").has_value());
  Expect(doc.Commit(At("A1"), "2").has_value());
  const auto undone = doc.Undo();
  Expect(undone->changed.shown.size() == 2);
  Expect(undone->changed.shown[0] == At("A1"));
}

void TestClearingIsACommitOfNothingWithItsStep() {
  DocumentSheet doc = Fresh();
  Expect(doc.Commit(At("A1"), "x").has_value());
  Expect(doc.Commit(At("A1"), "").has_value());
  Expect(doc.sheet().Input(At("A1")).empty());
  Expect(doc.Undo()->done);
  Expect(doc.sheet().Input(At("A1")) == "x");
}

// The state a failed change must leave as it was.
std::string State(const DocumentSheet &doc) {
  std::string state;
  for (const char *address : {"A1", "A2", "B1", "C1"}) {
    const Value value = doc.sheet().ValueAt(At(address));
    state += std::string(address) + "=" +
             std::string(doc.sheet().Input(At(address))) + ":" +
             std::to_string(value.number) + ";";
  }
  return state + (doc.CanUndo() ? "U" : "-") + (doc.CanRedo() ? "R" : "-") +
         (doc.Edited(false) ? "E" : "-") + (doc.Edited(true) ? "e" : "-");
}

void Build(DocumentSheet &doc) {
  Expect(doc.Commit(At("A1"), "1").has_value());
  Expect(doc.Commit(At("B1"), "=A1+1").has_value());
  Expect(doc.Commit(At("C1"), "=SUM(A1:B1)").has_value());
  Expect(doc.Commit(At("A1"), "4").has_value());
  Expect(doc.Undo()->done);
}

void TestAChangeThatCannotBeHeldChangesNothingAtAnyAllocation() {
  enum class What { kCommit, kUndo, kRedo, kClear };
  for (const What what :
       {What::kCommit, What::kUndo, What::kRedo, What::kClear}) {
    FailingMemory counter;
    long allocations = 0;
    {
      DocumentSheet doc = Fresh(counter);
      Build(doc);
      counter.FailFrom(-1);
      switch (what) {
        case What::kCommit:
          Expect(doc.Commit(At("A2"), "=A1*100").has_value());
          break;
        case What::kUndo:
          Expect(doc.Undo()->done);
          break;
        case What::kRedo:
          Expect(doc.Redo()->done);
          break;
        case What::kClear:
          Expect(doc.Commit(At("A1"), "").has_value());
          break;
      }
      allocations = counter.count();
    }
    Expect(counter.live() == 0);
    Expect(allocations > 0);
    for (long at = 0; at < allocations; ++at) {
      FailingMemory memory;
      {
        DocumentSheet doc = Fresh(memory);
        Build(doc);
        const std::string before = State(doc);
        memory.FailFrom(at);
        bool failed = false;
        switch (what) {
          case What::kCommit:
            failed = !doc.Commit(At("A2"), "=A1*100").has_value();
            break;
          case What::kUndo:
            failed = !doc.Undo().has_value();
            break;
          case What::kRedo:
            failed = !doc.Redo().has_value();
            break;
          case What::kClear:
            failed = !doc.Commit(At("A1"), "").has_value();
            break;
        }
        memory.FailFrom(-1);
        Expect(failed);
        Expect(State(doc) == before);
        // The step and the baseline are intact: the same change goes through
        // now and undoes cleanly.
        if (what == What::kCommit) {
          Expect(doc.Commit(At("A2"), "=A1*100").has_value());
          Expect(doc.Undo()->done);
          Expect(State(doc).find("A2=:") != std::string::npos);
        }
      }
      Expect(memory.live() == 0);
    }
  }
}

void TestALoadThatCannotBeHeldFailsAndLeaksNothing() {
  FailingMemory counter;
  long allocations = 0;
  {
    DocumentSheet doc = Fresh(counter);
    std::vector<InputRecord> records =
        Records(HeapMemory(), {{"A1", "1"}, {"B1", "=A1"}});
    counter.FailFrom(-1);
    Expect(doc.Load(records).has_value());
    allocations = counter.count();
  }
  Expect(counter.live() == 0);
  for (long at = 0; at < allocations; ++at) {
    FailingMemory memory;
    {
      DocumentSheet doc = Fresh(memory);
      std::vector<InputRecord> records =
          Records(HeapMemory(), {{"A1", "1"}, {"B1", "=A1"}});
      memory.FailFrom(at);
      Expect(!doc.Load(records).has_value());
    }
    Expect(memory.live() == 0);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestALoadedDocumentIsNotEditedAndHasNothingToUndo();
  TestACommitIsOneStepAndMakesTheDocumentEdited();
  TestUndoAndRedoSetTheInputBackAndRecalculate();
  TestUndoOrRedoWithNothingToDoDoesNothing();
  TestUndoingEveryChangeMakesTheDocumentNotEditedAgain();
  TestACellTypedBackToTheFilesInputIsNotEdited();
  TestAnUnchangedCommitAddsNoStepAndLeavesEditedAsItWas();
  TestAnUntitledDocumentIsEditedWhileAnyCellIsNotEmpty();
  TestSavingKeepsTheStepsAndEditedFollowsTheNewFile();
  TestAHundredStepsAreKept();
  TestANewCommitDropsEveryRedo();
  TestChangedGivesTheCellsToShowAfterUndo();
  TestClearingIsACommitOfNothingWithItsStep();
  TestAChangeThatCannotBeHeldChangesNothingAtAnyAllocation();
  TestALoadThatCannotBeHeldFailsAndLeaksNothing();
  return check_status();
}
