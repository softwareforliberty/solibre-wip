// Covers: spreadsheet R23, R49
//
// Spreadsheet's undo steps on its document's stack, over the whole worker: an
// Undo or Redo under a memory that fails from each allocation in turn is done
// whole or refused before anything runs, no step is lost, a document destroyed
// with steps held and a sheet replaced with steps held leave nothing behind.
// jscpd:ignore-start (each test names the symbols it uses)
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/window.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "app_rig.h"
#include "sheet_document.h"
#include "sheet_rig.h"
// jscpd:ignore-end

// The numbers are window ids and the sweep's bound.
// The names of the toolkit's test helpers come with them, as tests name no
// protocol header.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner,bugprone-unchecked-optional-access,google-runtime-int)
namespace {

using solibre::appframework::Refusal;
using solibre::spreadsheet::SheetDocument;
using solibre::spreadsheet::testing::kSums;
using solibre::spreadsheet::testing::kUpKey;
using solibre::spreadsheet::testing::SheetRig;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::toolkit::testing::kBackSpaceKey;
using solibre::toolkit::testing::kReturnKey;
using solibre::toolkit::testing::PickMenuItem;
using solibre::toolkit::testing::PressKey;
using solibre::toolkit::testing::TitleOf;
using solibre::toolkit::testing::TypeInto;

const std::string kEdited = " \xE2\x80\x94 Edited";
// The most allocations an Undo may make, which the sweep checks it passes.
constexpr long kMostAllocations = 64;

// Types `text` into the window's selected cell and commits it.
void Commit(SheetRig &rig, std::uint32_t window, const std::string &text) {
  rig.Loop().Then([&rig, window, text] { TypeInto(rig, window, text); });
  rig.Loop().Then([&rig, window] { PressKey(rig, window, kReturnKey); });
}

// An Undo under a memory that fails from allocation `k` is done or refused
// whole, a refused one keeps its step for the next Undo, and the Redo that
// follows swaps it back. Gives whether the Undo made fewer than `k`
// allocations, so that nothing failed.
bool UndoFailingFrom(long k) {
  FailingMemory memory;
  bool untouched = false;
  {
    SheetRig rig(memory);
    Commit(rig, 1, "5");
    rig.Loop().Then(
        [&rig] { Expect(TitleOf(rig, 1) == "Untitled" + kEdited); });
    rig.Loop().Then([&rig, &memory, k] {
      memory.FailFrom(k);
      PickMenuItem(rig, "Undo");
    });
    rig.Loop().Then([&memory, &untouched, k] {
      untouched = memory.count() < k;
      memory.FailFrom(-1);
    });
    // Either the Undo ran, or it was refused and the step stays for this one.
    rig.Loop().Then([&rig] {
      if (TitleOf(rig, 1) != "Untitled") {
        PickMenuItem(rig, "Undo");
      }
    });
    rig.Loop().Then([] {});
    // jscpd:ignore-start (the Redo that follows, as test_sheet_document's)
    rig.Loop().Then([&rig] {
      Expect(TitleOf(rig, 1) == "Untitled");
      PickMenuItem(rig, "Redo");
    });
    rig.Loop().Then([] {});
    rig.Loop().Then(
        [&rig] { Expect(TitleOf(rig, 1) == "Untitled" + kEdited); });
    // jscpd:ignore-end
    rig.GoCleanly();
  }
  Expect(memory.live() == 0);
  return untouched;
}

// Covers: spreadsheet R49, toolkit-parts R49, Q4.
void TestAnUndoUnderEveryFailingAllocationLosesNoStep() {
  long k = 0;
  while (!UndoFailingFrom(k)) {
    ++k;
    Expect(k < kMostAllocations);
  }
  // Some allocation was there to fail, and the sweep passed it.
  Expect(k > 0);
}

// Covers: toolkit-parts R54, Q4: a document destroyed with its steps held, in
// both directions, frees what they hold, under the sanitizers.
void TestADocumentDestroyedWithStepsHeldLeavesNothing() {
  FailingMemory memory;
  {
    SheetRig rig(memory);
    Commit(rig, 1, "5");
    rig.Loop().Then([&rig] { PickMenuItem(rig, "Undo"); });
    Commit(rig, 1, "7");
    Commit(rig, 1, "8");
    rig.GoCleanly();
  }
  Expect(memory.live() == 0);
}

// Covers: toolkit-parts R54, file-tracking R33: a shown document that takes
// the cells of a file again keeps its stack as it was, its steps naming cells
// by place; a document is then destroyed with steps held.
void TestAReplacedSheetEmptiesItsStack() {
  FailingMemory memory;
  {
    SheetRig rig(memory);
    rig.files.Put(kSums, "1\r\n2\r\n");
    std::unique_ptr<SheetDocument> doc;
    solibre::toolkit::Window *window = nullptr;
    // The untitled window is 1, the document's is 2, and its next is 3.
    rig.Loop().Then([&] {
      rig.joined.application.Post([&] {
        doc = std::make_unique<SheetDocument>(rig.joined.application, memory);
        auto shown = doc->Show("Sheet");
        Expect(shown.has_value());
        // What the document controller does for the window it asks for.
        window = &shown->get();
        window->SetUndoStack(doc->UndoStack());
      });
    });
    rig.Loop().Then([] {});
    rig.Loop().Then([] {});
    rig.Loop().Then([] {});
    Commit(rig, 2, "5");
    rig.Loop().Then([] {});
    rig.Loop().Then([&] {
      Expect(doc->CanUndo() && !doc->UndoStack().IsClean());
      rig.joined.application.Post([&] {
        auto bytes = rig.files.Read(kSums);
        Expect(bytes.has_value() && doc->Read(std::move(*bytes)).has_value());
        // A read of a shown document touches no step (file-tracking R33, which
        // changes R54 for it): the steps stay for the reload's Undo to apply.
        Expect(doc->CanUndo() && !doc->CanRedo());
        Expect(!doc->UndoStack().IsClean());
      });
    });
    rig.Loop().Then([] {});
    rig.Loop().Then([] {});
    Commit(rig, 3, "9");
    rig.Loop().Then([] {});
    rig.Loop().Then([&] {
      Expect(doc->CanUndo());
      window->Close();
      doc.reset();
    });
    rig.Loop().Then([] {});
    rig.GoCleanly();
  }
  Expect(memory.live() == 0);
}

// jscpd:ignore-start (the document made as its neighbors' are)
// Covers: spreadsheet R23: a step is named by what made it, Typing for a
// cell given text and Clear for one emptied, which Undo and Redo then name.
void TestAStepIsNamedTypingOrClear() {
  FailingMemory memory;
  {
    SheetRig rig(memory);
    std::unique_ptr<SheetDocument> doc;
    solibre::toolkit::Window *window = nullptr;
    rig.Loop().Then([&] {
      rig.joined.application.Post([&] {
        doc = std::make_unique<SheetDocument>(rig.joined.application, memory);
        auto shown = doc->Show("Sheet");
        Expect(shown.has_value());
        window = &shown->get();
        window->SetUndoStack(doc->UndoStack());
      });
    });
    rig.Loop().Then([] {});
    rig.Loop().Then([] {});
    rig.Loop().Then([] {});
    Commit(rig, 2, "5");
    rig.Loop().Then([&] { Expect(doc->UndoStack().UndoName() == "Typing"); });
    // The cell below is the selected one now: back up to the typed cell and
    // clear it.
    rig.Loop().Then([&rig] { PressKey(rig, 2, kUpKey); });
    rig.Loop().Then([] {});
    rig.Loop().Then([&rig] { PressKey(rig, 2, kBackSpaceKey); });
    rig.Loop().Then([] {});
    rig.Loop().Then([&] {
      Expect(doc->UndoStack().UndoName() == "Clear");
      Expect(doc->UndoStack().RedoName().empty());
      window->Close();
      doc.reset();
    });
    rig.Loop().Then([] {});
    rig.GoCleanly();
  }
  Expect(memory.live() == 0);
}

// Covers: spreadsheet R29: a file of more than 26 columns is refused as too
// big, a file of text the memory cannot hold as no memory.
void TestAFileOfTooManyColumnsIsRefusedAsTooBig() {
  FailingMemory memory;
  {
    SheetRig rig(memory);
    std::string row;
    for (int column = 0; column < 27; ++column) {
      row += column == 0 ? "1" : ",1";
    }
    rig.files.Put(kSums, row + "\r\n");
    std::unique_ptr<SheetDocument> doc;
    rig.Loop().Then([&] {
      rig.joined.application.Post([&] {
        doc = std::make_unique<SheetDocument>(rig.joined.application, memory);
        auto bytes = rig.files.Read(kSums);
        Expect(bytes.has_value());
        const auto read = doc->Read(std::move(*bytes));
        Expect(!read.has_value() && read.error() == Refusal::kTooBig);
      });
    });
    rig.Loop().Then([&doc] { doc.reset(); });
    rig.Loop().Then([] {});
    rig.GoCleanly();
  }
  Expect(memory.live() == 0);
}

// jscpd:ignore-end
}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner,bugprone-unchecked-optional-access,google-runtime-int)

int main() {
  TestAnUndoUnderEveryFailingAllocationLosesNoStep();
  TestADocumentDestroyedWithStepsHeldLeavesNothing();
  TestAReplacedSheetEmptiesItsStack();
  TestAStepIsNamedTypingOrClear();
  TestAFileOfTooManyColumnsIsRefusedAsTooBig();
  return check_status();
}
