// Covers: text-editor R19, R20, R22, R23, R24, R25, R28; toolkit-parts R56, R60
//
// Text Editor's documents over the whole worker and the toolkit's document
// layer, with fake files: a text file opened, edited, saved with its own line
// ending, undone and redone, and a file that is not text.
// jscpd:ignore-start (each test names the symbols it uses)
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <solibre/app-framework/document.h>
#include <solibre/app-framework/document_files.h>
#include <solibre/app-framework/file_chooser.h>
#include <solibre/memory/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.app-framework/tests/support/fake_document_files.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "app_rig.h"
#include "text_document.h"
#include "text_rig.h"
#include "view_menu.h"
// jscpd:ignore-end

// The numbers are window ids.
// The names of the toolkit's test helpers come with them, as tests name no
// protocol header.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::testing::Image;
using solibre::display::testing::MatchesReference;
using solibre::testing::Expect;
using solibre::texteditor::testing::kNotes;
using solibre::texteditor::testing::TextRig;
using solibre::toolkit::testing::AskToOpen;
using solibre::toolkit::testing::FocusWindow;
using solibre::toolkit::testing::PickMenuItem;
using solibre::toolkit::testing::PressCloseButton;
using solibre::toolkit::testing::PressKey;
using solibre::toolkit::testing::TextsShownIn;
using solibre::toolkit::testing::TitleOf;
using solibre::toolkit::testing::TypeInto;
using solibre::toolkit::testing::WindowTitles;

const std::string kEdited = " \xE2\x80\x94 Edited";

// jscpd:ignore-start (each case is a short script of the app's turns)
// Opens the notes file, whose bytes are `bytes` and whose text, as the worker
// maps it, is `text`, in a second window, as the system asks, once the app
// runs.
void OpenNotes(TextRig &rig, const std::string &bytes,
               const std::string &text) {
  rig.files.Put(kNotes, bytes);
  rig.Loop().Then([&rig, text] {
    rig.Worker().Output().SayAreaText(text);
    AskToOpen(rig, kNotes);
  });
}

// Covers: text-editor R20, R22: a text file opened shows in a window titled
// by its file, and typing into it makes the title Edited.
void TestAnOpenedFileShowsInATitledWindowAndTypingEditsIt() {
  TextRig rig;
  OpenNotes(rig, "one\ntwo\n", "one\ntwo\n");
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 2) == "notes.txt");
    TypeInto(rig, 2, "x");
  });
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 2) == "notes.txt" + kEdited); });

  rig.GoCleanly();
}

// Covers: text-editor R23, R24: saving writes the text with the file's own
// line ending, and the title is no longer Edited.
void TestSavingKeepsTheFilesLineEnding() {
  TextRig rig;
  OpenNotes(rig, "one\r\ntwo\r\n", "one\ntwo\n");
  rig.Loop().Then([&rig] { TypeInto(rig, 2, "x"); });
  rig.Loop().Then([&rig] { PickMenuItem(rig, "Save"); });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    Expect(rig.files.saved_texts[kNotes] == "xone\r\ntwo\r\n");
    Expect(TitleOf(rig, 2) == "notes.txt");
  });

  rig.GoCleanly();
}

// Covers: text-editor R23: a file with a lone CR as its line break is saved
// with it.
void TestALoneCrEndingIsKept() {
  TextRig rig;
  OpenNotes(rig, "one\rtwo", "one\ntwo");
  rig.Loop().Then([&rig] { TypeInto(rig, 2, "x"); });
  rig.Loop().Then([&rig] { PickMenuItem(rig, "Save"); });
  rig.Loop().Then([] {});
  rig.Loop().Then(
      [&rig] { Expect(rig.files.saved_texts[kNotes] == "xone\rtwo"); });

  rig.GoCleanly();
}

// Covers: toolkit-parts R56: Undo takes an edit back and the title is no
// longer Edited, Redo makes it Edited again.
void TestUndoTakesAnEditBackAndRedoRepeatsIt() {
  TextRig rig;
  rig.Loop().Then([&rig] { TypeInto(rig, 1, "x"); });
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 1) == "Untitled" + kEdited); });
  rig.Loop().Then([&rig] { PickMenuItem(rig, "Undo"); });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 1) == "Untitled"); });
  rig.Loop().Then([&rig] { PickMenuItem(rig, "Redo"); });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 1) == "Untitled" + kEdited); });

  rig.GoCleanly();
}

