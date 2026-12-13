// Covers: text-editor R19, R20, R21, R22
//
// Text Editor's documents: what Start, Reopen and New open, what Open does
// with each result of reading a path (a window, a raise of the window that
// holds the same file, or an alert), a refused set closing its window, the
// focused window and the File menu's enabled items, and an alert's buttons.
#include "core/editor_state.h"

#include <cerrno>
#include <cstddef>
// jscpd:ignore-start (each test names the symbols it uses)
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/document_text.h"
#include "core/editor_ports.h"
#include "state_fixtures.h"

// The ids and numbers are the tests' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::texteditor::AlertKind;
using solibre::texteditor::Button;
using solibre::texteditor::DialogId;
using solibre::texteditor::DocId;
using solibre::texteditor::EditorState;
using solibre::texteditor::Effects;
using solibre::texteditor::Ending;
using solibre::texteditor::FileId;
using solibre::texteditor::NotText;
using solibre::texteditor::OpenResult;
// jscpd:ignore-end
using solibre::texteditor::ReadFailure;
using solibre::texteditor::ReadText;

using solibre::texteditor::testing::ExpectKinds;
using solibre::texteditor::testing::Kind;
using solibre::texteditor::testing::OpenWith;

const std::string kNotes = "/users/user/notes.txt";
const std::string kOther = "/users/user/other.txt";

OpenResult Text(std::uint64_t inode, Ending ending = Ending::kLf) {
  return ReadText{FileId{1, inode}, ending};
}

OpenResult Failed(ReadFailure::Kind kind, int error = 0) {
  return ReadFailure{kind, error};
}

// Opens `path` as the text of the file with the inode, and gives the id of
// the document that opened.
DocId Opened(EditorState &state, const std::string &path, std::uint64_t inode) {
  const Effects shown = OpenWith(state, path, Text(inode));
  ExpectKinds(shown, {Kind::kShowDocument});
  Expect(shown.front().path == path);
  return shown.empty() ? 0 : shown.front().doc;
}

void TestStartedNotOpeningItOpensOneUntitledDocument() {
  EditorState state;

  const Effects effects = state.Start(false);

  ExpectKinds(effects, {Kind::kShowDocument});
  Expect(state.Documents().size() == 1);
  Expect(effects.front().name == "Untitled");
  Expect(effects.front().path.empty());
  Expect(state.Documents().front().path.empty());
  Expect(state.Documents().front().untitled == 1);
  Expect(!state.Documents().front().edited);
}

void TestStartedOpeningItOpensNothingAndOnlyTheOpenedWindows() {
  EditorState state;

  Expect(state.Start(true).empty());
  Expect(state.Documents().empty());
  Expect(!state.FocusedDocument());

  const DocId opened = Opened(state, kNotes, 10);
  Expect(state.Documents().size() == 1);
  Expect(state.Find(opened) != nullptr);
}

void TestReopenAndNewOpenUntitledDocumentsNumberedFromTheLowestFree() {
  EditorState state;
  Expect(state.Start(false).size() == 1);

  const Effects reopened = state.Reopen();
  const Effects made = state.New();

  ExpectKinds(reopened, {Kind::kShowDocument});
  ExpectKinds(made, {Kind::kShowDocument});
  Expect(reopened.front().name == "Untitled 2");
  Expect(made.front().name == "Untitled 3");
  Expect(state.Documents().size() == 3);
}

void TestAnUntitledNumberIsOnlyOfOpenUntitledWindows() {
  EditorState state;
  Expect(state.Start(true).empty());
  const DocId first = state.New().front().doc;
  const DocId second = state.New().front().doc;
  Expect(state.Title(first) == "Untitled");
  Expect(state.Title(second) == "Untitled 2");

  const Effects refused = state.TextRefused(first);
  const Effects again = state.New();

  Expect(!refused.empty());
  Expect(again.front().name == "Untitled");
  Expect(state.Title(again.front().doc) == "Untitled");
  Expect(state.Title(second) == "Untitled 2");
}

