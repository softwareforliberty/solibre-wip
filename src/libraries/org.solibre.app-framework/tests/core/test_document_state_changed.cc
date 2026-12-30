// Covers: file-tracking R14, R15, R16, R17, R18, R33, R35
//
// A file changed by another process: the Changed alert, never a reload
// without its Reload, Keep As-Is, the reload's settle, locate and read, the
// alert waiting behind the document's other dialogs, and a refusal of what the
// window was given.
#include "core/document_state.h"

// jscpd:ignore-start
#include <expected>
#include <optional>
#include <string>

#include <solibre/app-framework/document_files.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/state_fixtures.h"
// jscpd:ignore-end

// The ids and inodes are the tests' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test names the symbols it uses)
using solibre::appframework::FileId;
using solibre::appframework::detail::AlertButton;
using solibre::appframework::detail::AlertKind;
using solibre::appframework::detail::DialogId;
using solibre::appframework::detail::DocId;
using solibre::appframework::detail::DocumentState;
using solibre::appframework::detail::Effects;
using solibre::appframework::detail::kChangedEdited;
using solibre::testing::Expect;

using solibre::appframework::detail::testing::ExpectKinds;
using solibre::appframework::detail::testing::Kind;
using solibre::appframework::detail::testing::OpenTracked;
using solibre::appframework::detail::testing::OpenWith;
using solibre::appframework::detail::testing::ShownChanged;
using solibre::appframework::detail::testing::Through;
// jscpd:ignore-end

const std::string kNotes = "/users/user/documents/notes.txt";

// Opens `kNotes` and has the watch made.
DocId Tracked(DocumentState &state) { return OpenTracked(state, kNotes, 10); }

void TestAChangedFileShowsTheChangedAlertAndNothingReloads() {
  DocumentState state;
  const DocId doc = Tracked(state);

  const Effects shown = state.Changed(doc);

  ExpectKinds(shown, {Kind::kShowAlert});
  if (shown.empty()) {
    return;
  }
  Expect(shown.front().alert == AlertKind::kChanged);
  Expect(state.DialogOf(doc) == std::optional(shown.front().dialog));
  Expect(shown.front().name == "notes.txt");
  Expect(shown.front().changed_flags == 0);
  Expect(!state.Find(doc)->edited);
}

void TestTheAlertOfAnEditedDocumentSaysSo() {
  DocumentState state;
  const DocId doc = Tracked(state);
  Expect(!state.Edited(doc, true).empty());

  const Effects shown = state.Changed(doc);

  ExpectKinds(shown, {Kind::kShowAlert});
  if (shown.empty()) {
    return;
  }
  Expect(shown.front().changed_flags == kChangedEdited);
}

void TestAChangedOfADocumentWithNoWatchOrNoneIsIgnored() {
  DocumentState state;
  const DocId doc =
      OpenWith(state, kNotes, FileId{.device = 1, .inode = 10}).front().doc;

  Expect(state.Changed(doc).empty());
  Expect(state.Changed(99).empty());
}

void TestAChangedWhileTheAlertShowsAddsNone() {
  DocumentState state;
  const DocId doc = Tracked(state);
  Expect(!state.Changed(doc).empty());

  Expect(state.Changed(doc).empty());
  Expect(state.Alerts().size() == 1);
}

void TestKeepAsIsClosesTheAlertAndLeavesTheDocumentEdited() {
  DocumentState state;
  const DocId doc = Tracked(state);
  const DialogId alert = ShownChanged(state, doc);

  const Effects kept = state.Pressed(alert, AlertButton::kKeepAsIs);

  ExpectKinds(kept, {Kind::kCloseDialog, Kind::kRetitle});
  if (kept.size() != 2) {
    return;
  }
  Expect(kept[1].name == "notes.txt — Edited");
  Expect(state.Find(doc)->edited);
  Expect(state.Alerts().empty());
}

void TestKeepAsIsOfAnEditedDocumentChangesNoTitle() {
  DocumentState state;
  const DocId doc = Tracked(state);
  Expect(!state.Edited(doc, true).empty());
  const DialogId alert = ShownChanged(state, doc);

  ExpectKinds(state.Pressed(alert, AlertButton::kKeepAsIs),
              {Kind::kCloseDialog});
  Expect(state.Find(doc)->edited);
}

void TestEscapingTheAlertIsKeepAsIs() {
  DocumentState state;
  const DocId doc = Tracked(state);
  const DialogId alert = ShownChanged(state, doc);

  ExpectKinds(state.Escaped(alert), {Kind::kCloseDialog, Kind::kRetitle});
  Expect(state.Find(doc)->edited);
}

