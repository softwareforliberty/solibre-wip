// Covers: spreadsheet R26, R27, R32, R51, R52, R53; app-framework R9
//
// The document layer through the public API, over a fake worker, a fake
// document, fake files and fake Save and Open windows: starting, opening,
// titling, saving, closing and quitting with the alerts they show, the commit
// first that each waits on, and the `File` and `Edit` menus.
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/documents_rig.h"
#include "fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/app-framework/document.h"
#include "solibre/app-framework/document_files.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/window.h"

// The numbers are ids and inodes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::appframework::DocumentOptions;
using solibre::appframework::ReadFailure;
using solibre::appframework::ShowDocumentWindow;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::Window;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::appframework::testing::DocumentLog;
using solibre::appframework::testing::DocumentRig;
using solibre::appframework::testing::FakeChooser;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

const std::string kNotes = "/users/user/notes.txt";
const std::string kEdited = " \xE2\x80\x94 Edited";
const std::string kOpenQuote = "\xE2\x80\x9C";
const std::string kCloseQuote = "\xE2\x80\x9D";

DocumentOptions Options() {
  DocumentOptions options;
  options.alert_title = "Spreadsheet";
  options.unreadable = " can't be opened because it isn't UTF-8 text.";
  options.untitled_name = "Untitled.csv";
  options.extension = ".csv";
  return options;
}

// The options with the `Edit` menu asked for.
DocumentOptions EditMenuOptions() {
  DocumentOptions options = Options();
  options.edit_menu = true;
  return options;
}

// A click on the node of a dialog button: the dialog's buttons are nodes 4, 6
// and 8 of its window.
app::Region ClickOn(std::uint32_t window, std::uint32_t node) {
  return app::Region{.window = window,
                     .region = node,
                     .kind = app::RegionKind::kClicked,
                     .count = 1};
}

// The items' numbers, as the menus give them: the `File` menu's, then the
// `Edit` menu's.
constexpr std::uint32_t kNew = 1;
constexpr std::uint32_t kOpen = 2;
constexpr std::uint32_t kCloseWindow = 5;
constexpr std::uint32_t kSave = 6;
constexpr std::uint32_t kSaveAs = 7;
constexpr std::uint32_t kUndo = 8;
constexpr std::uint32_t kRedo = 9;

// The rig with the file of notes in it, and its controller started.
void StartWithNotes(DocumentRig &rig) {
  rig.files.contents[kNotes] = "hello";
  Expect(rig.controller.Start().has_value());
}

// Runs a turn that opens the notes, then `turn`, and expects a clean end.
void OpenNotesThen(DocumentRig &rig, DocumentRig::Turn turn) {
  Expect(rig.Turns({{.act = nullptr, .sent = {app::Open{kNotes}}},
                    std::move(turn)}) == 1);
}

// A turn that changes the first document, through its undo stack.
DocumentRig::Turn ChangeTurn(DocumentRig &rig) {
  return {.act = [&rig] { rig.log.alive.at(0)->Change(); }, .sent = {}};
}

// A turn that focuses window 1, the first document's.
DocumentRig::Turn FocusTurn() {
  return {.act = nullptr, .sent = {app::Focus{.window = 1, .focused = true}}};
}

// Opens the notes, clears what the document logged, then picks Save.
void SaveNotes(DocumentRig &rig) {
  OpenNotesThen(rig, {.act = [&] { rig.log.events.clear(); },
                      .sent = {app::Picked{kSave}}});
}

// Edits the first document, sends `message`, and presses the button of the
// Save changes alert, a node of its window 2.
void AskToSaveThenPress(DocumentRig &rig, DocumentRig::Sent message,
                        std::uint32_t node) {
  Expect(
      rig.Turns({{.act = [&] { rig.log.alive.at(0)->Edit(true); }, .sent = {}},
                 {.act = nullptr, .sent = std::move(message)},
                 {.act = nullptr, .sent = {}},
                 {.act = nullptr, .sent = {ClickOn(2, node)}},
                 {.act = nullptr, .sent = {}}}) == 1);
}

// Picks Save As, and lets the chooser's script answer and close.
void SaveAsAndWait(DocumentRig &rig) {
  Expect(rig.Turns({{.act = nullptr, .sent = {app::Picked{kSaveAs}}},
                    {.act = nullptr, .sent = {}},
                    {.act = nullptr, .sent = {}}}) == 1);
}