void TestADocumentOpenedFromAFileIsTitledByItsDisplayName() {
  EditorState state;
  Expect(state.Start(true).empty());

  const Effects shown = OpenWith(state, "/users/user/bad-\xFF.txt", Text(5));

  Expect(shown.size() == 1);
  Expect(shown.front().name == "bad-\xEF\xBF\xBD.txt");
  Expect(state.Title(shown.front().doc) == "bad-\xEF\xBF\xBD.txt");
  const solibre::texteditor::Document *document = state.Find(shown.front().doc);
  Expect(document != nullptr && document->path == "/users/user/bad-\xFF.txt");
  Expect(document != nullptr && document->file == std::optional(FileId{1, 5}));
}

void TestADocumentKeepsItsFilesEnding() {
  EditorState state;
  Expect(state.Start(true).empty());
  const Effects shown = OpenWith(state, kNotes, Text(7, Ending::kCrLf));

  Expect(state.Find(shown.front().doc)->ending == Ending::kCrLf);
}

void TestAnOpenIsReadFirstAndOpensNothingUntilItsResult() {
  EditorState state;
  Expect(state.Start(true).empty());

  const Effects effects = EditorState::Open(kNotes);

  ExpectKinds(effects, {Kind::kRead});
  Expect(effects.front().path == kNotes);
  Expect(state.Documents().empty());
}

void TestAPathAWindowAlreadyHoldsIsRaisedNotOpenedAgain() {
  EditorState state;
  Expect(state.Start(true).empty());
  const DocId first = Opened(state, kNotes, 10);
  const DocId second = Opened(state, kOther, 11);

  // The same file by another path: the same device and inode.
  const Effects raised = OpenWith(state, "/links/notes", Text(10));

  ExpectKinds(raised, {Kind::kRaiseDocument});
  Expect(raised.front().doc == first);
  Expect(state.Documents().size() == 2);
  Expect(state.Find(second) != nullptr);
}

void TestAFileOnAnotherDeviceIsAnotherDocument() {
  EditorState state;
  Expect(state.Start(true).empty());
  Expect(Opened(state, kNotes, 10) != 0);
  const Effects shown =
      OpenWith(state, kOther, ReadText{FileId{2, 10}, Ending::kLf});

  ExpectKinds(shown, {Kind::kShowDocument});
  Expect(state.Documents().size() == 2);
}

void TestEachFailureOfAnOpenShowsItsOwnAlert() {
  struct Case {
    OpenResult result;
    AlertKind alert;
    int error;
  };
  const std::vector<Case> cases = {
      {Failed(ReadFailure::Kind::kNotAFile), AlertKind::kNotAFile, 0},
      {Failed(ReadFailure::Kind::kNoMemory), AlertKind::kNoMemory, 0},
      {NotText{}, AlertKind::kNotText, 0},
      {Failed(ReadFailure::Kind::kError, EACCES), AlertKind::kOpenFailed,
       EACCES}};
  for (const Case &each : cases) {
    EditorState state;
    Expect(state.Start(true).empty());
    const Effects effects = OpenWith(state, kNotes, each.result);

    ExpectKinds(effects, {Kind::kShowAlert});
    Expect(effects.front().alert == each.alert);
    Expect(effects.front().error == each.error);
    Expect(effects.front().name == "notes.txt");
    Expect(state.Documents().empty());
    Expect(state.Alerts() ==
           std::vector<solibre::texteditor::DialogId>{effects.front().dialog});
  }
}

void TestTheAlertNamesTheFileAsFilesShowsIt() {
  EditorState state;
  Expect(state.Start(true).empty());
  const Effects effects = OpenWith(state, "/a/\xFF", NotText{});

  Expect(effects.front().name == "\xEF\xBF\xBD");
}

void TestFailedOpensShowAlertsOfTheirOwnAtOnce() {
  EditorState state;
  Expect(state.Start(true).empty());
  const Effects first = OpenWith(state, kNotes, NotText{});
  const Effects second = OpenWith(state, kOther, NotText{});

  Expect(first.front().dialog != second.front().dialog);
  Expect(state.Alerts().size() == 2);
}