void TestTheNextSaveAfterKeepAsIsWritesOverTheFileWithoutAsking() {
  DocumentState state;
  const DocId doc = Tracked(state);
  Expect(
      !state.Pressed(ShownChanged(state, doc), AlertButton::kKeepAsIs).empty());

  ExpectKinds(Through(state, state.Save(doc)), {Kind::kLocate});
  const Effects written = state.Located(doc, {.path = kNotes});

  Expect(!written.empty() && written.front().kind == Kind::kWrite &&
         written.front().replace);
}

void TestSaveSaveAsAndCloseRaiseTheAlert() {
  DocumentState state;
  const DocId doc = Tracked(state);
  const DialogId alert = ShownChanged(state, doc);

  for (const Effects &effects :
       {state.Save(doc), state.SaveAs(doc), state.Close(doc)}) {
    ExpectKinds(effects, {Kind::kRaiseDialog});
    if (effects.empty()) {
      return;
    }
    Expect(effects.front().dialog == alert);
  }
}

void TestAQuitClosesTheAlertAsKeepAsIsThenAsksToSave() {
  DocumentState state;
  const DocId doc = Tracked(state);
  const DialogId alert = ShownChanged(state, doc);

  const Effects quit = Through(state, state.Quit());

  ExpectKinds(quit, {Kind::kCloseDialog, Kind::kRetitle, Kind::kShowAlert});
  if (quit.size() != 3) {
    return;
  }
  Expect(quit[0].dialog == alert);
  Expect(quit[2].alert == AlertKind::kSaveChanges);
  Expect(state.Find(doc)->edited);
}

// Covers: file-tracking R35
//
// Makes `doc` edited, which asks Save changes on a close.
DialogId SaveChangesOf(DocumentState &state, DocId doc) {
  Expect(!state.Edited(doc, true).empty());
  const Effects asked = Through(state, state.Close(doc));
  ExpectKinds(asked, {Kind::kShowAlert});
  return asked.empty() ? 0 : asked.front().dialog;
}

void TestAChangedWhileSaveChangesShowsWaitsAndShowsOnceHoweverManyCame() {
  DocumentState state;
  const DocId doc = Tracked(state);
  const DialogId asking = SaveChangesOf(state, doc);

  Expect(state.Changed(doc).empty());
  Expect(state.Changed(doc).empty());
  const Effects cancelled = state.Pressed(asking, AlertButton::kCancel);

  ExpectKinds(cancelled, {Kind::kCloseDialog, Kind::kShowAlert});
  if (cancelled.size() != 2) {
    return;
  }
  Expect(cancelled[1].alert == AlertKind::kChanged);
  Expect(cancelled[1].changed_flags == kChangedEdited);
  Expect(state.Alerts().size() == 1);
}

// The Save window `doc`'s Save As showed, its file at `kNotes`.
DialogId ShownSaveWindow(DocumentState &state, DocId doc) {
  ExpectKinds(Through(state, state.SaveAs(doc)), {Kind::kLocate});
  const Effects window = state.Located(doc, {.path = kNotes});
  ExpectKinds(window, {Kind::kShowSave});
  return window.empty() ? 0 : window.front().dialog;
}

// `doc`, edited, whose Save began writing its file at `kNotes`.
void WriteStarted(DocumentState &state, DocId doc) {
  Expect(!state.Edited(doc, true).empty());
  ExpectKinds(Through(state, state.Save(doc)), {Kind::kLocate});
  ExpectKinds(state.Located(doc, {.path = kNotes}), {Kind::kWrite});
}

void TestAChangedWhileTheSaveWindowShowsWaitsForItsClose() {
  DocumentState state;
  const DocId doc = Tracked(state);
  const DialogId window = ShownSaveWindow(state, doc);

  Expect(state.Changed(doc).empty());
  const Effects escaped = state.Escaped(window);

  ExpectKinds(escaped, {Kind::kCloseDialog, Kind::kShowAlert});
}

void TestAChangedWaitsBehindAFailureAlertOfTheDocument() {
  DocumentState state;
  const DocId doc = Tracked(state);
  WriteStarted(state, doc);
  const Effects failed = state.Written(doc, std::unexpected(28));
  ExpectKinds(failed, {Kind::kShowAlert});
  if (failed.empty()) {
    return;
  }

  Expect(state.Changed(doc).empty());
  const Effects closed = state.Pressed(failed.front().dialog, AlertButton::kOk);

  ExpectKinds(closed, {Kind::kCloseDialog, Kind::kShowAlert});
}