// Starts the rig, and picks Save As, where the user saves as `budget` in
// `/users/user/docs`.
void SaveAsAUserSavesAsBudget(DocumentRig &rig) {
  rig.choosers.shown = [](FakeChooser &chooser) {
    chooser.Later(
        [&chooser] { chooser.UserSaves("/users/user/docs", "budget"); });
  };
  Expect(rig.controller.Start().has_value());

  SaveAsAndWait(rig);
}

// Starts the rig and picks `item`, whose chooser shows; the next turn
// destroys the controller, then has the user answer that chooser with
// `answer`; and a last turn waits, expecting a clean end.
void PickDestroyThenAnswer(DocumentRig &rig, std::uint32_t item,
                           const std::function<void(FakeChooser &)> &answer) {
  FakeChooser *shown = nullptr;
  rig.choosers.shown = [&shown](FakeChooser &chooser) { shown = &chooser; };
  Expect(rig.controller.Start().has_value());
  Expect(rig.Turns({{.act = nullptr, .sent = {app::Picked{item}}},
                    {.act =
                         [&rig, &shown, &answer] {
                           Expect(shown != nullptr);
                           rig.DestroyController();
                           answer(*shown);
                         },
                     .sent = {}},
                    {.act = nullptr, .sent = {}}}) == 1);
}

std::string Quoted(const std::string &name) {
  return kOpenQuote + name + kCloseQuote;
}

void TestStartMakesOneUntitledWindowAndTheFileMenuFirst() {
  DocumentRig rig(Options());
  Expect(rig.controller.Start().has_value());
  Expect(rig.harness.App().AddMenu("Later").has_value());

  Expect(rig.harness.Run() == 1);

  Expect(rig.WindowTitles() == (std::vector<std::string>{"Untitled"}));
  Expect(rig.log.created == 1);
  const auto menus = SentOf<app::SetMenu>(rig.harness.Platform());
  Expect(menus.size() == 2);
  Expect(menus.at(0).menu == 0 && menus.at(0).title == "File");
  Expect(menus.at(1).menu == 1 && menus.at(1).title == "Later");
  std::vector<std::string> titles;
  for (const auto &item : menus.at(0).items) {
    titles.push_back(item.title);
  }
  Expect(titles == (std::vector<std::string>{"New", "Open\xE2\x80\xA6",
                                             "Open Recent", "", "Close Window",
                                             "Save", "Save As\xE2\x80\xA6"}));
  Expect(rig.Enabled("File", "Save") && rig.Enabled("File", "Close Window"));
}

void TestAFirstWindowTheDisplayRefusesFailsTheStart() {
  DocumentRig rig(Options());
  rig.log.show_error = Error::kTooManyWindows;

  Expect(Is(rig.controller.Start(), Error::kTooManyWindows));
}

void TestAFirstWindowThatCantBeHeldShowsNoMemoryAndStartGoesOn() {
  DocumentRig rig(Options());
  rig.log.show_error = Error::kNoMemory;

  Expect(rig.controller.Start().has_value());
  Expect(rig.harness.Run() == 1);

  Expect(rig.SaidText(Quoted("Untitled") +
                      " can't be opened because there isn't enough memory."));
}

void TestTheEditMenuComesOnlyWhenAsked() {
  DocumentRig plain(Options());
  Expect(plain.controller.Start().has_value());
  Expect(plain.harness.Run() == 1);
  Expect(plain.ItemId("Edit", "Undo") == 0);

  DocumentRig rig(EditMenuOptions());
  Expect(rig.controller.Start().has_value());
  Expect(rig.harness.Run() == 1);

  Expect(rig.ItemId("Edit", "Undo") != 0 && rig.ItemId("Edit", "Redo") != 0);
  Expect(!rig.Enabled("Edit", "Undo") && !rig.Enabled("Edit", "Redo"));
}

// Covers: toolkit-parts R50: the Edit menu's items are the toolkit's
// ready-made ones, `Undo <name>` of the step they run.
void TestUndoAndRedoActOnTheFocusedDocumentAndAreEnabledByIt() {
  DocumentRig rig(EditMenuOptions());
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({ChangeTurn(rig),
                    FocusTurn(),
                    {.act = nullptr,
                     .sent = {app::Picked{kUndo}, app::Picked{kRedo}}}}) == 1);

  Expect(rig.ItemId("Edit", "Undo Change") == kUndo);
  Expect(rig.ItemId("Edit", "Redo") == kRedo);
  Expect(rig.Enabled("Edit", "Undo Change") && !rig.Enabled("Edit", "Redo"));
  Expect(rig.log.events == (std::vector<std::string>{"undo", "redo"}));
}