void TestAnAlertsOkAndEscapeCloseIt() {
  EditorState state;
  Expect(state.Start(true).empty());
  const auto shown = OpenWith(state, kNotes, NotText{}).front().dialog;
  const auto other = OpenWith(state, kOther, NotText{}).front().dialog;

  const Effects ok = state.Pressed(shown, Button::kOk);
  const Effects escaped = state.Escaped(other);

  ExpectKinds(ok, {Kind::kCloseDialog});
  Expect(ok.front().dialog == shown);
  ExpectKinds(escaped, {Kind::kCloseDialog});
  Expect(escaped.front().dialog == other);
  Expect(state.Alerts().empty());
}

void TestAnAlertThatIsNotShownIsIgnored() {
  EditorState state;
  Expect(state.Start(true).empty());

  Expect(state.Pressed(99, Button::kOk).empty());
  Expect(state.Escaped(99).empty());
}

void TestARefusedSetClosesItsWindowAndShowsNoMemory() {
  EditorState state;
  Expect(state.Start(true).empty());
  const DocId doc = Opened(state, kNotes, 10);

  const Effects effects = state.TextRefused(doc);

  ExpectKinds(effects, {Kind::kCloseDocument, Kind::kShowAlert});
  Expect(effects.front().doc == doc);
  Expect(effects.back().alert == AlertKind::kNoMemory);
  Expect(effects.back().name == "notes.txt");
  Expect(state.Find(doc) == nullptr);
  Expect(state.Documents().empty());
}

void TestARefusedSetOfAnUnknownDocumentDoesNothing() {
  EditorState state;
  Expect(state.Start(true).empty());

  Expect(state.TextRefused(42).empty());
}

void TestRefusedTheSameFileCanBeOpenedAgain() {
  EditorState state;
  Expect(state.Start(true).empty());
  const DocId doc = Opened(state, kNotes, 10);
  Expect(!state.TextRefused(doc).empty());

  const Effects again = OpenWith(state, kNotes, Text(10));

  ExpectKinds(again, {Kind::kShowDocument});
}

void TestTheMenuActsOnTheWindowThatLastHadTheFocus() {
  EditorState state;
  Expect(state.Start(true).empty());
  Expect(!state.Menu().close);

  const DocId first = Opened(state, kNotes, 10);
  const DocId second = Opened(state, kOther, 11);
  Expect(state.Menu().close);
  Expect(state.FocusedDocument() == std::optional(second));

  state.Focused(first);
  Expect(state.FocusedDocument() == std::optional(first));
  state.Focused(second);
  Expect(state.FocusedDocument() == std::optional(second));
}

void TestAFocusedWindowThatIsNotOpenIsIgnored() {
  EditorState state;
  Expect(state.Start(true).empty());
  const DocId doc = Opened(state, kNotes, 10);

  state.Focused(77);

  Expect(state.FocusedDocument() == std::optional(doc));
}

void TestTheFocusFallsBackToTheWindowBeforeWhenOneCloses() {
  EditorState state;
  Expect(state.Start(true).empty());
  const DocId first = Opened(state, kNotes, 10);
  const DocId second = Opened(state, kOther, 11);
  state.Focused(first);
  Expect(!state.TextRefused(first).empty());

  Expect(state.FocusedDocument() == std::optional(second));
  Expect(!state.TextRefused(second).empty());

  Expect(!state.FocusedDocument());
  Expect(!state.Menu().close);
}

void TestEachDocumentHasItsOwnIdThatIsNeverGivenAgain() {
  EditorState state;
  Expect(state.Start(true).empty());
  const DocId first = Opened(state, kNotes, 10);
  Expect(!state.TextRefused(first).empty());

  const DocId second = Opened(state, kNotes, 10);

  Expect(first != second);
}

void TestEachNewDocumentAndDialogGetsTheNextId() {
  EditorState state;
  Expect(state.Start(true).empty());
  const DocId first = Opened(state, kNotes, 10);
  const DocId second = Opened(state, kOther, 11);
  const DocId third = state.New().front().doc;
  Expect(second == first + 1);
  Expect(third == second + 1);
  const Effects one =
      state.ReadDone("/a", Failed(ReadFailure::Kind::kNotAFile));
  const Effects two =
      state.ReadDone("/b", Failed(ReadFailure::Kind::kNotAFile));
  Expect(two.front().dialog == one.front().dialog + 1);
}

