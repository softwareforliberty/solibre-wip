// Covers: text-editor R19, R20, R21, R22, spreadsheet R52
//
// Text Editor's documents: what Start, Reopen and New open, what Open does
// with each result of reading a path (a window, a raise of the window that
// holds the same file, or an alert), a refused set closing its window, the
// focused window and the File menu's enabled items, and an alert's buttons.
#include "core/document_state.h"

#include <cerrno>
#include <cstddef>
// jscpd:ignore-start (each test names the symbols it uses)
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <solibre/app-framework/document_files.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/state_fixtures.h"

// The ids and numbers are the tests' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::appframework::FileId;
using solibre::appframework::Refusal;
using solibre::appframework::detail::AlertButton;
using solibre::appframework::detail::AlertKind;
using solibre::appframework::detail::DialogId;
using solibre::appframework::detail::DocId;
using solibre::appframework::detail::DocumentState;
using solibre::appframework::detail::Effects;
using solibre::appframework::detail::OpenResult;
using solibre::testing::Expect;
// jscpd:ignore-end
using solibre::appframework::ReadFailure;

using solibre::appframework::detail::testing::ExpectKinds;
using solibre::appframework::detail::testing::Kind;
using solibre::appframework::detail::testing::OpenWith;
using solibre::appframework::detail::testing::Through;

const std::string kNotes = "/users/user/notes.txt";
const std::string kOther = "/users/user/other.txt";

OpenResult Text(std::uint64_t inode) {
  return FileId{.device = 1, .inode = inode};
}

OpenResult Failed(ReadFailure::Kind kind, int error = 0) {
  return ReadFailure{.kind = kind, .error = error};
}

// Opens `path` as the text of the file with the inode, and gives the id of
// the document that opened.
DocId Opened(DocumentState &state, const std::string &path,
             std::uint64_t inode) {
  const Effects shown = OpenWith(state, path, Text(inode));
  ExpectKinds(shown, {Kind::kShowDocument, Kind::kWatch, Kind::kRecentAdd});
  Expect(shown.front().path == path);
  return shown.empty() ? 0 : shown.front().doc;
}

void TestStartedNotOpeningItOpensOneUntitledDocument() {
  DocumentState state;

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
  DocumentState state;

  Expect(state.Start(true).empty());
  Expect(state.Documents().empty());
  Expect(!state.FocusedDocument());

  const DocId opened = Opened(state, kNotes, 10);
  Expect(state.Documents().size() == 1);
  Expect(state.Find(opened) != nullptr);
}

void TestReopenAndNewOpenUntitledDocumentsNumberedFromTheLowestFree() {
  DocumentState state;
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
  DocumentState state;
  Expect(state.Start(true).empty());
  const DocId first = state.New().front().doc;
  const DocId second = state.New().front().doc;
  Expect(state.Title(first) == "Untitled");
  Expect(state.Title(second) == "Untitled 2");

  const Effects refused = state.ContentRefused(first);
  const Effects again = state.New();

  Expect(!refused.empty());
  Expect(again.front().name == "Untitled");
  Expect(state.Title(again.front().doc) == "Untitled");
  Expect(state.Title(second) == "Untitled 2");
}

void TestADocumentOpenedFromAFileIsTitledByItsDisplayName() {
  DocumentState state;
  Expect(state.Start(true).empty());

  const Effects shown = OpenWith(state, "/users/user/bad-\xFF.txt", Text(5));

  ExpectKinds(shown, {Kind::kShowDocument, Kind::kWatch, Kind::kRecentAdd});
  Expect(shown.front().name == "bad-\xEF\xBF\xBD.txt");
  Expect(state.Title(shown.front().doc) == "bad-\xEF\xBF\xBD.txt");
  const solibre::appframework::detail::OpenDocument *document =
      state.Find(shown.front().doc);
  Expect(document != nullptr && document->path == "/users/user/bad-\xFF.txt");
  Expect(document != nullptr &&
         document->file == std::optional(FileId{.device = 1, .inode = 5}));
}