// Covers: toolkit-parts R53: a document is edited exactly while its stack
// isn't clean, so undoing back to the start isn't edited, and a save sets the
// stack clean.
void TestEditedFollowsTheStacksCleanMark() {
  DocumentRig rig(EditMenuOptions());
  Expect(rig.controller.Start().has_value());

  bool edited = false;
  Expect(rig.Turns(
             {ChangeTurn(rig),
              FocusTurn(),
              {.act = [&] { edited = rig.TitleOf(1) == "Untitled" + kEdited; },
               .sent = {app::Picked{kUndo}}},
              {.act = nullptr, .sent = {}}}) == 1);
  Expect(edited && rig.TitleOf(1) == "Untitled");

  DocumentRig saved(Options());
  StartWithNotes(saved);
  Expect(saved.Turns(
             {{.act = nullptr, .sent = {app::Open{kNotes}}},
              {.act = [&] { saved.log.alive.at(1)->Change(); }, .sent = {}},
              {.act = nullptr, .sent = {}},
              {.act = nullptr, .sent = {app::Picked{kSave}}},
              {.act = nullptr, .sent = {}}}) == 1);
  Expect(saved.TitleOf(2) == "notes.txt");
  Expect(saved.log.alive.at(1)->UndoStack().IsClean());
}

void TestAnOpenReadsTheFileAndShowsItsWindowTitledByItsName() {
  DocumentRig rig(Options());
  StartWithNotes(rig);

  Expect(rig.harness.Run(
             {solibre::toolkit::testing::Messages(app::Open{kNotes})}) == 1);

  Expect(rig.WindowTitles() ==
         (std::vector<std::string>{"Untitled", "notes.txt"}));
  Expect(rig.log.events.at(0) == "read hello");
}

void TestOpeningTheSameFileTwiceRaisesItsWindow() {
  DocumentRig rig(Options());
  StartWithNotes(rig);

  OpenNotesThen(rig, {.act = nullptr, .sent = {app::Open{kNotes}}});

  Expect(rig.log.created == 3);
  Expect(rig.WindowTitles().size() == 2);
  Expect(rig.harness.Platform().Count<app::RaiseWindow>() >= 1);
  // The document that read the file the second time is dropped.
  Expect(rig.log.destroyed == 1);
}

void TestAFileThatCantBeReadShowsItsAlert() {
  DocumentRig rig(Options());
  rig.files.failures[kNotes] =
      ReadFailure{.kind = ReadFailure::Kind::kNotAFile, .error = 0};
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({{.act = nullptr, .sent = {app::Open{kNotes}}}}) == 1);

  Expect(rig.WindowTitles() ==
         (std::vector<std::string>{"Untitled", "Spreadsheet"}));
  Expect(rig.SaidText(Quoted("notes.txt") +
                      " can't be opened because it isn't a file."));
}

void TestAFileTheDocumentRefusesShowsItsAlertAndTheDocumentIsDropped() {
  DocumentRig rig(Options());
  rig.files.contents["/a/bad.txt"] = "bad";
  rig.files.contents["/a/big.txt"] = "big";
  rig.files.contents["/a/mem.txt"] = "mem";
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({{.act = nullptr, .sent = {app::Open{"/a/bad.txt"}}},
                    {.act = nullptr, .sent = {app::Open{"/a/big.txt"}}},
                    {.act = nullptr, .sent = {app::Open{"/a/mem.txt"}}}}) == 1);

  Expect(rig.SaidText(Quoted("bad.txt") +
                      " can't be opened because it isn't UTF-8 text."));
  Expect(rig.SaidText(Quoted("big.txt") +
                      " can't be opened because it is too big."));
  Expect(rig.SaidText(Quoted("mem.txt") +
                      " can't be opened because there isn't enough memory."));
  // Each refused document is destroyed; the untitled one stays.
  Expect(rig.log.destroyed == 3);
  Expect(rig.log.created == 4);
}

// Covers: adoption R12: with no wording set, the alert says the default.
void TestAnUnreadableFileShowsTheDefaultWordingWhenNoneIsSet() {
  DocumentRig rig{DocumentOptions()};
  rig.files.contents["/a/bad.txt"] = "bad";
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({{.act = nullptr, .sent = {app::Open{"/a/bad.txt"}}}}) == 1);

  Expect(rig.SaidText(Quoted("bad.txt") +
                      " can't be opened because this app can't read it."));
}