// Covers: file-tracking R40 (acceptance), toolkit-parts R56: Super+Z in the
// area undoes its typing as the toolkit's own text input made it, with the
// document's stack, and the title is no longer Edited.
void TestSuperZInTheAreaUndoesItsTyping() {
  TextRig rig;
  rig.Loop().Then([&rig] { TypeInto(rig, 1, "x"); });
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 1) == "Untitled" + kEdited); });
  rig.Loop().Then(
      [&rig] { solibre::toolkit::testing::PressUndoChord(rig, 1); });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 1) == "Untitled"); });

  rig.GoCleanly();
}

// Covers: toolkit-parts R56 (text-editor Definitions, Edited): edited follows
// the clean mark, so typing the saved text again leaves the title Edited.
void TestRetypingTheSavedTextLeavesTheTitleEdited() {
  TextRig rig;
  OpenNotes(rig, "ab", "ab");
  rig.Loop().Then([&rig] { TypeInto(rig, 2, "x"); });
  rig.Loop().Then([&rig] {
    // Backspace takes the typed character away: the text is the saved one.
    solibre::toolkit::testing::PressKey(rig, 2, 0xff08, "");
  });
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 2) == "notes.txt" + kEdited); });

  rig.GoCleanly();
}

// Covers: text-editor R22: a file that isn't UTF-8 text shows its alert,
// titled Text Editor, and no window.
void TestAFileThatIsNotTextShowsItsAlert() {
  TextRig rig;
  OpenNotes(rig,
            std::string("a\xFF"
                        "b"),
            "");
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    Expect(WindowTitles(rig) ==
           (std::vector<std::string>{"Untitled", "Text Editor"}));
  });

  rig.GoCleanly();
}

// The text editor's document controller over the toolkit's fake platform,
// started, and run over the turns given.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Controlled {
  // No Save or Open window is asked for.
  class NoChoosers final : public solibre::appframework::FileChoosers {
   public:
    [[nodiscard]] std::unique_ptr<solibre::appframework::FileChooser> Make(
        solibre::appframework::ChooserAnswers & /*answers*/) override {
      return nullptr;
    }
  };

  Controlled()
      : view(harness.App()),
        controller(
            harness.App(), files, choosers,
            [this] {
              return std::unique_ptr<solibre::appframework::Document>(
                  std::make_unique<solibre::texteditor::TextDocument>(
                      harness.App(), solibre::memory::HeapMemory(), view));
            },
            Options()) {
    Expect(controller.Start().has_value());
  }

  static solibre::appframework::DocumentOptions Options() {
    solibre::appframework::DocumentOptions options;
    options.alert_title = "Text Editor";
    options.untitled_name = "Untitled.txt";
    return options;
  }

  solibre::toolkit::testing::Harness harness;
  solibre::appframework::testing::FakeFiles files;
  NoChoosers choosers;
  solibre::texteditor::ViewMenu view;
  solibre::appframework::DocumentController controller;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// Whether the untitled document's window, once its text area is refused for
// `reason`, said that it could not be opened for want of memory.
bool SaysNoMemoryAfterARefusalFor(
    solibre::display::protocol::app::AreaRefusal reason) {
  namespace app = solibre::display::protocol::app;
  std::uint32_t window = 0;
  std::uint32_t node = 0;
  {
    // The ids of the text area are those of a first run.
    Controlled first;
    Expect(first.harness.Run() == 1);
    const auto areas = solibre::toolkit::testing::SentOf<app::SetTextArea>(
        first.harness.Platform());
    Expect(areas.size() == 1);
    window = areas.front().window;
    node = areas.front().node;
  }
  Controlled controlled;
  Expect(controlled.harness.Run(
             {solibre::toolkit::testing::Messages(app::AreaRefused{
                  .window = window, .node = node, .reason = reason}),
              solibre::toolkit::testing::Messages()}) == 1);
  const auto texts = solibre::toolkit::testing::SentOf<app::SetText>(
      controlled.harness.Platform());
  return std::ranges::any_of(texts, [](const auto &set) {
    return set.text.find("because there isn't enough memory") !=
           std::string::npos;
  });
}

// Covers: toolkit-parts R60: a text the worker had no memory for closes the
// document's window with the no-memory alert.
void TestATextTheWorkerHadNoMemoryForShowsItsAlert() {
  Expect(SaysNoMemoryAfterARefusalFor(
      solibre::display::protocol::app::AreaRefusal::kMemory));
}

