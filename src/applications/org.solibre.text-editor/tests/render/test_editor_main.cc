// Covers: text-editor R19, R20, R21, R22, R24, R25, R26, R27, R28
//
// Text Editor as an app over the whole worker, with fake files: what it opens
// at its start, on `open` and on `reopen`, the alerts of a failed open, a file
// opened twice raised, the title of an edited document, Save and Save As,
// the Open window, and a quit that waits for the edited document.
#include "editor_main.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../org.solibre.files/tests/render/fakes.h"
#include "core/editor_ports.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "fakes.h"
#include "protocol/app.h"
#include "protocol/worker.h"

// The numbers are ids, sizes and keysyms.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
using solibre::display::SizeD;
using solibre::files::testing::FakeClock;
using solibre::files::testing::FakeFolders;
using solibre::files::testing::FakePins;
using solibre::files::testing::kHome;
using solibre::testing::Expect;
using solibre::texteditor::EditorMain;
using solibre::texteditor::ReadFailure;
using solibre::texteditor::testing::FakeFiles;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::ButtonWith;
using solibre::toolkit::testing::FocusAndClick;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::Sent;
using solibre::toolkit::testing::StageOptions;
using solibre::toolkit::testing::TextNode;
// jscpd:ignore-end

constexpr std::uint32_t kReturn = 0xff0d;
const std::string kBundle = "/system/current/applications/text-editor.app";
const std::string kIcons = "/system/current/applications/files.app";
const std::string kDash = " \xE2\x80\x94 Edited";
const std::string kNotes = kHome + "/documents/notes.txt";

// Text Editor over a worker, fake files and folders.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
  Rig()
      : JoinedRig(StageOptions{1, false, kBundle, 1280, 720}),
        editor(
            joined.application, files, folders, clock, pins,
            [this] {
              ++pumped;
              pins.pinned = {kHome + "/downloads"};
            },
            kHome, kIcons) {
    auto &icons = joined.loop->IconFiles();
    icons.AddIcon(kIcons, "folder", 16, 0xFF3B95E6);
    icons.AddIcon(kIcons, "document", 16, 0xFF9AA0A6);
    folders.Set(kHome, {});
    joined.loop->WhenIdle([this] { return Worker().Settle(); });
  }

  FakeFiles files;
  FakeFolders folders;
  FakeClock clock;
  FakePins pins;
  int pumped = 0;
  EditorMain editor;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

std::vector<std::string> Titles(const Rig &rig) {
  std::vector<std::string> titles;
  for (const auto &create : Sent<app::CreateWindow>(rig)) {
    titles.push_back(create.title);
  }
  return titles;
}

// The last title set for the window, or the title it was made with.
std::string TitleOf(const Rig &rig, std::uint32_t window) {
  std::string title;
  for (const auto &message : rig.Loop().Sent()) {
    if (const auto *create = std::get_if<app::CreateWindow>(&message)) {
      title = create->window == window ? create->title : title;
    } else if (const auto *set = std::get_if<app::SetTitle>(&message)) {
      title = set->window == window ? set->title : title;
    }
  }
  return title;
}

void Focus(Rig &rig, std::uint32_t window) {
  Expect(
      rig.Worker().Core().OnCore(worker_if::Focus{window, true}).has_value());
}

void Key(Rig &rig, std::uint32_t window, std::uint32_t keysym,
         const std::string &text) {
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Key{window, keysym, text, true})
             .has_value());
}

void Type(Rig &rig, std::uint32_t window, const std::string &text) {
  Focus(rig, window);
  Key(rig, window, static_cast<std::uint32_t>(text.at(0)), text);
}

void Open(Rig &rig, const std::string &path) {
  Expect(rig.Worker().Core().OnCore(worker_if::Open{path}).has_value());
}

void Pick(Rig &rig, const std::string &title) {
  app::SetMenu menu;
  for (const auto &message : rig.Loop().Sent()) {
    if (const auto *set = std::get_if<app::SetMenu>(&message)) {
      menu = *set;
    }
  }
  for (const auto &item : menu.items) {
    if (item.title == title) {
      Expect(
          rig.Worker().Core().OnCore(worker_if::Picked{item.item}).has_value());
      return;
    }
  }
  Expect(false);
}