void TestAnOpenIsReadFirstAndOpensNothingUntilItsResult() {
  DocumentState state;
  Expect(state.Start(true).empty());

  const Effects effects = DocumentState::Open(kNotes);

  ExpectKinds(effects, {Kind::kRead});
  Expect(effects.front().path == kNotes);
  Expect(state.Documents().empty());
}

void TestAPathAWindowAlreadyHoldsIsRaisedNotOpenedAgain() {
  DocumentState state;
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
  DocumentState state;
  Expect(state.Start(true).empty());
  Expect(Opened(state, kNotes, 10) != 0);
  const Effects shown =
      OpenWith(state, kOther, FileId{.device = 2, .inode = 10});

  ExpectKinds(shown, {Kind::kShowDocument, Kind::kWatch, Kind::kRecentAdd});
  Expect(state.Documents().size() == 2);
}

void TestEachFailureOfAnOpenShowsItsOwnAlert() {
  struct Case {
    OpenResult result;
    AlertKind alert;
    int error;
  };
  const std::vector<Case> cases = {
      {.result = Failed(ReadFailure::Kind::kNotAFile),
       .alert = AlertKind::kNotAFile,
       .error = 0},
      {.result = Failed(ReadFailure::Kind::kNoMemory),
       .alert = AlertKind::kNoMemory,
       .error = 0},
      {.result = Refusal::kUnreadable,
       .alert = AlertKind::kUnreadable,
       .error = 0},
      {.result = Refusal::kTooBig, .alert = AlertKind::kTooBig, .error = 0},
      {.result = Refusal::kNoMemory, .alert = AlertKind::kNoMemory, .error = 0},
      {.result = Failed(ReadFailure::Kind::kError, EACCES),
       .alert = AlertKind::kOpenFailed,
       .error = EACCES}};
  for (const Case &each : cases) {
    DocumentState state;
    Expect(state.Start(true).empty());
    const Effects effects = OpenWith(state, kNotes, each.result);

    ExpectKinds(effects, {Kind::kShowAlert});
    Expect(effects.front().alert == each.alert);
    Expect(effects.front().error == each.error);
    Expect(effects.front().name == "notes.txt");
    Expect(state.Documents().empty());
    Expect(state.Alerts() ==
           std::vector<solibre::appframework::detail::DialogId>{
               effects.front().dialog});
  }
}

void TestTheAlertNamesTheFileAsFilesShowsIt() {
  DocumentState state;
  Expect(state.Start(true).empty());
  const Effects effects = OpenWith(state, "/a/\xFF", Refusal::kUnreadable);

  Expect(effects.front().name == "\xEF\xBF\xBD");
}

void TestFailedOpensShowAlertsOfTheirOwnAtOnce() {
  DocumentState state;
  Expect(state.Start(true).empty());
  const Effects first = OpenWith(state, kNotes, Refusal::kUnreadable);
  const Effects second = OpenWith(state, kOther, Refusal::kUnreadable);

  Expect(first.front().dialog != second.front().dialog);
  Expect(state.Alerts().size() == 2);
}

void TestAnAlertsOkAndEscapeCloseIt() {
  DocumentState state;
  Expect(state.Start(true).empty());
  const auto shown =
      OpenWith(state, kNotes, Refusal::kUnreadable).front().dialog;
  const auto other =
      OpenWith(state, kOther, Refusal::kUnreadable).front().dialog;

  const Effects ok = state.Pressed(shown, AlertButton::kOk);
  const Effects escaped = state.Escaped(other);

  ExpectKinds(ok, {Kind::kCloseDialog});
  Expect(ok.front().dialog == shown);
  ExpectKinds(escaped, {Kind::kCloseDialog});
  Expect(escaped.front().dialog == other);
  Expect(state.Alerts().empty());
}

void TestAnAlertThatIsNotShownIsIgnored() {
  DocumentState state;
  Expect(state.Start(true).empty());

  Expect(state.Pressed(99, AlertButton::kOk).empty());
  Expect(state.Escaped(99).empty());
}

