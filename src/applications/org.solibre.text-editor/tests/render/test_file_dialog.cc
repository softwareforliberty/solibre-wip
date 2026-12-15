// Covers: text-editor R25, R26, Save and Open windows, Reference cases
//
// The Save and Open windows over the whole worker, on a fake home folder:
// their size and parts, the folder the list begins in, Save enabled by the
// name and Open by a selected document, Enter in the name field, a click of
// count 2 on a document, Cancel, Escape and the close button, and each
// window's reference.
#include "file_dialog.h"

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
#include "../../../org.solibre.files/tests/render/fakes.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "drawing/geometry.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "window_rig.h"

// The numbers are ids, sizes, times and keysyms.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::display::ButtonProps;
using solibre::display::SizeD;
using solibre::display::testing::MatchesReference;
using solibre::files::testing::Document;
using solibre::files::testing::FakeClock;
using solibre::files::testing::FakeFolders;
using solibre::files::testing::Folder;
using solibre::files::testing::kHome;
using solibre::testing::Expect;
using solibre::texteditor::FileDialog;
using solibre::texteditor::testing::ExpectCloseTellsTheOwnerOnceAfterward;
using solibre::texteditor::testing::FillTheDisplayWithWindows;
using solibre::texteditor::testing::GiveFocus;
using solibre::texteditor::testing::kEscape;
using solibre::texteditor::testing::kReturn;
using solibre::texteditor::testing::kWindow;
using solibre::texteditor::testing::PressCloseButton;
using solibre::texteditor::testing::PressKey;
using solibre::texteditor::testing::SettleAndKeepFrames;
using solibre::texteditor::testing::TextEditorStage;
using solibre::texteditor::testing::TheCreatedWindow;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::ButtonWith;
using solibre::toolkit::testing::Click;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::Sent;
using solibre::toolkit::testing::TextNode;
// jscpd:ignore-end

constexpr std::uint64_t kSecondClick = 100000;
const std::string kIcons = "/system/current/applications/files.app";

// A dialog over a worker and a fake home folder, and what it told its owner.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
  Rig() : JoinedRig(TextEditorStage()) {
    auto &icons = joined.loop->IconFiles();
    icons.AddIcon(kIcons, "folder", 16, 0xFF3B95E6);
    icons.AddIcon(kIcons, "document", 16, 0xFF9AA0A6);
    icons.AddIcon(kIcons, "text", 16, 0xFF5B6573);
    folders.Set(kHome, {Folder("documents"), Folder("downloads")});
    folders.Set(kHome + "/documents", {Folder("sub"), Document("notes.txt", 12),
                                       Document("todo.md", 40)});
    folders.Set(kHome + "/documents/sub", {Document("deep.txt", 3)});
    folders.Set(kHome + "/downloads", {Document("fetched.txt", 9)});
    for (const char *place : {"desktop", "music", "pictures", "videos"}) {
      folders.Set(kHome + "/" + place, {});
    }
    FileDialog::Handlers handlers;
    handlers.on_save = [this](const std::string &folder,
                              const std::string &name) {
      saved.emplace_back(folder, name);
    };
    handlers.on_open = [this](const std::string &path) {
      opened.push_back(path);
    };
    handlers.on_escaped = [this] { ++escaped; };
    handlers.on_closed = [this] {
      ++closed;
      if (destroy_when_closed) {
        dialog.reset();
      }
    };
    dialog = std::make_unique<FileDialog>(joined.application, folders, clock,
                                          kHome, kIcons, std::move(handlers));
    SettleAndKeepFrames(*this);
  }

  FakeFolders folders;
  FakeClock clock;
  std::unique_ptr<FileDialog> dialog;
  std::vector<std::pair<std::string, std::string>> saved;
  std::vector<std::string> opened;
  int escaped = 0;
  int closed = 0;
  bool destroy_when_closed = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

const solibre::display::Tree &Scene(const Rig &rig) {
  return rig.Loop().Mirror().Committed(kWindow)->tree;
}

