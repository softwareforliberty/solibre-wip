// Covers: file-tracking R15, R17, R35
//
// A Reload pressed on the Changed alert: the edit settles, the file is
// located, then read; its end gives the document the file's identity or the
// alert that failure shows on an open; a Changed since the press is dropped
// until the read ends.
#include "core/document_state.h"

// jscpd:ignore-start
#include <optional>
#include <string>

#include <solibre/app-framework/document_files.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/state_fixtures.h"
// jscpd:ignore-end

// The ids, inodes and errors are the tests' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test names the symbols it uses)
using solibre::appframework::FileId;
using solibre::appframework::ReadFailure;
using solibre::appframework::Refusal;
using solibre::appframework::detail::AlertButton;
using solibre::appframework::detail::AlertKind;
using solibre::appframework::detail::DocId;
using solibre::appframework::detail::DocumentState;
using solibre::appframework::detail::Effects;
using solibre::testing::Expect;

using solibre::appframework::detail::testing::ExpectKinds;
using solibre::appframework::detail::testing::Kind;
using solibre::appframework::detail::testing::OpenTracked;
using solibre::appframework::detail::testing::ShownChanged;
// jscpd:ignore-end

const std::string kNotes = "/users/user/documents/notes.txt";
const std::string kRenamed = "/users/user/documents/renamed.txt";

// Presses Reload on `doc`'s Changed alert, and has the edit settle: the state
// then asks where the file is.
void ReloadPressed(DocumentState &state, DocId doc) {
  const Effects pressed =
      state.Pressed(ShownChanged(state, doc), AlertButton::kReload);
  ExpectKinds(pressed, {Kind::kCloseDialog, Kind::kSettle});
}

// A reload of `doc` whose file is at `path`: the effects of the answer.
Effects LocatedAt(DocumentState &state, DocId doc, const std::string &path) {
  ReloadPressed(state, doc);
  ExpectKinds(state.Settled(doc, true), {Kind::kLocate});
  return state.Located(doc, {.path = path});
}

void TestReloadClosesTheAlertAndSettlesTheEditFirst() {
  DocumentState state;
  const DocId doc = OpenTracked(state, kNotes, 10);

  const Effects pressed =
      state.Pressed(ShownChanged(state, doc), AlertButton::kReload);

  ExpectKinds(pressed, {Kind::kCloseDialog, Kind::kSettle});
  if (pressed.size() != 2) {
    return;
  }
  Expect(pressed[1].doc == doc);
  Expect(!state.Find(doc)->edited);
}

void TestTheSettledReloadAsksWhereTheFileIsThenReadsIt() {
  DocumentState state;
  const DocId doc = OpenTracked(state, kNotes, 10);

  const Effects read = LocatedAt(state, doc, kNotes);

  ExpectKinds(read, {Kind::kReload});
  if (read.empty()) {
    return;
  }
  Expect(read.front().doc == doc);
  Expect(read.front().path == kNotes);
}

void TestAReloadReadsTheFileWhereItHasMoved() {
  DocumentState state;
  const DocId doc = OpenTracked(state, kNotes, 10);

  const Effects read = LocatedAt(state, doc, kRenamed);

  ExpectKinds(read, {Kind::kRetitle, Kind::kRecentMove, Kind::kReload});
  if (read.size() != 3) {
    return;
  }
  Expect(read[2].path == kRenamed);
}

void TestAReloadOfAFileWithNoNameLeftReadsNothing() {
  DocumentState state;
  const DocId doc = OpenTracked(state, kNotes, 10);
  ReloadPressed(state, doc);
  ExpectKinds(state.Settled(doc, true), {Kind::kLocate});

  const Effects gone = state.Located(doc, {});

  ExpectKinds(gone, {Kind::kUnwatch, Kind::kRetitle, Kind::kRecentDrop});
  Expect(state.Find(doc)->deleted);
}

