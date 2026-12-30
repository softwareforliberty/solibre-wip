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
#include "../support/reload_turns.h"
#include "protocol/app.h"
#include "solibre/undo/undo_stack.h"

// The numbers are ids, buttons and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::appframework::testing::ChangedThenPress;
using solibre::appframework::testing::ClickOn;
using solibre::appframework::testing::DocumentRig;
using solibre::appframework::testing::kAlertWindow;
using solibre::appframework::testing::kChangedStart;
using solibre::appframework::testing::kEdited;
using solibre::appframework::testing::kKeepAsIs;
using solibre::appframework::testing::kNotes;
using solibre::appframework::testing::kRedo;
using solibre::appframework::testing::kReload;
using solibre::appframework::testing::kUndo;
using solibre::appframework::testing::kWindow;
using solibre::appframework::testing::OpenNotesThen;
using solibre::appframework::testing::Reads;
using solibre::appframework::testing::ReloadOptions;
using solibre::appframework::testing::ReportChanged;
using solibre::appframework::testing::Turns;
using solibre::testing::Expect;

constexpr std::uint32_t kReturnKeysym = 0xff0d;
constexpr std::uint32_t kEscapeKeysym = 0xff1b;

void TestAChangedFileShowsTheAlertAndReloadIsOneUndoStep() {
  DocumentRig rig(ReloadOptions());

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
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(rig, ChangedThenPress(
                         [&] {
                           rig.log.alive.at(1)->SetText("hello, edited");
                           rig.files.contents[kNotes] = "world";
                           ReportChanged(rig);
                         },
                         kReload,
                         {{.act = nullptr, .sent = {app::Picked{kUndo}}},
                          {.act = nullptr, .sent = {}},
                          {.act = nullptr, .sent = {app::Picked{kRedo}}},
                          {.act = nullptr, .sent = {}}}));

  // The open, the reload, Undo Reload with the content before it, Redo Reload
  // with the bytes the reload read.
  Expect(Reads(rig) ==
         (std::vector<std::string>{"read hello", "read world",
                                   "read hello, edited", "read world"}));
}

// R34, R47: the snapshot and the bytes read are held in the stack's memory,
// which counts them.
void TestAReloadsSnapshotAndReadBytesAreCountedByTheStack() {
  DocumentRig rig(ReloadOptions());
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
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(rig, ChangedThenPress([&] { ReportChanged(rig); }, kKeepAsIs));

  Expect(rig.TitleOf(kWindow) == "notes.txt" + kEdited);
  Expect(Reads(rig) == (std::vector<std::string>{"read hello"}));
}

// The turns of a change `before` makes, the Changed alert it shows, and
// `keysym` pressed in the alert, then, when the key leaves the alert shown,
// Keep As-Is clicked, and the document's window has the focus again.
Turns ChangedThenKey(std::function<void()> before, std::uint32_t keysym,
                     bool alert_stays) {
  Turns turns = {{.act = std::move(before), .sent = {}},
                 {.act = nullptr, .sent = {}},
                 {.act = nullptr, .sent = {}},
                 {.act = nullptr,
                  .sent = {app::Key{.window = kAlertWindow,
                                    .keysym = keysym,
                                    .text = "",
                                    .pressed = true,
                                    .repeat = false}}},
                 {.act = nullptr, .sent = {}}};
  if (alert_stays) {
    turns.push_back(
        {.act = nullptr, .sent = {ClickOn(kAlertWindow, kKeepAsIs)}});
    turns.push_back({.act = nullptr, .sent = {}});
  }
  turns.push_back({.act = nullptr,
                   .sent = {app::Focus{.window = kWindow, .focused = true}}});
  turns.push_back({.act = nullptr, .sent = {}});
  return turns;
}

// R34: an edited document that can't undo the reload gets Reload as the
// destructive button and no default, so Enter reloads nothing and throws
// nothing away.
void TestAReloadThatCantBeUndoneIsDestructiveAndEnterDoesNothing() {
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(rig, ChangedThenKey(
                         [&] {
                           rig.log.alive.at(1)->Edit(true);
                           rig.log.memory.refusing = true;
                           ReportChanged(rig);
                         },
                         kReturnKeysym, true));

  Expect(rig.FillOfButton(kAlertWindow, kReload) == "button.destructive.fill");
  Expect(rig.FillOfButton(kAlertWindow, kKeepAsIs) == "button.fill");
  Expect(Reads(rig) == (std::vector<std::string>{"read hello"}));
}

