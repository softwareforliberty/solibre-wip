// Covers: file-tracking R14, R15, R16, R17, R18, R34, R35, R47
//
// The Changed alert and Reload through the public API, over a fake watcher: a
// press reads the file again into the same document as one undo step, the
// snapshot and the bytes read are the stack's memory, and what can't be had
// leaves a reload with no step.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/documents_rig.h"
#include "protocol/app.h"
#include "solibre/app-framework/document.h"
#include "solibre/file-operations/watcher.h"
#include "solibre/undo/undo_stack.h"

// The numbers are ids, buttons and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::appframework::DocumentOptions;
using solibre::appframework::testing::DocumentRig;
using solibre::fileoperations::WatchReport;
using solibre::testing::Expect;

using Turns = std::vector<DocumentRig::Turn>;

const std::string kNotes = "/users/user/notes.txt";
const std::string kEdited = " \xE2\x80\x94 Edited";
const std::string kChangedStart =
    "\xE2\x80\x9Cnotes.txt\xE2\x80\x9D was modified elsewhere and has "
    "diverged from this version. Reload it?";
// The Untitled document the start makes is the first; the notes are the
// second, in the window of that number, and an alert is the third window.
constexpr std::uint32_t kDocument = 2;
constexpr std::uint32_t kWindow = 2;
constexpr std::uint32_t kAlertWindow = 3;
// The Edit menu's Undo and Redo.
constexpr std::uint32_t kUndo = 6;
constexpr std::uint32_t kRedo = 7;
// The buttons of the Changed alert: Keep As-Is, then Reload.
constexpr std::uint32_t kKeepAsIs = 4;
constexpr std::uint32_t kReload = 6;

DocumentOptions Options() {
  DocumentOptions options;
  options.edit_menu = true;
  return options;
}

app::Region ClickOn(std::uint32_t window, std::uint32_t node) {
  return app::Region{window, node, app::RegionKind::kClicked, 1};
}

// Reports, as the watcher would, that the document's file changed.
void ReportChanged(DocumentRig &rig) {
  rig.watcher.Report(
      {.key = kDocument, .kind = WatchReport::Kind::kChanged, .path = ""});
}

// Starts the rig, opens the notes (holding `hello`) in a first turn, then runs
// `turns`, and expects a clean end.
void OpenNotesThen(DocumentRig &rig, Turns turns) {
  rig.files.contents[kNotes] = "hello";
  rig.files.existing.insert(kNotes);
  Expect(rig.controller.Start().has_value());
  turns.insert(turns.begin(), DocumentRig::Turn{nullptr, {app::Open{kNotes}}});
  Expect(rig.Turns(std::move(turns)) == 1);
}

// The turns of a change `before` makes, the alert it shows, and the press of
// `button` (with `at_press` done as it comes), then `after`.
Turns ChangedThenPress(std::function<void()> before, std::uint32_t button,
                       Turns after = {},
                       std::function<void()> at_press = nullptr) {
  Turns turns = {{std::move(before), {}},
                 {nullptr, {}},
                 {nullptr, {}},
                 {std::move(at_press), {ClickOn(kAlertWindow, button)}},
                 {nullptr, {}},
                 // The alert's window ends, and the document's has the focus
                 // again.
                 {nullptr, {app::Focus{kWindow, true}}},
                 {nullptr, {}}};
  for (auto &turn : after) {
    turns.push_back(std::move(turn));
  }
  return turns;
}

// What the fake document read, in order.
std::vector<std::string> Reads(DocumentRig &rig) {
  std::vector<std::string> only;
  for (const auto &event : rig.log.events) {
    if (event.starts_with("read ")) {
      only.push_back(event);
    }
  }
  return only;
}

void TestAChangedFileShowsTheAlertAndReloadIsOneUndoStep() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, ChangedThenPress(
                         [&] {
                           rig.files.contents[kNotes] = "world";
                           ReportChanged(rig);
                         },
                         kReload));

  Expect(rig.SaidText(kChangedStart));
  // The document read the file's new bytes, in the same window.
  Expect(Reads(rig) == (std::vector<std::string>{"read hello", "read world"}));
  Expect(rig.log.created == 2);
  // One step named Reload, and the document is not edited.
  Expect(rig.ItemId("Edit", "Undo Reload") == kUndo);
  Expect(rig.TitleOf(kWindow) == "notes.txt");
}