void TestAReloadWhoseEditWontSettleIsKeepAsIs() {
  DocumentState state;
  const DocId doc = OpenTracked(state, kNotes, 10);
  ReloadPressed(state, doc);

  const Effects dropped = state.Settled(doc, false);

  ExpectKinds(dropped, {Kind::kRetitle});
  Expect(state.Find(doc)->edited);
}

void TestAReloadedDocumentIsTheFilesAndFollowsIt() {
  DocumentState state;
  const DocId doc = OpenTracked(state, kNotes, 10);
  Expect(!state.Edited(doc, true).empty());
  ExpectKinds(state.Pressed(ShownChanged(state, doc), AlertButton::kReload),
              {Kind::kCloseDialog, Kind::kSettle});
  ExpectKinds(state.Settled(doc, true), {Kind::kLocate});
  ExpectKinds(state.Located(doc, {.path = kNotes}), {Kind::kReload});

  const Effects done = state.Reloaded(doc, FileId{.device = 1, .inode = 11});

  ExpectKinds(done, {Kind::kRetitle, Kind::kFollow});
  if (done.size() != 2) {
    return;
  }
  Expect(done[0].name == "notes.txt");
  Expect(done[1].doc == doc);
  Expect(done[1].path == kNotes);
  Expect(!state.Find(doc)->edited);
  Expect(state.Find(doc)->file ==
         std::optional(FileId{.device = 1, .inode = 11}));
}

void TestAReloadOfAnUneditedDocumentChangesNoTitle() {
  DocumentState state;
  const DocId doc = OpenTracked(state, kNotes, 10);
  ExpectKinds(LocatedAt(state, doc, kNotes), {Kind::kReload});

  ExpectKinds(state.Reloaded(doc, FileId{.device = 1, .inode = 11}),
              {Kind::kFollow});
}

void TestAFailedReadShowsTheAlertAnOpenShowsAndLeavesTheDocumentEdited() {
  DocumentState state;
  const DocId doc = OpenTracked(state, kNotes, 10);
  ExpectKinds(LocatedAt(state, doc, kNotes), {Kind::kReload});

  const Effects failed = state.Reloaded(
      doc, ReadFailure{.kind = ReadFailure::Kind::kError, .error = 13});

  ExpectKinds(failed, {Kind::kRetitle, Kind::kShowAlert});
  if (failed.size() != 2) {
    return;
  }
  Expect(failed[0].name == "notes.txt — Edited");
  Expect(failed[1].alert == AlertKind::kOpenFailed);
  Expect(failed[1].error == 13);
  Expect(failed[1].name == "notes.txt");
  Expect(state.Find(doc)->edited);
}

void TestARefusedReadShowsItsAlert() {
  DocumentState state;
  const DocId doc = OpenTracked(state, kNotes, 10);
  ExpectKinds(LocatedAt(state, doc, kNotes), {Kind::kReload});

  const Effects refused = state.Reloaded(doc, Refusal::kTooBig);

  ExpectKinds(refused, {Kind::kRetitle, Kind::kShowAlert});
  if (refused.size() != 2) {
    return;
  }
  Expect(refused[1].alert == AlertKind::kTooBig);
}

void TestAChangedBetweenThePressAndTheReadIsDropped() {
  DocumentState state;
  const DocId doc = OpenTracked(state, kNotes, 10);
  ReloadPressed(state, doc);

  Expect(state.Changed(doc).empty());
  ExpectKinds(state.Settled(doc, true), {Kind::kLocate});
  Expect(state.Changed(doc).empty());
  ExpectKinds(state.Located(doc, {.path = kNotes}), {Kind::kReload});

  ExpectKinds(state.Reloaded(doc, FileId{.device = 1, .inode = 11}),
              {Kind::kFollow});
  Expect(state.Alerts().empty());
}

