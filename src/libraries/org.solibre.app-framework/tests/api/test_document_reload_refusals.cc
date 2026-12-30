// Covers: file-tracking R15, R33
//
// What a window refuses after `Read` returned, and an Undo or Redo of Reload
// whose `Read` fails, through the public API: the step and the clean mark go
// back as R15 says, and a refusal after the window held its content is only
// No memory.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <tuple>
#include <utility>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/documents_rig.h"
#include "../support/reload_turns.h"
#include "protocol/app.h"
#include "solibre/app-framework/document_files.h"
#include "solibre/undo/undo_stack.h"

namespace solibre::appframework::testing {
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;

// The File menu's Close.
constexpr std::uint32_t kCloseItem = 5;

const std::string kNoMemoryAlert =
    "\xE2\x80\x9Cnotes.txt\xE2\x80\x9D can't be opened because there isn't "
    "enough memory.";

// The notes document, which is the second.
FakeDocument &Notes(DocumentRig &rig) { return *rig.log.alive.at(1); }

// What the notes' undo stack says, or nothing when the document is gone.
struct StackState {
  bool can_undo = false;
  bool can_redo = false;
  bool clean = false;
  std::string undo_name;
};

StackState Stack(DocumentRig &rig) {
  if (rig.log.alive.size() < 2) {
    return {};
  }
  const solibre::undo::UndoStack &stack = Notes(rig).UndoStack();
  return {.can_undo = stack.CanUndo(),
          .can_redo = stack.CanRedo(),
          .clean = stack.IsClean(),
          .undo_name = stack.UndoName()};
}

// An Undo of the notes whose `Read` fails at the call.
void UndoFailing(DocumentRig &rig) {
  rig.log.read_error = Refusal::kNoMemory;
  std::ignore = Notes(rig).Undo();
  rig.log.read_error = std::nullopt;
}

// The turns of a call `call` makes and the two that follow it.
Turns Then(std::function<void()> call) {
  return {{.act = std::move(call), .sent = {}},
          {.act = nullptr, .sent = {}},
          {.act = nullptr, .sent = {}}};
}

// The turns of a message `message` and the two that follow it.
Turns Sending(app::FromWorker message) {
  return {{.act = nullptr, .sent = {std::move(message)}},
          {.act = nullptr, .sent = {}},
          {.act = nullptr, .sent = {}}};
}

// The turns of `first`, then those of `then`.
Turns Joined(Turns first, const Turns &then) {
  for (const auto &turn : then) {
    first.push_back(turn);
  }
  return first;
}

// The turns of a change of the file to `bytes` and the press of Reload, the
// window having held the content it was given by then.
Turns Reloaded(DocumentRig &rig, const std::string &bytes,
               const std::function<void()> &at_press = nullptr,
               std::uint32_t alert = kAlertWindow) {
  return ChangedThenPress(
      [&rig, bytes] {
        Notes(rig).Accept();
        rig.files.contents[kNotes] = bytes;
        ReportChanged(rig);
      },
      kReload, {}, at_press, alert);
}

// The turns of a second reload, whose alert is the fourth window.
Turns ReloadedAgain(DocumentRig &rig, const std::string &bytes) {
  return Reloaded(rig, bytes, nullptr, kAlertWindow + 1);
}

// The turns of the window holding what `Read` gave.
Turns Accepting(DocumentRig &rig) {
  return Then([&rig] { Notes(rig).Accept(); });
}

// The turns of a refusal, as a window makes when the worker can't hold what it
// was given.
Turns Refusing(DocumentRig &rig) {
  return Then([&rig] { Notes(rig).Refuse(); });
}

// R15: the reload's own refusal takes its step and the clean mark back, and
// No memory shows, the document keeping its content, edited.
void TestAWindowThatRefusesTheReloadedContentTakesTheStepBack() {
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(rig, Joined(Reloaded(rig, "world"), Refusing(rig)));

  Expect(rig.SaidText(kNoMemoryAlert));
  Expect(rig.TitleOf(kWindow) == "notes.txt" + kEdited);
  Expect(rig.ItemId("Edit", "Undo Reload") == 0);
  Expect(!Stack(rig).can_undo);
  Expect(!Stack(rig).clean);
}

// R33: once the window held what `Read` gave, a refusal is No memory: the step
// stays, and the window.
void TestARefusalAfterAcceptedIsNotTheReloads() {
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(rig, Joined(Joined(Reloaded(rig, "world"), Accepting(rig)),
                            Refusing(rig)));

  Expect(rig.SaidText(kNoMemoryAlert));
  Expect(rig.ItemId("Edit", "Undo Reload") == kUndo);
  Expect(Stack(rig).can_undo);
  Expect(!Stack(rig).clean);
}

// R34, R15: a reload with no step that is refused still loses the clean mark.
void TestANoStepReloadThatIsRefusedLosesTheCleanMark() {
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(
      rig,
      Joined(Reloaded(rig, "world", [&rig] { rig.log.memory.refusing = true; }),
             Refusing(rig)));

  Expect(rig.SaidText(kNoMemoryAlert));
  Expect(rig.TitleOf(kWindow) == "notes.txt" + kEdited);
  Expect(!Stack(rig).can_undo);
  Expect(!Stack(rig).clean);
}

// R15: each reload has a key of its own, so the second's refusal drops the
// second's step and leaves the first.
void TestARefusalDropsOnlyTheLatestReloadsStep() {
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(rig,
                Joined(Joined(Joined(Reloaded(rig, "world"), Accepting(rig)),
                              ReloadedAgain(rig, "worlds")),
                       Refusing(rig)));

  Expect(Stack(rig).can_undo);
  Expect(!Stack(rig).can_redo);
  Expect(Stack(rig).undo_name == "Reload");
}

// R15: an Undo whose `Read` fails at the call leaves the step where it was,
// the stack still clean, and the next Undo works. Through the Edit menu.
void TestAnUndoThatFailsAtTheCallPutsTheStepBackThroughTheEditItem() {
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(rig, Joined(Joined(Reloaded(rig, "world"), Then([&rig] {
                                     rig.log.read_error = Refusal::kNoMemory;
                                   })),
                            Joined(Sending(app::Picked{kUndo}), Then([&rig] {
                                     rig.log.read_error = std::nullopt;
                                   }))));

  Expect(Stack(rig).can_undo);
  Expect(!Stack(rig).can_redo);
  Expect(Stack(rig).clean);
  Expect(Stack(rig).undo_name == "Reload");
}

// R15: the same through the document's own `Undo`.
void TestAnUndoThatFailsAtTheCallPutsTheStepBackThroughTheDocument() {
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(
      rig, Joined(Reloaded(rig, "world"), Then([&rig] { UndoFailing(rig); })));

  Expect(Stack(rig).can_undo);
  Expect(!Stack(rig).can_redo);
  Expect(Stack(rig).clean);
}

// R15: a Redo whose `Read` fails at the call stays on the redo side.
void TestARedoThatFailsAtTheCallStaysOnTheRedoSide() {
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(rig, Joined(Reloaded(rig, "world"), Then([&rig] {
                              std::ignore = Notes(rig).Undo();
                              rig.log.read_error = Refusal::kNoMemory;
                              std::ignore = Notes(rig).Redo();
                              rig.log.read_error = std::nullopt;
                            })));

  Expect(!Stack(rig).can_undo);
  Expect(Stack(rig).can_redo);
}

// R15: two reloads undone down to the first, whose `Read` fails at the call:
// the first's step stays on the undo side.
void TestTwoReloadsUndoneDownToTheFirstFailingAtTheCall() {
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(rig,
                Joined(Joined(Joined(Reloaded(rig, "world"), Accepting(rig)),
                              ReloadedAgain(rig, "worlds")),
                       Then([&rig] {
                         std::ignore = Notes(rig).Undo();
                         UndoFailing(rig);
                       })));

  Expect(Stack(rig).can_undo);
  Expect(Stack(rig).can_redo);
}

// R15: the same, the first's `Read` returning and the window refusing later:
// the step goes back while it is the latest undone.
void TestTwoReloadsUndoneDownToTheFirstRefusedLater() {
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(
      rig, Joined(Joined(Joined(Joined(Reloaded(rig, "world"), Accepting(rig)),
                                ReloadedAgain(rig, "worlds")),
                         Then([&rig] {
                           std::ignore = Notes(rig).Undo();
                           std::ignore = Notes(rig).Undo();
                         })),
                  Refusing(rig)));

  Expect(Stack(rig).can_undo);
  Expect(Stack(rig).can_redo);
  Expect(Reads(rig).back() == "read hello");
}

// R15: a Reload that is closed with its document leaves nothing behind.
void TestAClosedReloadedDocumentLeavesNoRecord() {
  DocumentRig rig(ReloadOptions());

  OpenNotesThen(rig, Joined(Joined(Reloaded(rig, "world"), Accepting(rig)),
                            Sending(app::Picked{kCloseItem})));

  // The Untitled document stays; the notes' is gone with its step's record,
  // which the sanitizers would find left over.
  Expect(rig.log.destroyed == 1);
}

int RunAll() {
  TestAWindowThatRefusesTheReloadedContentTakesTheStepBack();
  TestARefusalAfterAcceptedIsNotTheReloads();
  TestANoStepReloadThatIsRefusedLosesTheCleanMark();
  TestARefusalDropsOnlyTheLatestReloadsStep();
  TestAnUndoThatFailsAtTheCallPutsTheStepBackThroughTheEditItem();
  TestAnUndoThatFailsAtTheCallPutsTheStepBackThroughTheDocument();
  TestARedoThatFailsAtTheCallStaysOnTheRedoSide();
  TestTwoReloadsUndoneDownToTheFirstFailingAtTheCall();
  TestTwoReloadsUndoneDownToTheFirstRefusedLater();
  TestAClosedReloadedDocumentLeavesNoRecord();
  return check_status();
}

}  // namespace
}  // namespace solibre::appframework::testing

int main() { return solibre::appframework::testing::RunAll(); }