// Covers: adoption R11: a document with no name set is saved as `Untitled`.
void TestTheSaveWindowSuggestsUntitledByDefault() {
  DocumentRig rig{DocumentOptions()};

  SaveAsAUserSavesAsBudget(rig);

  Expect(rig.choosers.records.size() == 1);
  Expect(rig.choosers.records.at(0).name == "Untitled");
}

void TestAnEditRetitlesTheWindow() {
  DocumentRig rig(Options());
  StartWithNotes(rig);

  Expect(
      rig.Turns({{.act = nullptr, .sent = {app::Open{kNotes}}},
                 {.act = [&] { rig.log.alive.at(1)->Edit(true); }, .sent = {}},
                 {.act = nullptr, .sent = {}}}) == 1);

  Expect(rig.TitleOf(2) == "notes.txt" + kEdited);
}

void TestTheFileItemsAreNumberedAsTheTestsUseThem() {
  DocumentRig rig(Options());
  Expect(rig.controller.Start().has_value());
  Expect(rig.harness.Run() == 1);

  Expect(rig.ItemId("File", "New") == kNew);
  Expect(rig.ItemId("File", "Open\xE2\x80\xA6") == kOpen);
  Expect(rig.ItemId("File", "Close Window") == kCloseWindow);
  Expect(rig.ItemId("File", "Save") == kSave);
  Expect(rig.ItemId("File", "Save As\xE2\x80\xA6") == kSaveAs);
}

void TestNewMakesAnotherUntitledWindowNumbered() {
  DocumentRig rig(Options());
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({{.act = nullptr, .sent = {app::Picked{kNew}}}}) == 1);

  Expect(rig.WindowTitles() ==
         (std::vector<std::string>{"Untitled", "Untitled 2"}));
}

void TestReopenMakesAnUntitledWindow() {
  DocumentRig rig(Options());
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({{.act = nullptr, .sent = {app::Reopen{}}}}) == 1);

  Expect(rig.WindowTitles().size() == 2);
}

void TestSaveSettlesThenWritesTheFileAndTellsTheDocument() {
  DocumentRig rig(Options());
  StartWithNotes(rig);

  SaveNotes(rig);

  Expect(rig.files.saved.size() == 1);
  Expect(rig.files.saved.at(0).path == kNotes);
  Expect(rig.files.saved.at(0).text == "hello");
  Expect(rig.files.saved.at(0).replace);
  Expect(rig.log.events ==
         (std::vector<std::string>{"settle", "write", "saved"}));
}

void TestASettleAnsweredInsideItsCallIsTakenInALaterTurn() {
  DocumentRig rig(Options());
  rig.log.settling = DocumentLog::Settling::kAtOnce;
  StartWithNotes(rig);

  SaveNotes(rig);

  Expect(rig.files.saved.size() == 1);
  Expect(rig.log.events ==
         (std::vector<std::string>{"settle", "write", "saved"}));
}

void TestASettleThatFailsDropsTheSave() {
  DocumentRig rig(Options());
  rig.files.contents[kNotes] = "hello";
  rig.log.settling = DocumentLog::Settling::kFalse;
  Expect(rig.controller.Start().has_value());

  OpenNotesThen(rig, {.act = nullptr, .sent = {app::Picked{kSave}}});

  Expect(rig.files.saved.empty());
}

void TestASaveWhileTheCommitWaitsIsIgnored() {
  DocumentRig rig(Options());
  rig.files.contents[kNotes] = "hello";
  rig.log.settling = DocumentLog::Settling::kNever;
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({{.act = nullptr, .sent = {app::Open{kNotes}}},
                    {.act = nullptr, .sent = {app::Picked{kSave}}},
                    {.act = nullptr,
                     .sent = {app::Picked{kSave}, app::Picked{kSaveAs}}}}) ==
         1);

  Expect(rig.files.saved.empty());
  // One settle only: the repeated asks were ignored.
  int settles = 0;
  for (const auto &event : rig.log.events) {
    settles += event == "settle" ? 1 : 0;
  }
  Expect(settles == 1);
}

void TestAFailedWriteShowsItsAlertAndTheDocumentStaysEdited() {
  DocumentRig rig(Options());
  rig.files.save_error = ENOSPC;
  StartWithNotes(rig);

  OpenNotesThen(rig, {.act = nullptr, .sent = {app::Picked{kSave}}});

  Expect(rig.SaidText(Quoted("notes.txt") +
                      " couldn't be saved: No space left on device"));
}

