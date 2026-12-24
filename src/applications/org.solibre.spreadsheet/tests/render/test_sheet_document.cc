// Covers: spreadsheet R11, R23, R26, R27, R29, R30, R32
//
// Spreadsheet's documents over the whole worker and the toolkit's document
// layer, with fake files: a CSV opened, edited, saved and undone, the alerts of
// a file that is not text or is too big, one that finds no memory, a quit
// that waits for the edited sheet, and a Save whose commit can't be held.
// jscpd:ignore-start (each test names the symbols it uses)
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <solibre/toolkit/window.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "app_rig.h"
#include "sheet_document.h"
#include "sheet_rig.h"
// jscpd:ignore-end

// The numbers are window ids.
// The names of the toolkit's test helpers come with them, as tests name no
// protocol header.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

// jscpd:ignore-start (the usings of a test program)
using solibre::spreadsheet::SheetDocument;
using solibre::spreadsheet::testing::kSums;
using solibre::spreadsheet::testing::kUpKey;
using solibre::spreadsheet::testing::SheetRig;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::toolkit::testing::AskToOpen;
using solibre::toolkit::testing::AskToQuit;
using solibre::toolkit::testing::kBackSpaceKey;
using solibre::toolkit::testing::PickMenuItem;
using solibre::toolkit::testing::PressCloseButton;
using solibre::toolkit::testing::PressKey;
using solibre::toolkit::testing::SaidContaining;
using solibre::toolkit::testing::TitleOf;
using solibre::toolkit::testing::TypeInto;
using solibre::toolkit::testing::WindowsDestroyed;
using solibre::toolkit::testing::WindowTitles;
// jscpd:ignore-end

constexpr std::uint32_t kReturnKey = 0xff0d;
const std::string kEdited = " \xE2\x80\x94 Edited";

// Opens the sums file in a second window, as the system asks, once the app
// runs.
void OpenSums(SheetRig &rig, const std::string &bytes) {
  rig.files.Put(kSums, bytes);
  rig.Loop().Then([&rig] { AskToOpen(rig, kSums); });
}

// Covers: spreadsheet R26, R27, R30: a CSV opened shows its sheet in a window
// titled by its file, and saving after an edit writes the CSV again with CR LF
// row ends, the title no longer Edited.
void TestAnOpenedCsvIsEditedAndSavedAgain() {
  SheetRig rig;
  OpenSums(rig, "1\r\n2\r\n=SUM(A1:A2)\r\n");
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 2) == "sums.csv");
    TypeInto(rig, 2, "5");
  });
  rig.Loop().Then([&rig] { PressKey(rig, 2, kReturnKey); });
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 2) == "sums.csv" + kEdited); });
  rig.Loop().Then([&rig] { PickMenuItem(rig, "Save"); });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    Expect(rig.files.saved_texts[kSums] == "5\r\n2\r\n=SUM(A1:A2)\r\n");
    Expect(TitleOf(rig, 2) == "sums.csv");
  });

  rig.GoCleanly();
}

// Covers: spreadsheet R23: Undo takes an edit back, the title is no longer
// Edited, and Redo makes it Edited again (the cells are test_sheet_session's).
void TestUndoTakesAnEditBack() {
  SheetRig rig;
  rig.Loop().Then([&rig] { TypeInto(rig, 1, "5"); });
  rig.Loop().Then([&rig] { PressKey(rig, 1, kReturnKey); });
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 1) == "Untitled" + kEdited); });
  rig.Loop().Then([&rig] { PickMenuItem(rig, "Undo"); });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 1) == "Untitled"); });
  rig.Loop().Then([&rig] { PickMenuItem(rig, "Redo"); });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 1) == "Untitled" + kEdited); });

  rig.GoCleanly();
}

// jscpd:ignore-start (the document of the steps test, made as it makes it)
// Covers: spreadsheet R23: a step is named by what made it, Typing for a cell
// given text and Clear for one emptied.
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
        // What the document controller does for the window it asks for.
        window = &shown->get();
        window->SetUndoStack(doc->UndoStack());
      });
    });
    rig.Loop().Then([] {});
    rig.Loop().Then([] {});
    rig.Loop().Then([] {});
    rig.Loop().Then([&rig] { TypeInto(rig, 2, "5"); });
    rig.Loop().Then([&rig] { PressKey(rig, 2, kReturnKey); });
    rig.Loop().Then([&] { Expect(doc->UndoStack().UndoName() == "Typing"); });
    rig.Loop().Then([&rig] { PressKey(rig, 2, kUpKey); });
    rig.Loop().Then([] {});
    rig.Loop().Then([&rig] { PressKey(rig, 2, kBackSpaceKey); });
    rig.Loop().Then([] {});
    rig.Loop().Then([&] {
      Expect(doc->UndoStack().UndoName() == "Clear");
      // The window closes before the document's stack goes.
      window->Close();
      doc.reset();
    });
    rig.Loop().Then([] {});
    rig.GoCleanly();
  }
  Expect(memory.live() == 0);
}
// jscpd:ignore-end