// Whether the button holding `text` is enabled in the scene as committed.
bool Enabled(const Rig &rig, const std::string &text) {
  const std::uint32_t node = ButtonWith(rig.Loop(), text);
  Expect(node != 0);
  const auto *found = Scene(rig).Find(node);
  const auto *props =
      found == nullptr ? nullptr : std::get_if<ButtonProps>(&found->props);
  Expect(props != nullptr);
  return props != nullptr && props->enabled;
}

// A box of a node at the window's own place, which a row's is not: a row is
// placed from the list's frame.
solibre::display::RectF Placed(const Rig &rig,
                               const solibre::display::Layout &layout,
                               solibre::display::NodeId node) {
  auto box = BoxOf(layout, node);
  const auto &scene = Scene(rig);
  for (auto at = node; at != 0; at = scene.Find(at)->parent) {
    if (std::holds_alternative<solibre::display::ListProps>(
            scene.Find(at)->props)) {
      const auto list = BoxOf(layout, at);
      box.x += list.x;
      box.y += list.y;
      break;
    }
  }
  return box;
}

// A click of `count` on the node holding `text`.
void ClickOn(Rig &rig, const std::string &text, int count = 1) {
  const auto layout = rig.Worker().Laid(Scene(rig), SizeD{600, 440});
  const std::uint32_t node = TextNode(rig.Loop(), text);
  Expect(node != 0);
  GiveFocus(rig);
  Click(rig.Worker(), Placed(rig, layout, node), kWindow, 0);
  if (count == 2) {
    Click(rig.Worker(), Placed(rig, layout, node), kWindow, kSecondClick);
  }
}

// The folder the list last read, which is the folder it begins in once the
// dialog is made.
std::string LastRead(const Rig &rig) {
  return rig.folders.reads.empty() ? std::string() : rig.folders.reads.back();
}

// Covers: text-editor R25, Save and Open windows: a Save window of 600 by
// 440, not resizable, titled Save, with `Save as:`, the name, and Cancel and
// Save.
void TestTheSaveWindowIsAsTheSpecSays() {
  Rig rig;
  Expect(rig.dialog->OpenSave("notes.txt", "", ""));

  rig.RunWithNothingRejected();

  const auto created = TheCreatedWindow(rig);
  Expect(created.title == "Save");
  Expect(created.width == 600 && created.height == 440);
  Expect(!created.resizable);
  Expect(TextNode(rig.Loop(), "Save as:") != 0);
  const auto fields = Sent<app::SetField>(rig);
  Expect(!fields.empty() && fields.back().text == "notes.txt");
  Expect(ButtonWith(rig.Loop(), "Cancel") != 0);
  Expect(ButtonWith(rig.Loop(), "Save") != 0);
  Expect(ButtonWith(rig.Loop(), "Cancel") < ButtonWith(rig.Loop(), "Save"));
  Expect(TextNode(rig.Loop(), "Documents") != 0);
}

// Covers: text-editor R26, Save and Open windows: an Open window has no name
// row, and Cancel and Open.
void TestTheOpenWindowHasNoNameRow() {
  Rig rig;
  Expect(rig.dialog->OpenOpen("", ""));

  rig.RunWithNothingRejected();

  const auto created = TheCreatedWindow(rig);
  Expect(created.title == "Open");
  Expect(TextNode(rig.Loop(), "Save as:") == 0);
  Expect(Sent<app::SetField>(rig).empty());
  Expect(ButtonWith(rig.Loop(), "Cancel") != 0);
  Expect(ButtonWith(rig.Loop(), "Open") != 0);
}

// Covers: text-editor R25, R26: the list begins in the given folder, else in
// the document's folder when that is below home, else in `documents`.
void TestTheListBeginsWhereTheSpecSays() {
  struct Case {
    std::string folder;
    std::string path;
    std::string begins;
  };
  const std::vector<Case> cases = {
      {kHome + "/downloads", kHome + "/documents/notes.txt",
       kHome + "/downloads"},
      {"", kHome + "/documents/sub/deep.txt", kHome + "/documents/sub"},
      {"", kHome + "/notes.txt", kHome + "/documents"},
      {"", "/elsewhere/notes.txt", kHome + "/documents"},
      {"", "", kHome + "/documents"},
      {"/elsewhere", "", kHome + "/documents"}};
  for (const Case &each : cases) {
    Rig rig;
    Expect(rig.dialog->OpenSave("a.txt", each.folder, each.path));
    rig.RunWithNothingRejected();
    Expect(LastRead(rig) == each.begins);
  }
  Rig open;
  Expect(open.dialog->OpenOpen("", kHome + "/documents/sub/deep.txt"));
  open.RunWithNothingRejected();
  Expect(LastRead(open) == kHome + "/documents/sub");
}

