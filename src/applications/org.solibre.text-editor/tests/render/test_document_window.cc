// Covers: text-editor R20, R22, Document window, Reference cases
//
// A document window over the whole scene worker: its size and title, the text
// set in its first transaction, the text area focused when it is shown, the
// edits its owner is told of, the close button leaving the window to its owner,
// and the edited window matching its reference.
#include "document_window.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "window_rig.h"

// The numbers are ids, sizes and keysyms.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
using solibre::display::testing::MatchesReference;
using solibre::testing::Expect;
using solibre::texteditor::DocumentWindow;
using solibre::texteditor::testing::ExpectCloseTellsTheOwnerOnceAfterward;
using solibre::texteditor::testing::FillTheDisplayWithWindows;
using solibre::texteditor::testing::GiveFocus;
using solibre::texteditor::testing::kWindow;
using solibre::texteditor::testing::PressCloseButton;
using solibre::texteditor::testing::SettleAndKeepFrames;
using solibre::texteditor::testing::TextEditorStage;
using solibre::texteditor::testing::TheCreatedWindow;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::Sent;
// jscpd:ignore-end

constexpr std::uint32_t kBackspace = 0xff08;

// A document window over a worker, and what it told its owner.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
  Rig() : JoinedRig(TextEditorStage()) {
    DocumentWindow::Handlers handlers;
    handlers.on_close_asked = [this] { ++close_asked; };
    handlers.on_focused = [this] { ++focused; };
    handlers.on_edited = [this](bool edited) { edits.push_back(edited); };
    handlers.on_refused = [this] { ++refused; };
    handlers.on_closed = [this] { ++closed; };
    window = std::make_unique<DocumentWindow>(joined.application,
                                              std::move(handlers));
    SettleAndKeepFrames(*this);
  }

  std::unique_ptr<DocumentWindow> window;
  int close_asked = 0;
  int focused = 0;
  int refused = 0;
  int closed = 0;
  std::vector<bool> edits;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// Opens the window on `text`, which the worker's fake maps for the set, as the
// memory the toolkit sealed would be.
DocumentWindow::Opened OpenWith(Rig &rig, const std::string &title,
                                const std::string &text) {
  rig.Worker().Output().SayAreaText(text);
  return rig.window->Open(title, text);
}

void Type(Rig &rig, std::uint32_t keysym, const std::string &text) {
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Key{kWindow, keysym, text, true})
             .has_value());
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Key{kWindow, keysym, text, false})
             .has_value());
}

// The place in the messages sent of the first one of a kind, or the count when
// there is none.
template <typename Message>
std::size_t FirstOf(const Rig &rig) {
  const auto &sent = rig.Loop().Sent();
  for (std::size_t at = 0; at < sent.size(); ++at) {
    if (std::holds_alternative<Message>(sent[at])) {
      return at;
    }
  }
  return sent.size();
}

// Opens the window on `one`, focuses it and types an x into it.
void OpenFocusedAndTypeX(Rig &rig) {
  Expect(OpenWith(rig, "t", "one") == DocumentWindow::Opened::kOpened);
  rig.Loop().Then([&rig] { GiveFocus(rig); });
  rig.Loop().Then([&rig] { Type(rig, 0x78, "x"); });
}

// Covers: text-editor R20, Document window: 640 by 480, least 320 by 200,
// resizable, titled as it is told.
void TestTheWindowIsAsTheSpecSaysAndTitled() {
  Rig rig;
  Expect(OpenWith(rig, "notes.txt", "one\ntwo") ==
         DocumentWindow::Opened::kOpened);

  rig.RunWithNothingRejected();

  const auto created = TheCreatedWindow(rig);
  Expect(created.title == "notes.txt");
  Expect(created.width == 640 && created.height == 480);
  Expect(created.min_width == 320 && created.min_height == 200);
  Expect(created.resizable);
}

// Covers: text-editor R22: the text is set in the window's first transaction,
// so its first frame holds it, and the text area has it when the worker
// answers.
void TestTheTextIsSetBeforeTheFirstCommitAndTheAreaHoldsIt() {
  Rig rig;
  Expect(OpenWith(rig, "t", "one\ntwo") == DocumentWindow::Opened::kOpened);

  rig.RunWithNothingRejected();

  Expect(Sent<app::SetAreaTextOut>(rig).size() == 1);
  Expect(FirstOf<app::SetAreaTextOut>(rig) < FirstOf<app::Commit>(rig));
  Expect(rig.window->Text().Size() == 7);
  Expect(rig.edits.empty());
  Expect(rig.refused == 0);
}

// Covers: text-editor R20, Document window: the text area takes the focus when
// the window is shown, so a typed key edits it, and the owner is told.
void TestTheAreaIsFocusedAndAnEditIsToldToTheOwner() {
  Rig rig;
  OpenFocusedAndTypeX(rig);

  rig.RunWithNothingRejected();

  Expect(rig.focused == 1);
  Expect(rig.edits == std::vector<bool>{true});
  Expect(rig.window->Text().Size() == 4);
}