void TestSaveAsAsksTheChooserForTheNameAndGainsTheExtension() {
  DocumentRig rig(Options());

  SaveAsAUserSavesAsBudget(rig);

  Expect(rig.choosers.records.size() == 1);
  Expect(rig.choosers.records.at(0).kind == "save");
  Expect(rig.choosers.records.at(0).name == "Untitled.csv");
  Expect(rig.files.saved.size() == 1);
  Expect(rig.files.saved.at(0).path == "/users/user/docs/budget.csv");
  Expect(!rig.files.saved.at(0).replace);
  Expect(rig.TitleOf(1) == "budget.csv");
}

void TestATakenNameShowsReplaceWhichWritesOverTheFile() {
  DocumentRig rig(Options());
  rig.files.existing.insert("/users/user/docs/budget.csv");
  rig.choosers.shown = [](FakeChooser &chooser) {
    chooser.Later(
        [&chooser] { chooser.UserSaves("/users/user/docs", "budget.csv"); });
  };
  Expect(rig.controller.Start().has_value());

  // The Replace alert is window 2; its buttons are Cancel, Replace.
  Expect(rig.Turns({{.act = nullptr, .sent = {app::Picked{kSaveAs}}},
                    {.act = nullptr, .sent = {}},
                    {.act = nullptr, .sent = {}},
                    {.act = nullptr, .sent = {ClickOn(2, 6)}},
                    {.act = nullptr, .sent = {}}}) == 1);

  Expect(rig.SaidText(Quoted("budget.csv") + " already exists. Replace it?"));
  Expect(rig.files.saved.size() == 1);
  Expect(rig.files.saved.at(0).replace);
}

void TestAChooserTheDisplayRefusesActsAsEscape() {
  DocumentRig rig(Options());
  rig.choosers.accept = false;
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({{.act = nullptr, .sent = {app::Picked{kSaveAs}}},
                    {.act = nullptr, .sent = {}}}) == 1);

  Expect(rig.files.saved.empty());
  Expect(rig.WindowTitles() == (std::vector<std::string>{"Untitled"}));
}

void TestOpenAsksTheChooserAndOpensWhatItAnswers() {
  DocumentRig rig(Options());
  rig.files.contents[kNotes] = "hello";
  rig.choosers.shown = [](FakeChooser &chooser) {
    chooser.Later([&chooser] { chooser.UserOpens(kNotes); });
  };
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({{.act = nullptr, .sent = {app::Picked{kOpen}}},
                    {.act = nullptr, .sent = {}},
                    {.act = nullptr, .sent = {}}}) == 1);

  Expect(rig.choosers.records.at(0).kind == "open");
  Expect(rig.WindowTitles() ==
         (std::vector<std::string>{"Untitled", "notes.txt"}));
}

void TestAChooserThatAnswersNoneIsDroppedWithoutBeingClosedAgain() {
  DocumentRig rig(Options());
  rig.choosers.shown = [](FakeChooser &chooser) {
    chooser.Later([&chooser] { chooser.UserEscapes(); });
  };
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({{.act = nullptr, .sent = {app::Picked{kSaveAs}}},
                    {.act = nullptr, .sent = {}},
                    {.act = nullptr, .sent = {}},
                    {.act = nullptr, .sent = {app::Picked{kSaveAs}}},
                    {.act = nullptr, .sent = {}}}) == 1);

  Expect(rig.choosers.records.size() == 2);
  // Its window had gone when it answered (toolkit-parts R41).
  Expect(rig.choosers.records.at(0).closes == 0);
}

void TestClosingAnEditedWindowAsksToSaveAndDontSaveClosesIt() {
  DocumentRig rig(Options());
  Expect(rig.controller.Start().has_value());

  // The prompt is window 2: Don't Save, Cancel, Save.
  AskToSaveThenPress(rig, {app::Close{1}}, 4);

  Expect(rig.SaidText("Save changes to " + Quoted("Untitled") + "?"));
  Expect(rig.harness.Platform().Count<app::DestroyWindow>() == 2);
  Expect(rig.files.saved.empty());
}

void TestCancelOnSaveChangesKeepsTheWindow() {
  DocumentRig rig(Options());
  Expect(rig.controller.Start().has_value());

  AskToSaveThenPress(rig, {app::Close{1}}, 6);

  // Only the prompt went.
  Expect(rig.harness.Platform().Count<app::DestroyWindow>() == 1);
}

void TestClosingAnUneditedWindowClosesItAfterTheCommit() {
  DocumentRig rig(Options());
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({{.act = nullptr, .sent = {app::Close{1}}},
                    {.act = nullptr, .sent = {}}}) == 1);

  Expect(rig.harness.Platform().Count<app::DestroyWindow>() == 1);
  Expect(rig.log.destroyed == 1);
}