// The keys of the list, as the keysyms the window hears.
constexpr std::uint32_t kHomeKey = 0xff50;
constexpr std::uint32_t kEndKey = 0xff57;
constexpr std::uint32_t kSuperKey = 0xffeb;

// Gives the window focus and a press of `text`, whose keysym is its first
// character's.
void PressText(Rig &rig, const std::string &text) {
  namespace worker_if = solibre::display::protocol::worker;
  GiveFocus(rig);
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Key{
                 kWindow, static_cast<std::uint32_t>(text[0]), text, true})
             .has_value());
}

// Covers: files-app R31, R14: the windows show the path bar above the list,
// the pinned folders they are given after the places, and no Trash place, no
// Modified column.
void TestTheWindowsShowThePathBarThePinsAndNoTrashOrModifiedColumn() {
  Rig rig;
  Expect(rig.dialog->OpenOpen(kHome + "/documents/sub", "",
                              {kHome + "/downloads"}));
  rig.RunWithNothingRejected();
  Expect(ButtonWith(rig.Loop(), "Home") != 0);
  Expect(ButtonWith(rig.Loop(), "documents") != 0);
  Expect(ButtonWith(rig.Loop(), "sub") != 0);
  Expect(ButtonWith(rig.Loop(), "Videos") <
         ButtonWith(rig.Loop(), "downloads"));
  Expect(ButtonWith(rig.Loop(), "Trash") == 0);
  Expect(TextNode(rig.Loop(), "Modified") == 0);
  Expect(TextNode(rig.Loop(), "Size \xE2\x86\x91") == 0);
  Expect(TextNode(rig.Loop(), "Name \xE2\x86\x91") != 0);
}

// Covers: files-app R31, R16, R17: in the Open window a press of text selects
// the first row that starts with it, and Home and End select the first and
// last row; the Save window, whose name field takes the text, does neither.
void TestTheOpenWindowSearchesAndJumpsByKey() {
  Rig rig;
  Expect(rig.dialog->OpenOpen("", ""));
  rig.Loop().Then([&rig] {
    Expect(!Enabled(rig, "Open"));
    PressText(rig, "t");
  });
  rig.Loop().Then([&rig] {
    Expect(Enabled(rig, "Open"));
    PressKey(rig, kHomeKey);
  });
  rig.Loop().Then([&rig] {
    // The first row is the folder `sub`.
    Expect(!Enabled(rig, "Open"));
    PressKey(rig, kEndKey);
  });
  rig.Loop().Then([&rig] { Expect(Enabled(rig, "Open")); });
  rig.RunWithNothingRejected();

  Rig save;
  Expect(save.dialog->OpenSave("a.txt", "", ""));
  save.Loop().Then([&save] { PressKey(save, kEndKey); });
  save.Loop().Then([&save] { Expect(Enabled(save, "Save")); });
  save.RunWithNothingRejected();
}

// Covers: files-app R31, R16: a press of text with Super held searches
// nothing in the Open window.
void TestASuperHeldPressDoesNotSearchTheOpenWindow() {
  Rig rig;
  Expect(rig.dialog->OpenOpen("", ""));
  rig.Loop().Then([&rig] {
    PressKey(rig, kSuperKey);
    PressText(rig, "t");
  });
  rig.Loop().Then([&rig] { Expect(!Enabled(rig, "Open")); });
  rig.RunWithNothingRejected();
}