// Covers: text-editor R20, R24: after a save, the saved text is what edits are
// compared with, so editing back to it is not an edit.
void TestEditingBackToTheSavedTextIsNotEdited() {
  Rig rig;
  OpenFocusedAndTypeX(rig);
  rig.Loop().Then([&rig] { rig.window->Saved(rig.window->Text()); });
  rig.Loop().Then([&rig] { Type(rig, 0x79, "y"); });
  rig.Loop().Then([&rig] { Type(rig, kBackspace, ""); });

  rig.RunWithNothingRejected();

  Expect(rig.edits == (std::vector<bool>{true, true, false}));
}

// Covers: text-editor R27: the close button tells the owner and leaves the
// window open until the owner closes it.
void TestTheCloseButtonLeavesTheWindowToItsOwner() {
  Rig rig;
  Expect(OpenWith(rig, "t", "one") == DocumentWindow::Opened::kOpened);
  rig.Loop().Then([&rig] { PressCloseButton(rig); });
  rig.Loop().Then([&rig] {
    Expect(rig.close_asked == 1);
    Expect(rig.closed == 0);
    Expect(Sent<app::DestroyWindow>(rig).empty());
  });

  rig.RunWithNothingRejected();
}

// Covers: text-editor R27: closing the window destroys it, and its owner is
// told once, in the turn after.
void TestClosingTheWindowTellsTheOwnerOnceAfterward() {
  Rig rig;
  Expect(OpenWith(rig, "t", "one") == DocumentWindow::Opened::kOpened);
  ExpectCloseTellsTheOwnerOnceAfterward(rig, [&rig] { rig.window->Close(); });
}

// Covers: text-editor R20: the title follows what the owner says.
void TestTheTitleFollowsTheOwner() {
  Rig rig;
  Expect(OpenWith(rig, "t", "one") == DocumentWindow::Opened::kOpened);
  rig.Loop().Then([&rig] {
    rig.window->SetTitle("t \xE2\x80\x94 Edited");
    // A turn that sends the change.
    rig.joined.application.Post([] {});
  });

  rig.RunWithNothingRejected();

  const auto titles = Sent<app::SetTitle>(rig);
  Expect(titles.size() == 1);
  Expect(!titles.empty() && titles[0].title == "t \xE2\x80\x94 Edited");
}

// Covers: text-editor R20: an open window is raised when its owner says, and a
// window that was never opened has nothing to raise.
void TestAnOpenWindowIsRaisedAndOneNeverOpenedIsNot() {
  Rig rig;
  rig.window->Raise();
  rig.Loop().Then([&rig] { Expect(Sent<app::RaiseWindow>(rig).empty()); });
  Expect(OpenWith(rig, "t", "one") == DocumentWindow::Opened::kOpened);
  rig.Loop().Then([&rig] { rig.window->Raise(); });
  // A turn that sends the request.
  rig.Loop().Then([&rig] { rig.joined.application.Post([] {}); });

  rig.RunWithNothingRejected();

  Expect(Sent<app::RaiseWindow>(rig).size() == 1);
}

// Covers: text-editor R22: a display that refuses the window leaves nothing.
void TestADisplayThatRefusesTheWindowLeavesNothing() {
  Rig rig;
  FillTheDisplayWithWindows(rig);

  Expect(OpenWith(rig, "t", "one") == DocumentWindow::Opened::kNoWindow);
}

// Covers: text-editor R22, R23: bytes that aren't text open no window.
void TestATextThatIsNotTextLeavesNoWindow() {
  Rig rig;

  Expect(OpenWith(rig, "t", std::string("a\0b", 3)) ==
         DocumentWindow::Opened::kNotText);

  rig.RunWithNothingRejected();
  Expect(Sent<app::CreateWindow>(rig).size() ==
         Sent<app::DestroyWindow>(rig).size());
}

// Covers: text-editor R30, Reference cases (`document window`): an edited
// window of two lines.
void TestAnEditedDocumentWindowMatchesItsReference() {
  Rig rig;
  Expect(OpenWith(rig, "notes.txt \xE2\x80\x94 Edited",
                  "Hello\nsecond line\n") == DocumentWindow::Opened::kOpened);
  rig.Loop().Then([&rig] { GiveFocus(rig); });
  rig.Loop().Then([&rig] { Type(rig, 0x21, "!"); });

  rig.RunWithNothingRejected();

  Expect(MatchesReference("document-window", rig.Worker().Frame(kWindow)));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheWindowIsAsTheSpecSaysAndTitled();
  TestTheTextIsSetBeforeTheFirstCommitAndTheAreaHoldsIt();
  TestTheAreaIsFocusedAndAnEditIsToldToTheOwner();
  TestEditingBackToTheSavedTextIsNotEdited();
  TestTheCloseButtonLeavesTheWindowToItsOwner();
  TestClosingTheWindowTellsTheOwnerOnceAfterward();
  TestTheTitleFollowsTheOwner();
  TestAnOpenWindowIsRaisedAndOneNeverOpenedIsNot();
  TestADisplayThatRefusesTheWindowLeavesNothing();
  TestATextThatIsNotTextLeavesNoWindow();
  TestAnEditedDocumentWindowMatchesItsReference();
  return check_status();
}