void TestQuitSettlesThenQuitsWhenNothingIsEdited() {
  DocumentRig rig(Options());
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({{.act = nullptr, .sent = {app::Quit{}}},
                    {.act = nullptr, .sent = {}}}) == 0);
  // The windows go with the app: one left would stay, unresponsive (desktop
  // R20), after the app has quit (spreadsheet Smoke test, `sheet quit`).
  Expect(rig.harness.Platform().Count<app::DestroyWindow>() == 1);
}

void TestQuitWithAnEditedDocumentAsksAndCancelKeepsTheApp() {
  DocumentRig rig(Options());
  Expect(rig.controller.Start().has_value());

  AskToSaveThenPress(rig, {app::Quit{}}, 6);

  Expect(rig.SaidText("Save changes to " + Quoted("Untitled") + "?"));
}

void TestAQuitWhoseCommitFailsDoesNotGoOn() {
  DocumentRig rig(Options());
  rig.log.settling = DocumentLog::Settling::kFalse;
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({{.act = nullptr, .sent = {app::Quit{}}},
                    {.act = nullptr, .sent = {}}}) == 1);
}

void TestARefusedWindowClosesAndShowsNoMemory() {
  DocumentRig rig(Options());
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({{.act = [&] { rig.log.alive.at(0)->Refuse(); }, .sent = {}},
                    {.act = nullptr, .sent = {}},
                    {.act = nullptr, .sent = {}}}) == 1);

  Expect(rig.SaidText(Quoted("Untitled") +
                      " can't be opened because there isn't enough memory."));
  Expect(rig.harness.Platform().Count<app::DestroyWindow>() >= 1);
}

void TestAWindowTheDisplayEndsIsForgottenAndItsDocumentGoes() {
  DocumentRig rig(Options());
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({{.act = nullptr, .sent = {}},
                    {.act = [&] { rig.log.alive.at(0)->TheWindow()->Close(); },
                     .sent = {}},
                    {.act = nullptr, .sent = {}},
                    {.act = nullptr, .sent = {}}}) == 1);

  Expect(rig.log.destroyed == 1);
}

// Covers: toolkit-parts R75: a document's window is made with the title, size
// and least size, and holds what the build put in it.
void TestADocumentWindowHoldsWhatTheBuildMade() {
  Harness harness;
  const auto shown = ShowDocumentWindow(
      harness.App(), "Notes", {.width = 640, .height = 480},
      {.width = 320, .height = 200},
      [](Window &window) -> std::expected<void, Error> {
        const auto content = window.SetContent(std::make_unique<Label>("Hi"));
        return content ? std::expected<void, Error>()
                       : std::unexpected(content.error());
      });
  Expect(shown.has_value());

  Expect(harness.Run() == 1);

  const auto created = SentOf<app::CreateWindow>(harness.Platform());
  Expect(created.size() == 1);
  Expect(!created.empty() && created.front().title == "Notes");
  Expect(!created.empty() && created.front().min_width == 320 &&
         created.front().min_height == 200);
  Expect(harness.Platform().Count<app::DestroyWindow>() == 0);
  Expect(!SentOf<app::SetText>(harness.Platform()).empty());
}

// Covers: toolkit-parts R75: a build that fails closes the window and its
// error is the one given.
void TestABuildThatFailsClosesTheWindowAndGivesItsError() {
  Harness harness;
  const auto shown =
      ShowDocumentWindow(harness.App(), "Notes", {.width = 640, .height = 480},
                         {.width = 320, .height = 200},
                         [](Window &) -> std::expected<void, Error> {
                           return std::unexpected(Error::kNoMemory);
                         });
  Expect(Is(shown, Error::kNoMemory));

  Expect(harness.Run() == 1);

  // The window closed before its creation was sent, so none is left.
  Expect(harness.Platform().Count<app::CreateWindow>() ==
         harness.Platform().Count<app::DestroyWindow>());
}

// Covers: toolkit-parts R75: a window the display refuses gives that error and
// never calls the build.
void TestARefusedWindowGivesTheErrorAndNeverBuilds() {
  Harness harness;
  bool built = false;
  const auto shown =
      ShowDocumentWindow(harness.App(), "Notes", {.width = 640, .height = 480},
                         {.width = 700, .height = 200},
                         [&built](Window &) -> std::expected<void, Error> {
                           built = true;
                           return {};
                         });
  Expect(!shown.has_value());
  Expect(!built);
}

