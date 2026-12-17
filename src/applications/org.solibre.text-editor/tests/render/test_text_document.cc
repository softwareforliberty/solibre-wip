// Covers: text-editor R19, R20, R22, R23, R24, R25, R28; toolkit-parts R56, R60
//
// Text Editor's documents over the whole worker and the toolkit's document
// layer, with fake files: a text file opened, edited, saved with its own line
// ending, undone and redone, and a file that is not text.
// jscpd:ignore-start (each test names the symbols it uses)
#include <cstddef>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "app_rig.h"
#include "text_rig.h"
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
using solibre::toolkit::testing::PickMenuItem;
using solibre::toolkit::testing::PressCloseButton;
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

// Covers: text-editor R30, Reference cases (`alerts`): Save changes and Not
// text, side by side.
void TestTheAlertsMatchTheirReference() {
  TextRig rig;
  const std::string other =
      solibre::files::testing::kHome + "/downloads/notes.txt";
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

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestAnOpenedFileShowsInATitledWindowAndTypingEditsIt();
  TestSavingKeepsTheFilesLineEnding();
  TestALoneCrEndingIsKept();
  TestUndoTakesAnEditBackAndRedoRepeatsIt();
  TestRetypingTheSavedTextLeavesTheTitleEdited();
  TestAFileThatIsNotTextShowsItsAlert();
  TestAnEditedDocumentWindowMatchesItsReference();
  TestTheAlertsMatchTheirReference();
  return check_status();
}