// Covers: toolkit-polish R56: the document's text area has its focus ring off,
// as its caret shows the focus.
void TestTheTextAreaHasItsFocusRingOff() {
  namespace app = solibre::display::protocol::app;
  Controlled controlled;
  Expect(controlled.harness.Run() == 1);

  const auto areas = solibre::toolkit::testing::SentOf<app::SetTextArea>(
      controlled.harness.Platform());

  Expect(areas.size() == 1);
  Expect(!areas.front().item.focus_ring);
}

// Covers: toolkit-polish R36: the bar says the caret's place, the lines and
// the selection of the toolkit's copy of the text, once the worker holds it.
void TestTheBarSaysWhereTheCaretIs() {
  namespace app = solibre::display::protocol::app;
  app::AreaSet held;
  {
    // The ids of the text area are those of a first run.
    Controlled first;
    Expect(first.harness.Run() == 1);
    const auto areas = solibre::toolkit::testing::SentOf<app::SetTextArea>(
        first.harness.Platform());
    Expect(areas.size() == 1);
    held.window = areas.front().window;
    held.node = areas.front().node;
  }
  Controlled controlled;

  Expect(controlled.harness.Run({solibre::toolkit::testing::Messages(held)}) ==
         1);

  const auto texts = solibre::toolkit::testing::SentOf<app::SetText>(
      controlled.harness.Platform());
  const auto said = [&texts](const std::string &wanted) {
    return std::ranges::any_of(
        texts, [&wanted](const auto &set) { return set.text == wanted; });
  };
  Expect(said("Ln 1, Col 1"));
  Expect(said("1 line"));
  Expect(said(""));
}

// The number of boxes of `window` the app hid, in all it sent.
std::size_t BoxesHiddenIn(TextRig &rig, std::uint32_t window) {
  namespace app = solibre::display::protocol::app;
  const auto boxes = solibre::toolkit::testing::Sent<app::SetBox>(rig);
  return static_cast<std::size_t>(
      std::ranges::count_if(boxes, [window](const auto &box) {
        return box.window == window && box.hidden;
      }));
}

// Whether the status bar of `window`, the 22-high box above its
// `UTF-8 · LF` text, was last sent hidden; nothing when it has no such bar.
std::optional<bool> StatusBarHiddenIn(TextRig &rig, std::uint32_t window) {
  namespace app = solibre::display::protocol::app;
  constexpr int kBarHeight = 22;
  constexpr int kDepth = 8;
  std::uint32_t above = solibre::toolkit::testing::TextNode(
      rig.Loop(), "UTF-8 \xC2\xB7 LF", window);
  const auto boxes = solibre::toolkit::testing::Sent<app::SetBox>(rig);
  for (int step = 0; step < kDepth && above != 0; ++step) {
    std::optional<bool> hidden;
    bool is_bar = false;
    for (const auto &box : boxes) {
      if (box.window == window && box.node == above) {
        is_bar = box.item.height == kBarHeight;
        hidden = box.hidden;
      }
    }
    if (is_bar) {
      return hidden;
    }
    above = solibre::toolkit::testing::ParentOf(rig.Loop(), above, window);
  }
  return std::nullopt;
}

// Covers: toolkit-polish R43: `Status Bar` of the View menu hides the bar of
// the document that is open, and of no document that has closed.
void TestTheViewMenuHidesTheBarOfTheOpenDocumentOnly() {
  TextRig rig;
  OpenNotes(rig, "a\n", "a\n");
  rig.Loop().Then([&rig] { PressCloseButton(rig, 1); });
  rig.Loop().Then([&rig] {
    Expect(StatusBarHiddenIn(rig, 2) == std::optional<bool>(false));
    PickMenuItem(rig, "Status Bar");
  });
  rig.Loop().Then([&rig] {
    Expect(StatusBarHiddenIn(rig, 2) == std::optional<bool>(true));
    Expect(BoxesHiddenIn(rig, 1) == 0);
  });

  rig.GoCleanly();
}