// Covers: app-framework R9: a controller destroyed while its Save window is
// shown closes the window, and what the user answers in it afterwards goes
// nowhere.
void TestADestroyedControllerClosesItsSaveWindowAndAnswersGoNowhere() {
  DocumentRig rig(Options());
  PickDestroyThenAnswer(rig, kSaveAs, [](FakeChooser &chooser) {
    // The chooser lives until its close was answered.
    chooser.UserSaves("/users/user/docs", "budget");
  });

  Expect(rig.choosers.records.at(0).closes == 1);
  Expect(rig.files.saved.empty());
}

// Covers: app-framework R9: the same for the Open window.
void TestADestroyedControllerClosesItsOpenWindowAndAnswersGoNowhere() {
  DocumentRig rig(Options());
  rig.files.contents[kNotes] = "hello";
  PickDestroyThenAnswer(
      rig, kOpen, [](FakeChooser &chooser) { chooser.UserOpens(kNotes); });

  Expect(rig.choosers.records.at(0).closes == 1);
  Expect(rig.WindowTitles() == (std::vector<std::string>{"Untitled"}));
}

// Covers: app-framework R9: a destroyed controller leaves no handler on the
// application: a reopen, an open and a quit make no window and run nothing of
// it.
void TestADestroyedControllerLeavesNoHandlersOnTheApplication() {
  DocumentRig rig(Options());
  rig.files.contents[kNotes] = "hello";
  Expect(rig.controller.Start().has_value());
  Expect(rig.Turns({{.act = [&rig] { rig.DestroyController(); }, .sent = {}},
                    {.act = nullptr, .sent = {app::Reopen{}}},
                    {.act = nullptr, .sent = {app::Open{kNotes}}},
                    {.act = nullptr, .sent = {app::Quit{}}}}) == 0);

  Expect(rig.WindowTitles() == (std::vector<std::string>{"Untitled"}));
}

// Covers: app-framework R9: a destroyed controller closes the windows of its
// documents, and makes none after.
void TestADestroyedControllerClosesTheWindowsOfItsDocuments() {
  DocumentRig rig(Options());
  Expect(rig.controller.Start().has_value());
  Expect(rig.Turns({{.act = [&rig] { rig.DestroyController(); }, .sent = {}},
                    // The window closes as the destroying turn ends: it is
                    // gone before the Quit, which would close it either way.
                    {.act =
                         [&rig] {
                           Expect(rig.harness.Platform()
                                      .Count<app::DestroyWindow>() == 1);
                         },
                     .sent = {}},
                    {.act = nullptr, .sent = {app::Reopen{}}},
                    {.act = nullptr, .sent = {app::Quit{}}}}) == 0);

  Expect(rig.harness.Platform().Count<app::DestroyWindow>() == 1);
  Expect(rig.WindowTitles() == (std::vector<std::string>{"Untitled"}));
}

// Starts the rig's controller, and makes `windows_gone` the number of windows
// the worker was told to destroy as its document is destroyed. `windows_gone`
// must outlive the rig.
void StartCountingWindowsGone(DocumentRig &rig,
                              std::optional<std::size_t> &windows_gone) {
  rig.log.on_destroyed = [&rig, &windows_gone] {
    windows_gone = rig.harness.Platform().Count<app::DestroyWindow>();
  };
  Expect(rig.controller.Start().has_value());
}

// Covers: toolkit-polish R43 (its safety): a document is destroyed in the turn
// its window closes by its close button, before the window is, so a handler it
// gave a menu never reaches a gone bar.
void TestADocumentIsDestroyedBeforeItsWindowWhenTheCloseButtonClosesIt() {
  std::optional<std::size_t> windows_gone_by_then;
  DocumentRig rig(Options());
  StartCountingWindowsGone(rig, windows_gone_by_then);

  Expect(rig.Turns({{.act = nullptr, .sent = {app::Close{1}}},
                    {.act = nullptr, .sent = {}},
                    {.act = [&rig] { Expect(rig.log.destroyed == 1); },
                     .sent = {}}}) == 1);

  Expect(windows_gone_by_then == 0);
  Expect(rig.harness.Platform().Count<app::DestroyWindow>() == 1);
}