void TestEditedActsOnlyOnTheDocumentItNamesAndOnlyOnAChange() {
  EditorState state;
  Expect(state.Start(true).empty());
  const DocId first = Opened(state, kNotes, 10);
  const DocId second = Opened(state, kOther, 11);

  Expect(state.Edited(99, true).empty());
  Expect(state.Edited(second, false).empty());
  ExpectKinds(state.Edited(second, true), {Kind::kRetitle});
  Expect(state.Edited(second, true).empty());
  Expect(state.Find(second)->edited);
  Expect(!state.Find(first)->edited);
}

void TestADialogBelongsToItsDocumentAndTheOpenWindowToNone() {
  EditorState state;
  Expect(state.Start(true).empty());
  const DocId first = Opened(state, kNotes, 10);
  const DocId second = Opened(state, kOther, 11);

  const DialogId save = state.SaveAs(second).front().dialog;
  Expect(state.DialogOf(first) == std::nullopt);
  Expect(state.DialogOf(second) == std::optional(save));
  Expect(state.OpenDialog() == std::nullopt);

  const DialogId open = state.OpenWindow().front().dialog;
  Expect(state.OpenDialog() == std::optional(open));
  Expect(state.DialogOf(0) == std::nullopt);
  Expect(state.DialogOf(second) == std::optional(save));
}

void TestARefusedSetForgetsOnlyItsOwnPendingWrite() {
  EditorState state;
  Expect(state.Start(true).empty());
  const DocId first = Opened(state, kNotes, 10);
  const DocId second = Opened(state, kOther, 11);
  Expect(!state.Edited(second, true).empty());
  ExpectKinds(state.Save(first), {Kind::kWrite});
  ExpectKinds(state.Save(second), {Kind::kWrite});
  Expect(!state.TextRefused(first).empty());

  ExpectKinds(state.Written(second, FileId{1, 11}), {Kind::kRetitle});
  Expect(state.Written(first, FileId{1, 10}).empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestStartedNotOpeningItOpensOneUntitledDocument();
  TestStartedOpeningItOpensNothingAndOnlyTheOpenedWindows();
  TestReopenAndNewOpenUntitledDocumentsNumberedFromTheLowestFree();
  TestAnUntitledNumberIsOnlyOfOpenUntitledWindows();
  TestADocumentOpenedFromAFileIsTitledByItsDisplayName();
  TestADocumentKeepsItsFilesEnding();
  TestAnOpenIsReadFirstAndOpensNothingUntilItsResult();
  TestAPathAWindowAlreadyHoldsIsRaisedNotOpenedAgain();
  TestAFileOnAnotherDeviceIsAnotherDocument();
  TestEachFailureOfAnOpenShowsItsOwnAlert();
  TestTheAlertNamesTheFileAsFilesShowsIt();
  TestFailedOpensShowAlertsOfTheirOwnAtOnce();
  TestAnAlertsOkAndEscapeCloseIt();
  TestAnAlertThatIsNotShownIsIgnored();
  TestARefusedSetClosesItsWindowAndShowsNoMemory();
  TestARefusedSetOfAnUnknownDocumentDoesNothing();
  TestRefusedTheSameFileCanBeOpenedAgain();
  TestTheMenuActsOnTheWindowThatLastHadTheFocus();
  TestAFocusedWindowThatIsNotOpenIsIgnored();
  TestTheFocusFallsBackToTheWindowBeforeWhenOneCloses();
  TestEachDocumentHasItsOwnIdThatIsNeverGivenAgain();
  TestEachNewDocumentAndDialogGetsTheNextId();
  TestEditedActsOnlyOnTheDocumentItNamesAndOnlyOnAChange();
  TestADialogBelongsToItsDocumentAndTheOpenWindowToNone();
  TestARefusedSetForgetsOnlyItsOwnPendingWrite();
  return check_status();
}