void TestUndoReloadGivesBackTheContentAndRedoTheNewBytes() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, ChangedThenPress(
                         [&] {
                           rig.log.alive.at(1)->SetText("hello, edited");
                           rig.files.contents[kNotes] = "world";
                           ReportChanged(rig);
                         },
                         kReload,
                         {{nullptr, {app::Picked{kUndo}}},
                          {nullptr, {}},
                          {nullptr, {app::Picked{kRedo}}},
                          {nullptr, {}}}));

  // The open, the reload, Undo Reload with the content before it, Redo Reload
  // with the bytes the reload read.
  Expect(Reads(rig) ==
         (std::vector<std::string>{"read hello", "read world",
                                   "read hello, edited", "read world"}));
}

// R34, R47: the snapshot and the bytes read are held in the stack's memory,
// which counts them.
void TestAReloadsSnapshotAndReadBytesAreCountedByTheStack() {
  DocumentRig rig(Options());
  std::size_t before = 0;

  OpenNotesThen(rig, ChangedThenPress(
                         [&] {
                           before =
                               rig.log.alive.at(1)->UndoStack().HeldBytes();
                           rig.log.alive.at(1)->SetText(std::string(1000, 'a'));
                           rig.files.contents[kNotes] = std::string(2000, 'b');
                           ReportChanged(rig);
                         },
                         kReload));

  Expect(rig.log.alive.at(1)->UndoStack().HeldBytes() >= before + 3000);
}

void TestKeepAsIsLeavesTheContentAndMakesTheDocumentEdited() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, ChangedThenPress([&] { ReportChanged(rig); }, kKeepAsIs));

  Expect(rig.TitleOf(kWindow) == "notes.txt" + kEdited);
  Expect(Reads(rig) == (std::vector<std::string>{"read hello"}));
}

// R15: a read that fails shows the alert an open's failure shows, and the
// document keeps its content, edited, with no step.
void TestAFailedReadShowsTheOpenAlertAndKeepsTheContent() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, ChangedThenPress(
                         [&] {
                           rig.files.contents.erase(kNotes);
                           ReportChanged(rig);
                         },
                         kReload));

  Expect(
      rig.SaidText("\xE2\x80\x9Cnotes.txt\xE2\x80\x9D can't be opened: No "
                   "such file or directory"));
  Expect(rig.TitleOf(kWindow) == "notes.txt" + kEdited);
  Expect(rig.ItemId("Edit", "Undo Reload") == 0);
}

// R15: a `Read` that fails shows the alert an open's refusal shows.
void TestADocumentThatRefusesTheNewBytesShowsTheOpenAlert() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, ChangedThenPress(
                         [&] {
                           rig.files.contents[kNotes] = "bad bytes";
                           ReportChanged(rig);
                         },
                         kReload));

  Expect(
      rig.SaidTextStartingWith("\xE2\x80\x9Cnotes.txt\xE2\x80\x9D can't be "
                               "opened because"));
  Expect(rig.TitleOf(kWindow) == "notes.txt" + kEdited);
  Expect(rig.ItemId("Edit", "Undo Reload") == 0);
  Expect(Reads(rig) == (std::vector<std::string>{"read hello"}));
}

// R34: with no memory for the snapshot as the alert shows, it says the reload
// can't be undone.
void TestTheAlertSaysTheReloadCantBeUndoneWhenTheSnapshotCantBeHeld() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, ChangedThenPress(
                         [&] {
                           rig.log.memory.refusing = true;
                           ReportChanged(rig);
                         },
                         kKeepAsIs));

  Expect(rig.SaidText(kChangedStart + " The reload can't be undone."));
}

void TestTheAlertOfAnEditedDocumentSaysItDiscardsTheChanges() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, ChangedThenPress(
                         [&] {
                           rig.log.alive.at(1)->Edit(true);
                           rig.log.memory.refusing = true;
                           ReportChanged(rig);
                         },
                         kKeepAsIs));

  Expect(rig.SaidText(kChangedStart +
                      " Reloading discards your changes and can't be "
                      "undone."));
}