// Covers: toolkit-polish R43 (its safety): an app that closes its own
// document's window has the document destroyed before `Close` returns, and
// before the window is.
void TestADocumentIsDestroyedBeforeCloseReturnsWhenTheAppClosesItsWindow() {
  std::optional<std::size_t> windows_gone_by_then;
  DocumentRig rig(Options());
  StartCountingWindowsGone(rig, windows_gone_by_then);

  Expect(rig.Turns({{.act = nullptr, .sent = {}},
                    {.act =
                         [&rig] {
                           rig.log.alive.at(0)->TheWindow()->Close();
                           Expect(rig.log.destroyed == 1);
                         },
                     .sent = {}},
                    {.act = nullptr, .sent = {}}}) == 1);

  Expect(windows_gone_by_then == 0);
}

// Covers: toolkit-polish R43 (its safety): a document whose `Show` is refused
// with No memory is destroyed in the turn of the refusal, while the alert about
// it waits for its answer.
void TestARefusedShowsDocumentIsDestroyedBeforeTheAlertIsAnswered() {
  DocumentRig rig(Options());
  rig.log.show_error = Error::kNoMemory;

  Expect(rig.controller.Start().has_value());
  Expect(rig.Turns({{.act = nullptr, .sent = {}},
                    {.act =
                         [&rig] {
                           Expect(rig.log.destroyed == 1);
                           Expect(rig.SaidText(
                               Quoted("Untitled") +
                               " can't be opened because there isn't enough "
                               "memory."));
                         },
                     .sent = {}}}) == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestADocumentIsDestroyedBeforeItsWindowWhenTheCloseButtonClosesIt();
  TestADocumentIsDestroyedBeforeCloseReturnsWhenTheAppClosesItsWindow();
  TestARefusedShowsDocumentIsDestroyedBeforeTheAlertIsAnswered();
  TestADocumentWindowHoldsWhatTheBuildMade();
  TestABuildThatFailsClosesTheWindowAndGivesItsError();
  TestARefusedWindowGivesTheErrorAndNeverBuilds();
  TestStartMakesOneUntitledWindowAndTheFileMenuFirst();
  TestAFirstWindowTheDisplayRefusesFailsTheStart();
  TestAFirstWindowThatCantBeHeldShowsNoMemoryAndStartGoesOn();
  TestTheEditMenuComesOnlyWhenAsked();
  TestUndoAndRedoActOnTheFocusedDocumentAndAreEnabledByIt();
  TestEditedFollowsTheStacksCleanMark();
  TestAnOpenReadsTheFileAndShowsItsWindowTitledByItsName();
  TestOpeningTheSameFileTwiceRaisesItsWindow();
  TestAFileThatCantBeReadShowsItsAlert();
  TestAFileTheDocumentRefusesShowsItsAlertAndTheDocumentIsDropped();
  TestAnUnreadableFileShowsTheDefaultWordingWhenNoneIsSet();
  TestTheSaveWindowSuggestsUntitledByDefault();
  TestAnEditRetitlesTheWindow();
  TestTheFileItemsAreNumberedAsTheTestsUseThem();
  TestNewMakesAnotherUntitledWindowNumbered();
  TestReopenMakesAnUntitledWindow();
  TestSaveSettlesThenWritesTheFileAndTellsTheDocument();
  TestASettleAnsweredInsideItsCallIsTakenInALaterTurn();
  TestASettleThatFailsDropsTheSave();
  TestASaveWhileTheCommitWaitsIsIgnored();
  TestAFailedWriteShowsItsAlertAndTheDocumentStaysEdited();
  TestSaveAsAsksTheChooserForTheNameAndGainsTheExtension();
  TestATakenNameShowsReplaceWhichWritesOverTheFile();
  TestAChooserTheDisplayRefusesActsAsEscape();
  TestOpenAsksTheChooserAndOpensWhatItAnswers();
  TestAChooserThatAnswersNoneIsDroppedWithoutBeingClosedAgain();
  TestClosingAnEditedWindowAsksToSaveAndDontSaveClosesIt();
  TestCancelOnSaveChangesKeepsTheWindow();
  TestClosingAnUneditedWindowClosesItAfterTheCommit();
  TestQuitSettlesThenQuitsWhenNothingIsEdited();
  TestQuitWithAnEditedDocumentAsksAndCancelKeepsTheApp();
  TestAQuitWhoseCommitFailsDoesNotGoOn();
  TestARefusedWindowClosesAndShowsNoMemory();
  TestAWindowTheDisplayEndsIsForgottenAndItsDocumentGoes();
  TestADestroyedControllerClosesItsSaveWindowAndAnswersGoNowhere();
  TestADestroyedControllerClosesItsOpenWindowAndAnswersGoNowhere();
  TestADestroyedControllerLeavesNoHandlersOnTheApplication();
  TestADestroyedControllerClosesTheWindowsOfItsDocuments();
  return check_status();
}