// Covers: files-app R31, R41: a Super that was held when the window lost the
// focus is forgotten, so a press of text after the focus returns searches.
void TestASuperHeldWhenTheFocusWasLostIsForgotten() {
  namespace worker_if = solibre::display::protocol::worker;
  Rig rig;
  Expect(rig.dialog->OpenOpen("", ""));
  rig.Loop().Then([&rig] {
    PressKey(rig, kSuperKey);
    Expect(rig.Worker()
               .Core()
               .OnCore(worker_if::Focus{kWindow, false})
               .has_value());
  });
  rig.Loop().Then([&rig] { PressText(rig, "t"); });
  rig.Loop().Then([&rig] { Expect(Enabled(rig, "Open")); });
  rig.RunWithNothingRejected();
}

// Covers: text-editor R25: Save is enabled while the name is 1 to 255 bytes,
// not `.` or `..`, with no `/` and no leading dot.
void TestSaveIsEnabledByTheName() {
  const std::vector<std::pair<std::string, bool>> names = {
      {"notes.txt", true},
      {"", false},
      {".", false},
      {"..", false},
      {".hidden", false},
      {"a/b", false},
      {std::string(255, 'n'), true},
      {std::string(256, 'n'), false}};
  for (const auto &[name, enabled] : names) {
    Rig rig;
    Expect(rig.dialog->OpenSave(name, "", ""));
    rig.RunWithNothingRejected();
    Expect(Enabled(rig, "Save") == enabled);
  }
}

// Covers: text-editor R25: Save tells the owner the shown folder and the
// name.
void TestSaveTellsTheFolderAndTheName() {
  Rig rig;
  Expect(rig.dialog->OpenSave("notes.txt", kHome + "/documents/sub", ""));
  rig.Loop().Then([&rig] { ClickOn(rig, "Save"); });

  rig.RunWithNothingRejected();

  Expect(rig.saved == (std::vector<std::pair<std::string, std::string>>{
                          {kHome + "/documents/sub", "notes.txt"}}));
  Expect(rig.escaped == 0);
}

// Covers: text-editor R25: Enter in the name field presses Save while it is
// enabled.
void TestEnterInTheNameFieldPressesSaveWhileItIsEnabled() {
  Rig enabled;
  Expect(enabled.dialog->OpenSave("a.txt", "", ""));
  enabled.Loop().Then([&enabled] { PressKey(enabled, kReturn); });
  enabled.RunWithNothingRejected();
  Expect(enabled.saved.size() == 1);

  Rig disabled;
  Expect(disabled.dialog->OpenSave(".bad", "", ""));
  disabled.Loop().Then([&disabled] { PressKey(disabled, kReturn); });
  disabled.RunWithNothingRejected();
  Expect(disabled.saved.empty());
}

// Covers: text-editor R26: Open is enabled while a document row is selected,
// and presses to open it.
void TestOpenIsEnabledByASelectedDocumentAndOpensIt() {
  Rig rig;
  Expect(rig.dialog->OpenOpen("", ""));
  rig.Loop().Then([&rig] {
    Expect(!Enabled(rig, "Open"));
    ClickOn(rig, "sub");
  });
  rig.Loop().Then([&rig] {
    Expect(!Enabled(rig, "Open"));
    ClickOn(rig, "notes.txt");
  });
  rig.Loop().Then([&rig] {
    Expect(Enabled(rig, "Open"));
    ClickOn(rig, "Open");
  });

  rig.RunWithNothingRejected();

  Expect(rig.opened ==
         std::vector<std::string>{kHome + "/documents/notes.txt"});
}

// Covers: text-editor R26: a click of count 2 on a document in the Open window
// opens it, and one on a folder shows it.
void TestACountOf2OpensADocumentOrShowsAFolder() {
  Rig rig;
  Expect(rig.dialog->OpenOpen("", ""));
  rig.Loop().Then([&rig] { ClickOn(rig, "todo.md", 2); });
  rig.Loop().Then([&rig] {
    Expect(rig.opened ==
           std::vector<std::string>{kHome + "/documents/todo.md"});
    ClickOn(rig, "sub", 2);
  });
  rig.Loop().Then([&rig] {
    Expect(LastRead(rig) == kHome + "/documents/sub");
    Expect(TextNode(rig.Loop(), "deep.txt") != 0);
    Expect(rig.opened.size() == 1);
  });

  rig.RunWithNothingRejected();
}