void TestAChangedKeepsWaitingWhileAnotherDialogFollows() {
  DocumentState state;
  const DocId doc = Tracked(state);
  const DialogId window = ShownSaveWindow(state, doc);
  const Effects taken = state.SaveChosen(window, "/users/user", "a.txt", true);
  ExpectKinds(taken, {Kind::kCloseDialog, Kind::kShowAlert});
  if (taken.size() != 2) {
    return;
  }
  Expect(state.Changed(doc).empty());

  const Effects cancelled =
      state.Pressed(taken[1].dialog, AlertButton::kCancel);

  // The Save window shows again, so the Changed alert still waits.
  ExpectKinds(cancelled, {Kind::kCloseDialog, Kind::kShowSave});
  if (cancelled.size() != 2) {
    return;
  }
  ExpectKinds(state.Escaped(cancelled[1].dialog),
              {Kind::kCloseDialog, Kind::kShowAlert});
}

void TestASaveThatSucceedsMeanwhileDropsTheWaitingAlert() {
  DocumentState state;
  const DocId doc = Tracked(state);
  const DialogId window = ShownSaveWindow(state, doc);
  Expect(state.Changed(doc).empty());
  ExpectKinds(state.SaveChosen(window, "/users/user", "a.txt", false),
              {Kind::kCloseDialog, Kind::kWrite});

  const Effects written = state.Written(doc, FileId{.device = 1, .inode = 20});

  Expect(state.Alerts().empty());
  for (const auto &effect : written) {
    Expect(effect.kind != Kind::kShowAlert);
  }
  Expect(!state.Find(doc)->pending_changed);
}

void TestAChangedWhileASaveIsInProgressIsDropped() {
  DocumentState state;
  const DocId doc = Tracked(state);
  WriteStarted(state, doc);

  Expect(state.Changed(doc).empty());
  const Effects written = state.Written(doc, FileId{.device = 1, .inode = 20});

  for (const auto &effect : written) {
    Expect(effect.kind != Kind::kShowAlert);
  }
  Expect(state.Alerts().empty());
}

void TestAChangedWhileTheEditSettlesForACloseShowsWhenTheSettleFails() {
  DocumentState state;
  const DocId doc = Tracked(state);
  const Effects closing = state.Close(doc);
  ExpectKinds(closing, {Kind::kSettle});

  Expect(state.Changed(doc).empty());
  const Effects failed = state.Settled(doc, false);

  ExpectKinds(failed, {Kind::kShowAlert});
}

void TestDeletedClosesTheAlertAsKeepAsIsAndActsAsADeletion() {
  DocumentState state;
  const DocId doc = Tracked(state);
  const DialogId alert = ShownChanged(state, doc);

  const Effects gone = state.Deleted(doc);

  ExpectKinds(gone, {Kind::kCloseDialog, Kind::kUnwatch, Kind::kRetitle,
                     Kind::kRecentDrop});
  if (gone.empty()) {
    return;
  }
  Expect(gone.front().dialog == alert);
  Expect(state.Alerts().empty());
  Expect(state.Find(doc)->deleted);
}

void TestDeletedDropsTheWaitingAlert() {
  DocumentState state;
  const DocId doc = Tracked(state);
  const DialogId asking = SaveChangesOf(state, doc);
  Expect(state.Changed(doc).empty());
  Expect(!state.Deleted(doc).empty());

  ExpectKinds(state.Pressed(asking, AlertButton::kCancel),
              {Kind::kCloseDialog});
  Expect(state.Alerts().empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAChangedWhileTheEditSettlesForACloseShowsWhenTheSettleFails();
  TestDeletedDropsTheWaitingAlert();
  TestDeletedClosesTheAlertAsKeepAsIsAndActsAsADeletion();
  TestAChangedWhileASaveIsInProgressIsDropped();
  TestASaveThatSucceedsMeanwhileDropsTheWaitingAlert();
  TestAChangedKeepsWaitingWhileAnotherDialogFollows();
  TestAChangedWaitsBehindAFailureAlertOfTheDocument();
  TestAChangedWhileTheSaveWindowShowsWaitsForItsClose();
  TestAChangedWhileSaveChangesShowsWaitsAndShowsOnceHoweverManyCame();
  TestAQuitClosesTheAlertAsKeepAsIsThenAsksToSave();
  TestSaveSaveAsAndCloseRaiseTheAlert();
  TestTheNextSaveAfterKeepAsIsWritesOverTheFileWithoutAsking();
  TestEscapingTheAlertIsKeepAsIs();
  TestKeepAsIsOfAnEditedDocumentChangesNoTitle();
  TestKeepAsIsClosesTheAlertAndLeavesTheDocumentEdited();
  TestAChangedWhileTheAlertShowsAddsNone();
  TestAChangedOfADocumentWithNoWatchOrNoneIsIgnored();
  TestTheAlertOfAnEditedDocumentSaysSo();
  TestAChangedFileShowsTheChangedAlertAndNothingReloads();
  return check_status();
}