// The two images of one height, `left` then `right`, as one.
Image SideBySide(const Image &left, const Image &right) {
  Image both(left.width + right.width, left.height, 0);
  const auto at = [&both](int x, int y) {
    return (static_cast<std::size_t>(y) *
            static_cast<std::size_t>(both.width)) +
           static_cast<std::size_t>(x);
  };
  for (int y = 0; y < left.height; ++y) {
    for (int x = 0; x < left.width; ++x) {
      both.pixels.at(at(x, y)) = left.At(x, y);
    }
    for (int x = 0; x < right.width; ++x) {
      both.pixels.at(at(left.width + x, y)) = right.At(x, y);
    }
  }
  return both;
}

// Covers: text-editor R30, Reference cases (`document window`): an edited
// window of two lines.
void TestAnEditedDocumentWindowMatchesItsReference() {
  TextRig rig;
  OpenNotes(rig, "Hello\nsecond line\n", "Hello\nsecond line\n");
  rig.Loop().Then([&rig] { TypeInto(rig, 2, "!"); });

  rig.GoCleanly();

  Expect(MatchesReference("document-window", rig.Worker().Frame(2)));
}

// Covers: toolkit-polish R36, Q1: Text Editor's bar, its position, line count,
// selection and encoding texts over its edge line and fill, in the dark
// variant.
void TestAnEditedDocumentWindowMatchesItsDarkReference() {
  namespace worker = solibre::display::protocol::worker;
  TextRig rig;
  OpenNotes(rig, "Hello\nsecond line\n", "Hello\nsecond line\n");
  rig.Loop().Then([&rig] { TypeInto(rig, 2, "!"); });

  rig.GoCleanly();
  Expect(rig.Worker()
             .Core()
             .OnCore(worker::Variant{.variant = worker::ThemeVariant::kDark})
             .has_value());
  (void)rig.Worker().Settle();

  Expect(MatchesReference("document-window-dark", rig.Worker().Frame(2)));
}

// Covers: text-editor R30, Reference cases (`alerts`): Save changes and Not
// text, side by side.
void TestTheAlertsMatchTheirReference() {
  TextRig rig;
  const std::string other =
      solibre::filechooser::testing::kHome + "/downloads/notes.txt";
  OpenNotes(rig, "one", "one");
  rig.Loop().Then([&rig] { TypeInto(rig, 2, "x"); });
  rig.Loop().Then([&rig] { PressCloseButton(rig, 2); });
  rig.Loop().Then([&rig, other] {
    rig.files.Put(other, std::string("a\xFF"
                                     "b"));
    AskToOpen(rig, other);
  });

  rig.GoCleanly();

  const Image first = rig.Worker().Frame(3);
  const Image second = rig.Worker().Frame(4);
  Expect(first.width == 420 && second.width == 420);
  Expect(MatchesReference("alerts", SideBySide(first, second)));
}
// jscpd:ignore-end

// Opens a file of `bytes` whose text is `text`, and expects the status bar of
// its window to say `UTF-8 · <ending>`.
void ExpectTheBarSaysTheEnding(const std::string &bytes,
                               const std::string &text,
                               const std::string &ending) {
  TextRig rig;
  OpenNotes(rig, bytes, text);
  rig.Loop().Then([&rig, ending] {
    // The file's window is the second: the first is the untitled one.
    const auto texts = TextsShownIn(rig, 2);
    Expect(std::ranges::count(texts, "UTF-8 \xC2\xB7 " + ending) == 1);
  });

  rig.GoCleanly();
}

// Covers: adoption R14: the status bar shows UTF-8 and the line ending the
// file has.
void TestTheStatusBarShowsTheFilesEnding() {
  ExpectTheBarSaysTheEnding("a\nb\n", "a\nb\n", "LF");
  ExpectTheBarSaysTheEnding("a\r\nb\r\n", "a\nb\n", "CRLF");
  ExpectTheBarSaysTheEnding("a\rb\r", "a\nb\n", "CR");
}

// Covers: adoption R14: an untitled document's bar says LF.
void TestTheStatusBarOfAnUntitledDocumentSaysLf() {
  TextRig rig;
  rig.Loop().Then([&rig] {
    const auto texts = TextsShownIn(rig, 1);
    Expect(std::ranges::count(texts, "UTF-8 \xC2\xB7 LF") == 1);
  });

  rig.GoCleanly();
}