// Covers: text-editor R25: a document opened by two clicks in the Save window
// opens nothing.
void TestADocumentInTheSaveWindowIsNotOpened() {
  Rig rig;
  Expect(rig.dialog->OpenSave("a.txt", "", ""));
  rig.Loop().Then([&rig] { ClickOn(rig, "todo.md", 2); });

  rig.RunWithNothingRejected();

  Expect(rig.opened.empty());
}

// Covers: text-editor R25, R26: Cancel, Escape and the close button, which
// Super+W is too, tell the owner, and the dialog stays until it is closed.
void TestCancelEscapeAndTheCloseButtonTellTheOwner() {
  Rig rig;
  Expect(rig.dialog->OpenSave("a.txt", "", ""));
  rig.Loop().Then([&rig] { ClickOn(rig, "Cancel"); });
  rig.Loop().Then([&rig] { PressKey(rig, kEscape); });
  rig.Loop().Then([&rig] { PressCloseButton(rig); });
  rig.Loop().Then([&rig] {
    Expect(rig.escaped == 3);
    Expect(Sent<app::DestroyWindow>(rig).empty());
  });

  rig.RunWithNothingRejected();
}

// Covers: text-editor R25: closing destroys the window and tells the owner
// once, in the turn after.
void TestClosingTellsTheOwnerOnce() {
  Rig rig;
  Expect(rig.dialog->OpenOpen("", ""));
  ExpectCloseTellsTheOwnerOnceAfterward(rig, [&rig] { rig.dialog->Close(); });
}

// Covers: text-editor R25: the owner may destroy the dialog when it is told the
// dialog closed.
void TestTheOwnerMayDestroyTheDialogWhenToldItClosed() {
  Rig rig;
  rig.destroy_when_closed = true;
  Expect(rig.dialog->OpenOpen("", ""));
  rig.Loop().Then([&rig] { rig.dialog->Close(); });
  rig.Loop().Then([&rig] { Expect(rig.closed == 1); });

  rig.RunWithNothingRejected();

  Expect(rig.dialog == nullptr);
}

// Covers: text-editor R25: a display that refuses the window leaves none.
void TestADisplayThatRefusesTheWindowLeavesNone() {
  Rig rig;
  FillTheDisplayWithWindows(rig);

  Expect(!rig.dialog->OpenSave("a.txt", "", ""));
}

// Covers: text-editor R30, Reference cases (`save window`, `open window`):
// each on a fake `documents` folder.
void TestTheWindowsMatchTheirReferences() {
  Rig save;
  Expect(save.dialog->OpenSave("notes.txt", "", ""));
  save.RunWithNothingRejected();
  Expect(MatchesReference("save-window", save.Worker().Frame(kWindow)));

  Rig open;
  Expect(open.dialog->OpenOpen("", ""));
  open.Loop().Then([&open] { ClickOn(open, "notes.txt"); });
  open.RunWithNothingRejected();
  Expect(MatchesReference("open-window", open.Worker().Frame(kWindow)));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheSaveWindowIsAsTheSpecSays();
  TestTheOpenWindowHasNoNameRow();
  TestTheListBeginsWhereTheSpecSays();
  TestTheWindowsShowThePathBarThePinsAndNoTrashOrModifiedColumn();
  TestTheOpenWindowSearchesAndJumpsByKey();
  TestASuperHeldPressDoesNotSearchTheOpenWindow();
  TestASuperHeldWhenTheFocusWasLostIsForgotten();
  TestSaveIsEnabledByTheName();
  TestSaveTellsTheFolderAndTheName();
  TestEnterInTheNameFieldPressesSaveWhileItIsEnabled();
  TestOpenIsEnabledByASelectedDocumentAndOpensIt();
  TestACountOf2OpensADocumentOrShowsAFolder();
  TestADocumentInTheSaveWindowIsNotOpened();
  TestCancelEscapeAndTheCloseButtonTellTheOwner();
  TestClosingTellsTheOwnerOnce();
  TestTheOwnerMayDestroyTheDialogWhenToldItClosed();
  TestADisplayThatRefusesTheWindowLeavesNone();
  TestTheWindowsMatchTheirReferences();
  return check_status();
}