// Covers: spreadsheet R26: a file that isn't UTF-8 text shows its alert,
// titled Spreadsheet, and no window.
void TestAFileThatIsNotTextShowsItsAlert() {
  SheetRig rig;
  OpenSums(rig, "\xFF\xFE");
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    Expect(SaidContaining(rig, "can't be opened because it isn't UTF-8 text"));
    Expect(WindowTitles(rig) ==
           (std::vector<std::string>{"Untitled", "Spreadsheet"}));
  });

  rig.GoCleanly();
}

// Covers: spreadsheet R26: a file that isn't UTF-8 text shows Not text even
// when it is also too big.
void TestAFileThatIsNotTextAndTooBigShowsNotText() {
  SheetRig rig;
  std::string row = "\xFF";
  for (int column = 0; column < 27; ++column) {
    row += ",1";
  }
  OpenSums(rig, row + "\r\n");
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    Expect(SaidContaining(rig, "isn't UTF-8 text"));
    Expect(!SaidContaining(rig, "more than 26 columns"));
  });

  rig.GoCleanly();
}

// Covers: spreadsheet R32: Save on an untitled sheet asks for the name
// `Untitled.csv`.
void TestSaveOnAnUntitledSheetSuggestsUntitledCsv() {
  SheetRig rig;
  rig.Loop().Then([&rig] { TypeInto(rig, 1, "5"); });
  rig.Loop().Then([&rig] { PressKey(rig, 1, kReturnKey); });
  rig.Loop().Then([&rig] { PickMenuItem(rig, "Save"); });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    bool suggested = false;
    for (const auto &set : solibre::toolkit::testing::Sent<
             solibre::toolkit::testing::app::SetField>(rig)) {
      suggested = suggested || set.text == "Untitled.csv";
    }
    Expect(suggested);
    Expect(rig.files.saved_texts.empty());
  });

  rig.GoCleanly();
}

// Covers: spreadsheet R29, Limits: a file of more than 26 columns shows the
// too-big alert, as a message dialog.
void TestAFileOfTooManyColumnsShowsTheTooBigAlert() {
  SheetRig rig;
  std::string row;
  for (int column = 0; column < 27; ++column) {
    row += column == 0 ? "1" : ",1";
  }
  OpenSums(rig, row + "\r\n");
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    Expect(SaidContaining(rig, "more than 1,000 rows, more than 26 columns"));
  });

  rig.GoCleanly();
}

// Covers: spreadsheet R26: a file the memory can't hold shows No memory and
// leaves no window of its own.
void TestAFileTheMemoryCannotHoldShowsNoMemory() {
  FailingMemory memory;
  SheetRig rig(memory);
  rig.files.Put(kSums, "1\r\n2\r\n");
  rig.Loop().Then([&memory] { memory.FailFrom(0); });
  rig.Loop().Then([&rig] { AskToOpen(rig, kSums); });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    Expect(SaidContaining(rig, "isn't enough memory"));
    Expect(TitleOf(rig, 2) != "sums.csv");
  });

  rig.GoCleanly();
}

// Covers: spreadsheet R27: a quit with an edited sheet asks to save its
// changes, and one with nothing edited quits.
void TestAQuitWaitsForTheEditedSheet() {
  SheetRig rig;
  rig.Loop().Then([&rig] { TypeInto(rig, 1, "5"); });
  rig.Loop().Then([&rig] { PressKey(rig, 1, kReturnKey); });
  rig.Loop().Then([&rig] { AskToQuit(rig); });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] { Expect(SaidContaining(rig, "Save changes to")); });

  rig.GoCleanly();
}

// Covers: spreadsheet R27: a quit with nothing edited ends the connection.
void TestAQuitWithNothingEditedQuits() {
  SheetRig rig;
  rig.Loop().Then([&rig] { AskToQuit(rig); });

  rig.GoCleanly(0);

  Expect(!SaidContaining(rig, "Save changes to"));
}

// Covers: spreadsheet R49, R27: a Save or a close of a sheet whose open edit's
// commit can't be held does not go on: nothing is written and the window
// stays.
void TestASaveOrCloseWhoseCommitCannotBeHeldDoesNotGoOn() {
  FailingMemory memory;
  SheetRig rig(memory);
  OpenSums(rig, "1\r\n2\r\n");
  rig.Loop().Then([&rig] { TypeInto(rig, 2, "5"); });
  rig.Loop().Then([&memory] { memory.FailFrom(0); });
  rig.Loop().Then([&rig] { PickMenuItem(rig, "Save"); });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    Expect(rig.files.saved_texts.empty());
    PressCloseButton(rig, 2);
  });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] { Expect(WindowsDestroyed(rig) == 0); });

  rig.GoCleanly();
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestAnOpenedCsvIsEditedAndSavedAgain();
  TestUndoTakesAnEditBack();
  TestAStepIsNamedTypingOrClear();
  TestAFileThatIsNotTextShowsItsAlert();
  TestAFileThatIsNotTextAndTooBigShowsNotText();
  TestSaveOnAnUntitledSheetSuggestsUntitledCsv();
  TestAFileOfTooManyColumnsShowsTheTooBigAlert();
  TestAFileTheMemoryCannotHoldShowsNoMemory();
  TestASaveOrCloseWhoseCommitCannotBeHeldDoesNotGoOn();
  TestAQuitWaitsForTheEditedSheet();
  TestAQuitWithNothingEditedQuits();
  return check_status();
}