// Clicks the button holding `text` in `window`, of the alert's size.
void ClickButton(Rig &rig, std::uint32_t window, const std::string &text) {
  const auto &tree = rig.Loop().Mirror().Committed(window)->tree;
  const auto layout = rig.Worker().Laid(tree, SizeD{420, 160});
  const std::uint32_t button = ButtonWith(rig.Loop(), text);
  Expect(button != 0);
  FocusAndClick(rig.Worker(), BoxOf(layout, button), window);
}

std::string Quoted(const std::string &name) {
  return "\xE2\x80\x9C" + name + "\xE2\x80\x9D";
}

// Covers: text-editor R19: started with no document to open, one untitled
// window; the File menu is made.
void TestItStartsWithOneUntitledWindowAndTheFileMenu() {
  Rig rig;
  Expect(rig.editor.Start(false));

  rig.RunWithNothingRejected();

  Expect(Titles(rig) == std::vector<std::string>{"Untitled"});
  Expect(!Sent<app::SetMenu>(rig).empty());
}

// Covers: text-editor R19: started to open a document, no untitled window.
void TestItStartsWithNoWindowWhenStartedToOpen() {
  Rig rig;
  Expect(rig.editor.Start(true));

  rig.RunWithNothingRejected();

  Expect(Titles(rig).empty());
}

// Makes windows until the display's limit refuses one.
void FillWindows(Rig &rig) {
  while (rig.joined.application
             .CreateWindow("w", {640, 480}, {.minimum = {320, 200}})
             .has_value()) {
  }
}

// Covers: text-editor R19, R22, Messages: a refused untitled window at a
// start fails it.
void TestARefusedUntitledWindowFailsTheStart() {
  Rig rig;
  FillWindows(rig);
  Expect(!rig.editor.Start(false));
}

// Covers: text-editor R22, Messages: an `open` the toolkit kept until Text
// Editor started, whose document window is refused, doesn't fail the start.
void TestARefusedDocumentWindowDoesNotFailTheStart() {
  Rig rig;
  rig.files.Put(kNotes, "a\n");
  rig.Loop().Then([&rig] {
    FillWindows(rig);
    Open(rig, kNotes);
  });
  rig.Loop().Then([&rig] { Expect(rig.editor.Start(true)); });

  rig.RunWithNothingRejected();

  Expect(rig.files.reads == std::vector<std::string>{kNotes});
  const std::vector<std::string> titles = Titles(rig);
  Expect(std::ranges::find(titles, "notes.txt") == titles.end());
}

// Covers: text-editor R19: `reopen` opens an untitled window, the next number.
void TestReopenOpensAnotherUntitledWindow() {
  Rig rig;
  Expect(rig.editor.Start(false));
  rig.Loop().Then([&rig] {
    Expect(rig.Worker().Core().OnCore(worker_if::Reopen{}).has_value());
  });

  rig.RunWithNothingRejected();

  Expect(Titles(rig) == (std::vector<std::string>{"Untitled", "Untitled 2"}));
}

// Covers: text-editor R22, R23: an `open` reads the file, and its window is
// titled by it and holds the text with its line breaks as U+000A.
void TestAnOpenShowsADocumentWindowTitledByItsFile() {
  Rig rig;
  rig.files.Put(kNotes, "a\r\nb\r\n");
  rig.Worker().Output().SayAreaText("a\nb\n");
  Expect(rig.editor.Start(true));
  rig.Loop().Then([&rig] { Open(rig, kNotes); });

  rig.RunWithNothingRejected();

  Expect(rig.files.reads == std::vector<std::string>{kNotes});
  Expect(Titles(rig) == std::vector<std::string>{"notes.txt"});
  const auto sets = Sent<app::SetAreaTextOut>(rig);
  Expect(sets.size() == 1);
  Expect(!sets.empty() && sets[0].text.bytes == 4);
}