void TestARefusedSetClosesItsWindowAndShowsNoMemory() {
  DocumentState state;
  Expect(state.Start(true).empty());
  const DocId doc = Opened(state, kNotes, 10);

  const Effects effects = state.ContentRefused(doc);

  ExpectKinds(effects, {Kind::kCloseDocument, Kind::kShowAlert});
  Expect(effects.front().doc == doc);
  Expect(effects.back().alert == AlertKind::kNoMemory);
  Expect(effects.back().name == "notes.txt");
  Expect(state.Find(doc) == nullptr);
  Expect(state.Documents().empty());
}

void TestARefusedSetOfAnUnknownDocumentDoesNothing() {
  DocumentState state;
  Expect(state.Start(true).empty());

  Expect(state.ContentRefused(42).empty());
}

void TestRefusedTheSameFileCanBeOpenedAgain() {
  DocumentState state;
  Expect(state.Start(true).empty());
  const DocId doc = Opened(state, kNotes, 10);
  Expect(!state.ContentRefused(doc).empty());

  const Effects again = OpenWith(state, kNotes, Text(10));

  ExpectKinds(again, {Kind::kShowDocument, Kind::kWatch, Kind::kRecentAdd});
}

void TestTheMenuActsOnTheWindowThatLastHadTheFocus() {
  DocumentState state;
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
  DocumentState state;
  Expect(state.Start(true).empty());
  const DocId doc = Opened(state, kNotes, 10);

  state.Focused(77);

  Expect(state.FocusedDocument() == std::optional(doc));
}

void TestTheFocusFallsBackToTheWindowBeforeWhenOneCloses() {
  DocumentState state;
  Expect(state.Start(true).empty());
  const DocId first = Opened(state, kNotes, 10);
  const DocId second = Opened(state, kOther, 11);
  state.Focused(first);
  Expect(!state.ContentRefused(first).empty());

  Expect(state.FocusedDocument() == std::optional(second));
  Expect(!state.ContentRefused(second).empty());

  Expect(!state.FocusedDocument());
  Expect(!state.Menu().close);
}

void TestEachDocumentHasItsOwnIdThatIsNeverGivenAgain() {
  DocumentState state;
  Expect(state.Start(true).empty());
  const DocId first = Opened(state, kNotes, 10);
  Expect(!state.ContentRefused(first).empty());

  const DocId second = Opened(state, kNotes, 10);

  Expect(first != second);
}

void TestEachNewDocumentAndDialogGetsTheNextId() {
  DocumentState state;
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
  DocumentState state;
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
  DocumentState state;
  Expect(state.Start(true).empty());
  const DocId first = Opened(state, kNotes, 10);
  const DocId second = Opened(state, kOther, 11);

  const DialogId save = Through(state, state.SaveAs(second)).front().dialog;
  Expect(state.DialogOf(first) == std::nullopt);
  Expect(state.DialogOf(second) == std::optional(save));
  Expect(state.OpenDialog() == std::nullopt);

  const DialogId open = state.OpenWindow().front().dialog;
  Expect(state.OpenDialog() == std::optional(open));
  Expect(state.DialogOf(0) == std::nullopt);
  Expect(state.DialogOf(second) == std::optional(save));
}

void TestARefusedSetForgetsOnlyItsOwnPendingWrite() {
  DocumentState state;
  Expect(state.Start(true).empty());
  const DocId first = Opened(state, kNotes, 10);
  const DocId second = Opened(state, kOther, 11);
  Expect(!state.Edited(second, true).empty());
  ExpectKinds(Through(state, state.Save(first)), {Kind::kWrite});
  ExpectKinds(Through(state, state.Save(second)), {Kind::kWrite});
  Expect(!state.ContentRefused(first).empty());

  ExpectKinds(state.Written(second, FileId{.device = 1, .inode = 11}),
              {Kind::kRetitle});
  Expect(state.Written(first, FileId{.device = 1, .inode = 10}).empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestStartedNotOpeningItOpensOneUntitledDocument();
  TestStartedOpeningItOpensNothingAndOnlyTheOpenedWindows();
  TestReopenAndNewOpenUntitledDocumentsNumberedFromTheLowestFree();
  TestAnUntitledNumberIsOnlyOfOpenUntitledWindows();
  TestADocumentOpenedFromAFileIsTitledByItsDisplayName();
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