void TestTheAlertOfAnEditedDocumentSaysItCanBeUndoneWithMemory() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, ChangedThenPress(
                         [&] {
                           rig.log.alive.at(1)->Edit(true);
                           ReportChanged(rig);
                         },
                         kKeepAsIs));

  Expect(rig.SaidText(kChangedStart + " You can undo the reload."));
}

// R34: no memory at the press: the reload goes ahead with no step, the stack
// emptied, the document not edited.
void TestAReloadWithNoMemoryForTheSnapshotHasNoStepAndEmptiesTheStack() {
  DocumentRig rig(Options());

  // The alert had its room; the press finds none.
  OpenNotesThen(rig, ChangedThenPress(
                         [&] {
                           rig.log.alive.at(1)->Edit(true);
                           rig.files.contents[kNotes] = "world";
                           ReportChanged(rig);
                         },
                         kReload, {}, [&] { rig.log.memory.refusing = true; }));

  Expect(Reads(rig) == (std::vector<std::string>{"read hello", "read world"}));
  Expect(!rig.log.alive.at(1)->UndoStack().CanUndo());
  Expect(rig.TitleOf(kWindow) == "notes.txt");
  Expect(rig.ItemId("Edit", "Undo Reload") == 0);
}

void TestAReloadWhoseMemoryRunsOutHasNoStepAndEmptiesTheStack() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, ChangedThenPress(
                         [&] {
                           rig.log.alive.at(1)->Edit(true);
                           rig.files.contents[kNotes] = std::string(2000, 'b');
                           // The snapshot (a few bytes) fits; the bytes read
                           // do not.
                           rig.log.memory.largest = 1000;
                           ReportChanged(rig);
                         },
                         kReload));

  Expect(Reads(rig).size() == 2);
  Expect(!rig.log.alive.at(1)->UndoStack().CanUndo());
  Expect(!rig.log.alive.at(1)->UndoStack().CanRedo());
  Expect(rig.TitleOf(kWindow) == "notes.txt");
  Expect(rig.ItemId("Edit", "Undo Reload") == 0);
}

// R47: the stack keeps 100 steps unless the document's constructor says
// otherwise, which what the controller does with the document leaves alone.
std::size_t StepsKept(solibre::undo::UndoStack &stack, std::size_t made) {
  for (std::size_t each = 0; each < made; ++each) {
    Expect(stack
               .Register("Change",
                         [] { return solibre::undo::UndoResult::kNothing; })
               .has_value());
    stack.EndTurn();
  }
  std::size_t steps = 0;
  while (stack.CanUndo() && steps < made) {
    Expect(stack.Undo().has_value());
    ++steps;
  }
  return steps;
}

void TestADocumentKeepsAHundredStepsByDefault() {
  DocumentRig rig(Options());
  Expect(rig.controller.Start().has_value());
  Expect(rig.harness.Run() == 1);

  Expect(StepsKept(rig.log.alive.at(0)->UndoStack(), 130) == 100);
}

void TestALimitTheDocumentsConstructorSetsSurvivesTheController() {
  DocumentRig rig(Options());
  rig.log.limit = 7;
  Expect(rig.controller.Start().has_value());
  Expect(rig.harness.Run() == 1);

  Expect(StepsKept(rig.log.alive.at(0)->UndoStack(), 30) == 7);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAChangedFileShowsTheAlertAndReloadIsOneUndoStep();
  TestUndoReloadGivesBackTheContentAndRedoTheNewBytes();
  TestAReloadsSnapshotAndReadBytesAreCountedByTheStack();
  TestKeepAsIsLeavesTheContentAndMakesTheDocumentEdited();
  TestAFailedReadShowsTheOpenAlertAndKeepsTheContent();
  TestADocumentThatRefusesTheNewBytesShowsTheOpenAlert();
  TestTheAlertSaysTheReloadCantBeUndoneWhenTheSnapshotCantBeHeld();
  TestTheAlertOfAnEditedDocumentSaysItDiscardsTheChanges();
  TestTheAlertOfAnEditedDocumentSaysItCanBeUndoneWithMemory();
  TestAReloadWithNoMemoryForTheSnapshotHasNoStepAndEmptiesTheStack();
  TestAReloadWhoseMemoryRunsOutHasNoStepAndEmptiesTheStack();
  TestADocumentKeepsAHundredStepsByDefault();
  TestALimitTheDocumentsConstructorSetsSurvivesTheController();
  return check_status();
}