// Covers: text-editor R22: each way a file can't be opened shows its alert,
// and no document window.
void TestAFileThatCantBeOpenedShowsItsAlert() {
  struct Case {
    std::string text;
    ReadFailure failure;
    std::string bytes;
  };
  const std::string name = Quoted("notes.txt");
  const std::vector<Case> cases = {
      {name + " can't be opened because it isn't a file.",
       {ReadFailure::Kind::kNotAFile, 0},
       ""},
      {name + " can't be opened because there isn't enough memory.",
       {ReadFailure::Kind::kNoMemory, 0},
       ""},
      {name + " can't be opened: Permission denied",
       {ReadFailure::Kind::kError, EACCES},
       ""},
      {name + " can't be opened because it isn't UTF-8 text.",
       {ReadFailure::Kind::kError, 0},
       std::string("a\0b", 3)}};
  for (const Case &each : cases) {
    Rig rig;
    if (each.bytes.empty()) {
      rig.files.Fail(kNotes, each.failure);
    } else {
      rig.files.Put(kNotes, each.bytes);
    }
    Expect(rig.editor.Start(true));
    rig.Loop().Then([&rig] { Open(rig, kNotes); });

    rig.RunWithNothingRejected();

    Expect(Titles(rig) == std::vector<std::string>{"Text Editor"});
    Expect(TextNode(rig.Loop(), each.text) != 0);
  }
}

// Covers: text-editor R22: a file a window holds already, by another name, is
// raised, and no second window is made.
void TestAFileAlreadyOpenIsRaised() {
  Rig rig;
  rig.files.Put(kNotes, "a\n");
  rig.files.Put(kHome + "/link.txt", "a\n");
  rig.files.Link(kHome + "/link.txt", kNotes);
  rig.Worker().Output().SayAreaText("a\n");
  Expect(rig.editor.Start(true));
  rig.Loop().Then([&rig] { Open(rig, kNotes); });
  rig.Loop().Then([&rig] { Open(rig, kHome + "/link.txt"); });

  rig.RunWithNothingRejected();

  Expect(Titles(rig) == std::vector<std::string>{"notes.txt"});
  Expect(Sent<app::RaiseWindow>(rig).size() == 1);
}

// Covers: text-editor R20: an edited document's title ends ` — Edited`.
void TestAnEditedDocumentIsTitledEdited() {
  Rig rig;
  Expect(rig.editor.Start(false));
  rig.Loop().Then([&rig] { Type(rig, 1, "x"); });

  rig.RunWithNothingRejected();

  Expect(TitleOf(rig, 1) == "Untitled" + kDash);
}

// Opens notes.txt as `Hello`, shown with its text, and types a ! into it.
void OpenNotesAndTypeBang(Rig &rig) {
  rig.files.Put(kNotes, "Hello\n");
  rig.Worker().Output().SayAreaText("Hello\n");
  Expect(rig.editor.Start(true));
  rig.Loop().Then([&rig] { Open(rig, kNotes); });
  rig.Loop().Then([&rig] { Type(rig, 1, "!"); });
}

// Checks that the files made exactly one save, of `path`, replacing or not.
void ExpectOneSave(const Rig &rig, const std::string &path, bool replace) {
  Expect(rig.files.saves.size() == 1);
  Expect(!rig.files.saves.empty() && rig.files.saves[0].path == path &&
         rig.files.saves[0].replace == replace);
}

// Covers: text-editor R24: Save writes the text as it stands to the file,
// replacing it, and the title loses ` — Edited`.
void TestSaveWritesTheFileAndClearsEdited() {
  Rig rig;
  OpenNotesAndTypeBang(rig);
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 1) == "notes.txt" + kDash);
    Pick(rig, "Save");
  });

  rig.RunWithNothingRejected();

  ExpectOneSave(rig, kNotes, true);
  Expect(rig.files.saved_texts[kNotes] == "!Hello\n");
  Expect(TitleOf(rig, 1) == "notes.txt");
}

// Covers: text-editor R24: a save that fails shows Save failed and leaves the
// document edited.
void TestAFailedSaveShowsAnAlertAndLeavesTheDocumentEdited() {
  Rig rig;
  rig.files.save_error = ENOSPC;
  OpenNotesAndTypeBang(rig);
  rig.Loop().Then([&rig] { Pick(rig, "Save"); });

  rig.RunWithNothingRejected();

  Expect(TextNode(rig.Loop(),
                  Quoted("notes.txt") +
                      " couldn't be saved: No space left on device") != 0);
  Expect(TitleOf(rig, 1) == "notes.txt" + kDash);
}