// Covers: adoption R15: Shift+Tab, the key that moves the focus out of a text
// area, never lands it on the status bar, so what is typed after it still
// reaches the text area.
void TestShiftTabLeavesTheFocusOnTheTextArea() {
  constexpr std::uint32_t kIsoLeftTab = 0xfe20;
  TextRig rig;
  rig.Loop().Then([&rig] {
    FocusWindow(rig, 1);
    Expect(TitleOf(rig, 1) == "Untitled");
    PressKey(rig, 1, kIsoLeftTab);
    TypeInto(rig, 1, "x");
  });
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 1) == "Untitled" + kEdited); });

  rig.GoCleanly();
}

// Whether Text Editor's document takes `bytes`, as a file's, or refuses them
// as unreadable.
bool TakesBytes(const std::string &bytes) {
  solibre::toolkit::testing::Harness harness;
  solibre::appframework::testing::FakeFiles files;
  files.Put("/a/file", bytes);
  auto read = files.Read("/a/file");
  Expect(read.has_value());
  solibre::texteditor::ViewMenu view(harness.App());
  solibre::texteditor::TextDocument document(
      harness.App(), solibre::memory::HeapMemory(), view);
  const auto result = document.Read(*std::move(read));
  Expect(result.has_value() ||
         result.error() == solibre::appframework::Refusal::kUnreadable);
  return result.has_value();
}

// Covers: adoption R21, text-editor R22: a NUL makes the bytes not text.
void TestANulIsNotText() {
  using std::literals::string_literals::operator""s;

  Expect(!TakesBytes("ab\0cd"s));
  Expect(!TakesBytes("\0"s));
}

// Covers: adoption R21, text-editor R22: controls other than NUL, and the
// C1 range, are text.
void TestControlsOtherThanNulAreText() {
  Expect(TakesBytes("a\tb\x01\x7F\xC2\x85\x0B"));
}

// Covers: adoption R21, text-editor R22: bytes that aren't well-formed UTF-8
// are not text.
void TestBytesThatAreNotUtf8AreNotText() {
  for (const char *const bad :
       {"\x80", "a\xBF", "\xC0\x80", "\xC1\xBF", "\xE0\x80\x80", "\xE0\x9F\xBF",
        "\xED\xA0\x80", "\xED\xBF\xBF", "\xF0\x80\x80\x80", "\xF4\x90\x80\x80",
        "\xF5\x80\x80\x80", "\xFF", "\xC3", "\xE2\x82", "\xF0\x9F\x98",
        "\xC3\x28", "\xE2\x28\xA1", "\xF0\x28\x8C\xBC"}) {
    Expect(!TakesBytes(bad));
  }
}

// Covers: adoption R21, text-editor R22: UTF-8 of each length, at its edges,
// is text.
void TestEveryLengthOfUtf8AtItsEdgesIsText() {
  for (const char *const good :
       {"\xC2\x80", "\xDF\xBF", "\xE0\xA0\x80", "\xED\x9F\xBF", "\xEE\x80\x80",
        "\xEF\xBF\xBF", "\xF0\x90\x80\x80", "\xF4\x8F\xBF\xBF", "\xC3\xA9",
        "\xE2\x82\xAC", "\xF0\x9F\x98\x80"}) {
    Expect(TakesBytes(std::string("a") + good + "z"));
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestAnOpenedFileShowsInATitledWindowAndTypingEditsIt();
  TestSavingKeepsTheFilesLineEnding();
  TestALoneCrEndingIsKept();
  TestUndoTakesAnEditBackAndRedoRepeatsIt();
  TestSuperZInTheAreaUndoesItsTyping();
  TestRetypingTheSavedTextLeavesTheTitleEdited();
  TestAFileThatIsNotTextShowsItsAlert();
  TestTheStatusBarShowsTheFilesEnding();
  TestTheStatusBarOfAnUntitledDocumentSaysLf();
  TestTheTextAreaHasItsFocusRingOff();
  TestTheBarSaysWhereTheCaretIs();
  TestTheViewMenuHidesTheBarOfTheOpenDocumentOnly();
  TestShiftTabLeavesTheFocusOnTheTextArea();
  TestControlsOtherThanNulAreText();
  TestANulIsNotText();
  TestBytesThatAreNotUtf8AreNotText();
  TestEveryLengthOfUtf8AtItsEdgesIsText();
  TestATextTheWorkerHadNoMemoryForShowsItsAlert();
  TestAnEditedDocumentWindowMatchesItsReference();
  TestAnEditedDocumentWindowMatchesItsDarkReference();
  TestTheAlertsMatchTheirReference();
  return check_status();
}