void TestAChangedWhileTheFileIsReadWaitsForTheReadsEnd() {
  DocumentState state;
  const DocId doc = OpenTracked(state, kNotes, 10);
  ExpectKinds(LocatedAt(state, doc, kNotes), {Kind::kReload});

  Expect(state.Changed(doc).empty());
  Expect(state.Changed(doc).empty());

  const Effects done = state.Reloaded(doc, FileId{.device = 1, .inode = 11});

  ExpectKinds(done, {Kind::kFollow, Kind::kShowAlert});
  if (done.size() != 2) {
    return;
  }
  Expect(done[1].alert == AlertKind::kChanged);
}

// Covers: file-tracking R33
void TestARefusalBeforeTheWindowHeldItsContentClosesTheWindow() {
  DocumentState state;
  const DocId doc = OpenTracked(state, kNotes, 10);

  const Effects refused = state.Refused(doc, false);

  ExpectKinds(refused,
              {Kind::kUnwatch, Kind::kCloseDocument, Kind::kShowAlert});
  if (refused.size() != 3) {
    return;
  }
  Expect(refused[2].alert == AlertKind::kNoMemory);
  Expect(refused[2].name == "notes.txt");
  Expect(state.Find(doc) == nullptr);
}

void TestARefusalAfterTheWindowHeldItsContentKeepsTheWindow() {
  DocumentState state;
  const DocId doc = OpenTracked(state, kNotes, 10);
  state.Accepted(doc);

  const Effects refused = state.Refused(doc, false);

  ExpectKinds(refused, {Kind::kShowAlert});
  if (refused.empty()) {
    return;
  }
  Expect(refused.front().alert == AlertKind::kNoMemory);
  Expect(state.Find(doc) != nullptr);
  Expect(!state.Find(doc)->edited);
}

void TestARefusalOfAReloadLeavesTheDocumentEdited() {
  DocumentState state;
  const DocId doc = OpenTracked(state, kNotes, 10);
  state.Accepted(doc);

  const Effects refused = state.Refused(doc, true);

  ExpectKinds(refused, {Kind::kRetitle, Kind::kShowAlert});
  if (refused.empty()) {
    return;
  }
  Expect(refused.front().name == "notes.txt — Edited");
  Expect(state.Find(doc)->edited);
}

void TestARefusalOfAReloadOfAnEditedDocumentChangesNoTitle() {
  DocumentState state;
  const DocId doc = OpenTracked(state, kNotes, 10);
  state.Accepted(doc);
  Expect(!state.Edited(doc, true).empty());

  ExpectKinds(state.Refused(doc, true), {Kind::kShowAlert});
}

void TestARefusalOrAcceptanceOfADocumentThatIsNotOpenIsIgnored() {
  DocumentState state;

  state.Accepted(7);

  Expect(state.Refused(7, true).empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestARefusalOrAcceptanceOfADocumentThatIsNotOpenIsIgnored();
  TestARefusalOfAReloadOfAnEditedDocumentChangesNoTitle();
  TestARefusalOfAReloadLeavesTheDocumentEdited();
  TestARefusalAfterTheWindowHeldItsContentKeepsTheWindow();
  TestARefusalBeforeTheWindowHeldItsContentClosesTheWindow();
  TestAChangedWhileTheFileIsReadWaitsForTheReadsEnd();
  TestAChangedBetweenThePressAndTheReadIsDropped();
  TestARefusedReadShowsItsAlert();
  TestAFailedReadShowsTheAlertAnOpenShowsAndLeavesTheDocumentEdited();
  TestAReloadOfAnUneditedDocumentChangesNoTitle();
  TestAReloadedDocumentIsTheFilesAndFollowsIt();
  TestAReloadWhoseEditWontSettleIsKeepAsIs();
  TestAReloadOfAFileWithNoNameLeftReadsNothing();
  TestAReloadReadsTheFileWhereItHasMoved();
  TestTheSettledReloadAsksWhereTheFileIsThenReadsIt();
  TestReloadClosesTheAlertAndSettlesTheEditFirst();
  return check_status();
}