// Covers: text-editor R24, R25: Save on an untitled document shows the Save
// window, and its Save writes a new file to the shown folder.
void TestSaveOnAnUntitledDocumentShowsTheSaveWindow() {
  Rig rig;
  Expect(rig.editor.Start(false));
  rig.Loop().Then([&rig] { Type(rig, 1, "x"); });
  rig.Loop().Then([&rig] { Pick(rig, "Save"); });
  rig.Loop().Then([&rig] {
    Expect(Titles(rig) == (std::vector<std::string>{"Untitled", "Save"}));
    Focus(rig, 2);
    Key(rig, 2, kReturn, "");
  });

  rig.RunWithNothingRejected();

  ExpectOneSave(rig, kHome + "/documents/Untitled.txt", false);
  Expect(TitleOf(rig, 1) == "Untitled.txt");
}

// Covers: text-editor R26: File ▸ Open… shows the Open window.
void TestOpenShowsTheOpenWindow() {
  Rig rig;
  Expect(rig.editor.Start(false));
  rig.Loop().Then([&rig] { Pick(rig, "Open\xE2\x80\xA6"); });

  rig.RunWithNothingRejected();

  Expect(Titles(rig) == (std::vector<std::string>{"Untitled", "Open"}));
}

// Covers: files-app R20, R31, design Pins reach views as values: each time a
// Save or Open window opens, the editor pumps the config, then reads the pins
// and gives them to the window as its pinned folders.
void TestEachWindowOpensWithTheCurrentPins() {
  Rig rig;
  Expect(rig.editor.Start(false));
  rig.folders.Set(kHome + "/downloads", {});
  Expect(rig.pumped == 0);
  rig.Loop().Then([&rig] { Pick(rig, "Open\xE2\x80\xA6"); });
  rig.Loop().Then([&rig] {
    Expect(rig.pumped == 1);
    Expect(ButtonWith(rig.Loop(), "downloads") != 0);
    rig.pins.pinned = {};
    Pick(rig, "Save As\xE2\x80\xA6");
  });

  rig.RunWithNothingRejected();

  Expect(rig.pumped == 2);
}

// Covers: text-editor R28: a quit while a document is edited shows Save
// changes, and Don't Save lets it quit.
void TestAQuitWaitsForTheEditedDocument() {
  Rig rig;
  Expect(rig.editor.Start(false));
  rig.Loop().Then([&rig] { Type(rig, 1, "x"); });
  rig.Loop().Then([&rig] {
    Expect(rig.Worker().Core().OnCore(worker_if::Quit{}).has_value());
  });
  rig.Loop().Then([&rig] {
    Expect(Titles(rig) ==
           (std::vector<std::string>{"Untitled", "Text Editor"}));
    Expect(TextNode(rig.Loop(),
                    "Save changes to " + Quoted("Untitled") + "?") != 0);
    ClickButton(rig, 2, "Don't Save");
  });

  Expect(rig.Run() == 0);
  Expect(rig.Loop().Rejected().empty());
}

// Covers: text-editor R28: a quit with nothing edited quits at once.
void TestAQuitWithNothingEditedQuits() {
  Rig rig;
  Expect(rig.editor.Start(false));
  rig.Loop().Then([&rig] {
    Expect(rig.Worker().Core().OnCore(worker_if::Quit{}).has_value());
  });

  Expect(rig.Run() == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestItStartsWithOneUntitledWindowAndTheFileMenu();
  TestItStartsWithNoWindowWhenStartedToOpen();
  TestARefusedUntitledWindowFailsTheStart();
  TestARefusedDocumentWindowDoesNotFailTheStart();
  TestReopenOpensAnotherUntitledWindow();
  TestAnOpenShowsADocumentWindowTitledByItsFile();
  TestAFileThatCantBeOpenedShowsItsAlert();
  TestAFileAlreadyOpenIsRaised();
  TestAnEditedDocumentIsTitledEdited();
  TestSaveWritesTheFileAndClearsEdited();
  TestAFailedSaveShowsAnAlertAndLeavesTheDocumentEdited();
  TestSaveOnAnUntitledDocumentShowsTheSaveWindow();
  TestOpenShowsTheOpenWindow();
  TestEachWindowOpensWithTheCurrentPins();
  TestAQuitWaitsForTheEditedDocument();
  TestAQuitWithNothingEditedQuits();
  return check_status();
}