// R34, R14: with the reload undoable, Reload is the default button, which
// Enter presses.
void TestWhenTheReloadCanBeUndoneEnterPressesReload() {
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(rig, ChangedThenKey(
                         [&] {
                           rig.log.alive.at(1)->Edit(true);
                           rig.files.contents[kNotes] = "world";
                           ReportChanged(rig);
                         },
                         kReturnKeysym, false));

  Expect(rig.FillOfButton(kAlertWindow, kReload) == "button.fill");
  Expect(Reads(rig).size() == 2);
}

// R14: Keep As-Is is the cancel button, which Escape presses.
void TestEscapePressesKeepAsIs() {
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(rig, ChangedThenKey(
                         [&] {
                           rig.files.contents[kNotes] = "world";
                           ReportChanged(rig);
                         },
                         kEscapeKeysym, false));

  Expect(rig.TitleOf(kWindow) == "notes.txt" + kEdited);
  Expect(Reads(rig) == (std::vector<std::string>{"read hello"}));
}

// R15: a read that fails shows the alert an open's failure shows, and the
// document keeps its content, edited, with no step.
void TestAFailedReadShowsTheOpenAlertAndKeepsTheContent() {
  DocumentRig rig(ReloadOptions());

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
  DocumentRig rig(ReloadOptions());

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
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(rig, ChangedThenPress(
                         [&] {
                           rig.log.memory.refusing = true;
                           ReportChanged(rig);
                         },
                         kKeepAsIs));

  Expect(rig.SaidText(kChangedStart + " The reload can't be undone."));
}

void TestTheAlertOfAnEditedDocumentSaysItDiscardsTheChanges() {
  DocumentRig rig(ReloadOptions());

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
  DocumentRig rig(ReloadOptions());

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
  DocumentRig rig(ReloadOptions());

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
  DocumentRig rig(ReloadOptions());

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
  DocumentRig rig(ReloadOptions());
  Expect(rig.controller.Start().has_value());
  Expect(rig.harness.Run() == 1);

  Expect(StepsKept(rig.log.alive.at(0)->UndoStack(), 130) == 100);
}

void TestALimitTheDocumentsConstructorSetsSurvivesTheController() {
  DocumentRig rig(ReloadOptions());
  rig.log.limit = 7;
  Expect(rig.controller.Start().has_value());
  Expect(rig.harness.Run() == 1);

  Expect(StepsKept(rig.log.alive.at(0)->UndoStack(), 30) == 7);
}

// R47: the stack keeps 250 MiB unless the document's constructor says
// otherwise. A step, a held block of `held_mib` MiB (reserved, never
// touched), then a second step: whether the first step was dropped.
bool FirstStepDroppedWithABlockOf(std::size_t held_mib) {
  DocumentRig rig(ReloadOptions());
  Expect(rig.controller.Start().has_value());
  Expect(rig.harness.Run() == 1);
  solibre::undo::UndoStack &stack = rig.log.alive.at(0)->UndoStack();
  const auto step = [&stack] {
    Expect(stack
               .Register("Change",
                         [] { return solibre::undo::UndoResult::kNothing; })
               .has_value());
    stack.EndTurn();
  };
  step();
  const std::size_t bytes = held_mib * 1024 * 1024;
  const auto block = stack.StandIns().Memory().Allocate(bytes);
  if (!block) {
    Expect(false);
    return false;
  }
  step();
  const bool dropped = stack.Undo().has_value() && !stack.CanUndo();
  stack.StandIns().Memory().Free(*block, bytes);
  return dropped;
}

void TestADocumentKeepsTwoHundredAndFiftyMebibytesByDefault() {
  Expect(!FirstStepDroppedWithABlockOf(249));
  Expect(FirstStepDroppedWithABlockOf(251));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestADocumentKeepsTwoHundredAndFiftyMebibytesByDefault();
  TestAChangedFileShowsTheAlertAndReloadIsOneUndoStep();
  TestUndoReloadGivesBackTheContentAndRedoTheNewBytes();
  TestAReloadsSnapshotAndReadBytesAreCountedByTheStack();
  TestKeepAsIsLeavesTheContentAndMakesTheDocumentEdited();
  TestAReloadThatCantBeUndoneIsDestructiveAndEnterDoesNothing();
  TestWhenTheReloadCanBeUndoneEnterPressesReload();
  TestEscapePressesKeepAsIs();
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
