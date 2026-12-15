// Covers: spreadsheet R27, R52
//
// Commit first: Save, Save As, Close and a quit's walk each wait on the
// document's settle, going on when it is true and dropped when it is false;
// during a wait a Save, Save As or Close of the document is ignored, and a
// Quit is held until the wait ends either way.
#include "core/document_state.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "state_fixtures.h"

// The ids and numbers are the tests' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::DocId;
using solibre::toolkit::detail::DocumentState;
using solibre::toolkit::detail::Effects;
using solibre::toolkit::detail::testing::ExpectKinds;
using solibre::toolkit::detail::testing::Kind;
using solibre::toolkit::detail::testing::OpenFile;
// jscpd:ignore-end

const std::string kNotes = "/users/user/notes.txt";

void TestSaveWaitsOnTheSettleThenWrites() {
  DocumentState state;
  const DocId doc = OpenFile(state, kNotes, 10);

  const Effects asked = state.Save(doc);

  ExpectKinds(asked, {Kind::kSettle});
  Expect(asked.front().doc == doc);
  const Effects settled = state.Settled(doc, true);
  ExpectKinds(settled, {Kind::kWrite});
  Expect(settled.front().path == kNotes);
}

void TestASettleThatFailsDropsTheSave() {
  DocumentState state;
  const DocId doc = OpenFile(state, kNotes, 10);
  ExpectKinds(state.Save(doc), {Kind::kSettle});

  ExpectKinds(state.Settled(doc, false), {});

  ExpectKinds(state.Save(doc), {Kind::kSettle});
}

void TestSaveAsWaitsOnTheSettleThenShowsTheSaveWindow() {
  DocumentState state;
  const DocId doc = OpenFile(state, kNotes, 10);

  ExpectKinds(state.SaveAs(doc), {Kind::kSettle});

  ExpectKinds(state.Settled(doc, true), {Kind::kShowSave});
}

void TestCloseOfAnUneditedDocumentWaitsOnTheSettleThenCloses() {
  DocumentState state;
  const DocId doc = OpenFile(state, kNotes, 10);

  ExpectKinds(state.Close(doc), {Kind::kSettle});

  ExpectKinds(state.Settled(doc, true), {Kind::kCloseDocument});
  Expect(state.Find(doc) == nullptr);
}

void TestAnEditMadeByTheSettleShowsSaveChangesOnClose() {
  DocumentState state;
  const DocId doc = OpenFile(state, kNotes, 10);
  ExpectKinds(state.Close(doc), {Kind::kSettle});
  ExpectKinds(state.Edited(doc, true), {Kind::kRetitle});

  ExpectKinds(state.Settled(doc, true), {Kind::kShowAlert});
}

void TestACloseThatFailsToSettleKeepsTheDocument() {
  DocumentState state;
  const DocId doc = OpenFile(state, kNotes, 10);
  ExpectKinds(state.Close(doc), {Kind::kSettle});

  ExpectKinds(state.Settled(doc, false), {});

  Expect(state.Find(doc) != nullptr);
}

void TestDuringAWaitSaveSaveAsAndCloseOfItAreIgnored() {
  DocumentState state;
  const DocId doc = OpenFile(state, kNotes, 10);
  ExpectKinds(state.Save(doc), {Kind::kSettle});

  ExpectKinds(state.Save(doc), {});
  ExpectKinds(state.SaveAs(doc), {});
  ExpectKinds(state.Close(doc), {});

  ExpectKinds(state.Settled(doc, true), {Kind::kWrite});
}

void TestAnotherDocumentIsNotHeldByAWait() {
  DocumentState state;
  const DocId first = OpenFile(state, kNotes, 10);
  const DocId second = OpenFile(state, "/users/user/b.txt", 11);
  ExpectKinds(state.Save(first), {Kind::kSettle});

  ExpectKinds(state.Save(second), {Kind::kSettle});
}

void TestASettleWithNoWaitIsIgnored() {
  DocumentState state;
  const DocId doc = OpenFile(state, kNotes, 10);

  ExpectKinds(state.Settled(doc, true), {});
  ExpectKinds(state.Settled(doc + 7, true), {});
}

void TestAQuitSettlesEachDocumentThenWalks() {
  DocumentState state;
  const DocId first = OpenFile(state, kNotes, 10);
  const DocId second = OpenFile(state, "/users/user/b.txt", 11);

  const Effects asked = state.Quit();

  ExpectKinds(asked, {Kind::kSettle, Kind::kSettle});
  Expect(asked[0].doc == first && asked[1].doc == second);
  ExpectKinds(state.Settled(first, true), {});
  ExpectKinds(state.Settled(second, true), {Kind::kQuit});
}

void TestAQuitWithNoDocumentQuitsAtOnce() {
  DocumentState state;

  ExpectKinds(state.Quit(), {Kind::kQuit});
}

void TestAQuitWhoseSettleFailsIsDropped() {
  DocumentState state;
  const DocId first = OpenFile(state, kNotes, 10);
  const DocId second = OpenFile(state, "/users/user/b.txt", 11);
  ExpectKinds(state.Quit(), {Kind::kSettle, Kind::kSettle});

  ExpectKinds(state.Settled(first, false), {});
  ExpectKinds(state.Settled(second, true), {});

  // The quit is over: asking again settles again.
  ExpectKinds(state.Quit(), {Kind::kSettle, Kind::kSettle});
}

void TestAQuitDuringAWaitIsHeldUntilItEndsEitherWay() {
  for (const bool done : {true, false}) {
    DocumentState state;
    const DocId doc = OpenFile(state, kNotes, 10);
    ExpectKinds(state.Save(doc), {Kind::kSettle});

    ExpectKinds(state.Quit(), {});

    const Effects ended = state.Settled(doc, done);
    if (done) {
      ExpectKinds(ended, {Kind::kWrite, Kind::kSettle});
    } else {
      ExpectKinds(ended, {Kind::kSettle});
    }
  }
}

void TestAHeldQuitGoesOnWhenTheWaitedDocumentIsGone() {
  DocumentState state;
  const DocId doc = OpenFile(state, kNotes, 10);
  ExpectKinds(state.Close(doc), {Kind::kSettle});
  ExpectKinds(state.Quit(), {});

  ExpectKinds(state.Gone(doc), {Kind::kQuit});
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestSaveWaitsOnTheSettleThenWrites();
  TestASettleThatFailsDropsTheSave();
  TestSaveAsWaitsOnTheSettleThenShowsTheSaveWindow();
  TestCloseOfAnUneditedDocumentWaitsOnTheSettleThenCloses();
  TestAnEditMadeByTheSettleShowsSaveChangesOnClose();
  TestACloseThatFailsToSettleKeepsTheDocument();
  TestDuringAWaitSaveSaveAsAndCloseOfItAreIgnored();
  TestAnotherDocumentIsNotHeldByAWait();
  TestASettleWithNoWaitIsIgnored();
  TestAQuitSettlesEachDocumentThenWalks();
  TestAQuitWithNoDocumentQuitsAtOnce();
  TestAQuitWhoseSettleFailsIsDropped();
  TestAQuitDuringAWaitIsHeldUntilItEndsEitherWay();
  TestAHeldQuitGoesOnWhenTheWaitedDocumentIsGone();
  return check_status();
}
