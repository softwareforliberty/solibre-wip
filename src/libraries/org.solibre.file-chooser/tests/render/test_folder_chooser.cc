// Covers: spreadsheet R32, R53; text-editor R25, R26; files-app R31;
// toolkit-parts R41, R61; app-framework R14, R19, R29, R30;
// files-whole-filesystem R2, R7
//
// The Save and Open windows of Spreadsheet and Text Editor over the whole
// worker, on a fake home folder: their size and parts, the folder the list
// begins in, Save enabled by the name and Open by a selected document, Enter in
// the name field, a click of count 2 on a document, Cancel, Escape and the
// close button, the answer to a close, and a display that refuses the window.
#include <solibre/file-chooser/folder_chooser.h>

// jscpd:ignore-start (each test names the symbols it uses)
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "../support/fakes.h"
#include "app_rig.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "loopback_platform.h"
#include "protocol/worker.h"
#include "scene/keysyms.h"

#include <solibre/file-chooser/chooser.h>

// The numbers are ids, sizes and keysyms.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// The names come from the toolkit's test helpers, and tests name no protocol
// header. NOLINTBEGIN(misc-include-cleaner)
namespace {

using solibre::display::ButtonProps;
using solibre::display::SizeD;
using solibre::display::testing::MatchesReference;
using solibre::filechooser::ChooserAnswers;
using solibre::filechooser::FileChooser;
using solibre::filechooser::FolderChooser;
using solibre::filechooser::PinStore;
using solibre::filechooser::SaveTarget;
using solibre::filechooser::testing::AddKindIcon;
using solibre::filechooser::testing::Document;
using solibre::filechooser::testing::FakeFolders;
using solibre::filechooser::testing::FakePins;
using solibre::filechooser::testing::Folder;
using solibre::filechooser::testing::kHome;
using solibre::testing::Expect;
using solibre::toolkit::testing::AppStage;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::ButtonWith;
using solibre::toolkit::testing::Click;
using solibre::toolkit::testing::ClickButton;
using solibre::toolkit::testing::FillTheDisplayWithWindows;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::KeepFrames;
using solibre::toolkit::testing::PressCloseButton;
using solibre::toolkit::testing::PressKey;
using solibre::toolkit::testing::TextNode;
using solibre::toolkit::testing::TheCreatedWindow;
// jscpd:ignore-end

constexpr std::uint32_t kWindow = 1;
constexpr std::uint64_t kSecondClick = 100000;
const std::string kBundle = "/system/current/applications/spreadsheet.app";

// What the chooser told the layer.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
class Answers final : public ChooserAnswers {
 public:
  void SaveAnswered(std::optional<SaveTarget> target) override {
    saves.push_back(std::move(target));
  }
  void OpenAnswered(std::optional<std::string> path) override {
    opens.push_back(std::move(path));
  }

  // Each answer, in order: what was chosen, or none.
  std::vector<std::optional<SaveTarget>> saves;
  std::vector<std::optional<std::string>> opens;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// A chooser over a worker and a fake home folder.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
  explicit Rig(std::vector<std::string> pinned = {}, bool with_pins = true)
      : JoinedRig(AppStage(kBundle)),
        choosers(joined.application, folders, kHome,
                 with_pins
                     ? std::optional<std::reference_wrapper<PinStore>>(pins)
                     : std::nullopt) {
    pins.paths = std::move(pinned);
    auto &icons = joined.loop->IconFiles();
    AddKindIcon(icons, "folder");
    AddKindIcon(icons, "document");
    folders.Set(kHome, {Folder("documents"), Folder("downloads")});
    folders.Set(kHome + "/documents", {Folder("sub"), Document("notes.csv", 12),
                                       Document("todo.csv", 40)});
    folders.Set(kHome + "/documents/sub", {Document("deep.csv", 3)});
    folders.Set(kHome + "/downloads", {Document("fetched.csv", 9)});
    folders.Set(kHome + "/library",
                {Folder("trash"), Document("settings.csv", 5)});
    folders.Set(kHome + "/library/trash", {Folder("items")});
    folders.Set(kHome + "/library/trash/items", {Document("gone.csv", 1)});
    folders.Set(kHome + "/.notes",
                {Document("a.csv", 2), Document(".hidden.csv", 1)});
    for (const char *place : {"desktop", "music", "pictures", "videos"}) {
      folders.Set(kHome + "/" + place, {});
    }
    chooser = choosers.Make(answers);
    // The worker settles each turn, as the animations of the list need.
    joined.loop->WhenIdle([this] { return Worker().Settle(); });
    KeepFrames(*this);
  }

  FakeFolders folders;
  Answers answers;
  FakePins pins;
  FolderChooser choosers;
  std::unique_ptr<FileChooser> chooser;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

const solibre::display::Tree &Scene(const Rig &rig) {
  // A window that is closed has no scene, which reads as an empty one.
  static const solibre::display::Tree kNone(0, 0);
  const auto *window = rig.Loop().Mirror().Committed(kWindow);
  return window == nullptr ? kNone : window->tree;
}

// The first text node of the committed scene that starts with `prefix`, or 0.
solibre::display::NodeId TextNodeStartingWith(const Rig &rig,
                                              const std::string &prefix) {
  for (const solibre::display::NodeId id : Scene(rig).Ids()) {
    if (const auto *text = std::get_if<solibre::display::TextProps>(
            &Scene(rig).Find(id)->props)) {
      if (text->text.starts_with(prefix)) {
        return id;
      }
    }
  }
  return 0;
}

// Whether the button holding `text` is enabled in the scene as committed.
bool Enabled(const Rig &rig, const std::string &text) {
  const std::uint32_t node = ButtonWith(rig.Loop(), text);
  Expect(node != 0);
  const auto *found = Scene(rig).Find(node);
  const auto *props =
      found == nullptr ? nullptr : std::get_if<ButtonProps>(&found->props);
  Expect(props != nullptr);
  return props != nullptr && found->item.enabled;
}

// The box of a node at the window's own place, which a list row's is not: a
// row is placed from the list's frame.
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
  const auto layout =
      rig.Worker().Laid(Scene(rig), SizeD{.width = 600, .height = 440});
  const std::uint32_t node = TextNode(rig.Loop(), text);
  Expect(node != 0);
  solibre::toolkit::testing::FocusWindow(rig, kWindow);
  Click(rig.Worker(), Placed(rig, layout, node), kWindow, 0);
  if (count == 2) {
    Click(rig.Worker(), Placed(rig, layout, node), kWindow, kSecondClick);
  }
}

// The keys of the list, as the keysyms the window hears.
constexpr std::uint32_t kHomeKey = 0xff50;
constexpr std::uint32_t kEndKey = 0xff57;
constexpr std::uint32_t kSuperKey = solibre::display::keysym::kSuperLeft;

// Gives the window focus and a press of `text`, whose keysym is its first
// character's.
void PressText(Rig &rig, const std::string &text) {
  namespace worker_if = solibre::display::protocol::worker;
  solibre::toolkit::testing::FocusWindow(rig, kWindow);
  Expect(
      rig.Worker()
          .Core()
          .OnCore(worker_if::Key{.window = kWindow,
                                 .keysym = static_cast<std::uint32_t>(text[0]),
                                 .text = text,
                                 .pressed = true})
          .has_value());
}

// Gives the window focus and a press of the key with the keysym.
void PressFocused(Rig &rig, std::uint32_t keysym) {
  solibre::toolkit::testing::FocusWindow(rig, kWindow);
  PressKey(rig, kWindow, keysym);
}

// A step that expects the Open button enabled or not, then presses `key`.
void ThenOpenIsThenPress(Rig &rig, bool enabled, std::uint32_t key) {
  rig.Loop().Then([&rig, enabled, key] {
    Expect(Enabled(rig, "Open") == enabled);
    PressFocused(rig, key);
  });
}

// The folder the list last read, which is the folder it begins in once the
// chooser is shown.
std::string LastRead(const Rig &rig) {
  return rig.folders.reads.empty() ? std::string() : rig.folders.reads.back();
}

// The Save window's one answer, expecting exactly one: none when there was
// none.
std::optional<SaveTarget> OnlySave(const Rig &rig) {
  Expect(rig.answers.saves.size() == 1);
  return rig.answers.saves.empty() ? std::nullopt : rig.answers.saves.front();
}

// Covers: spreadsheet R32, R53: a Save window of 600 by 440, not resizable,
// titled Save, with `Save as:`, the name, and Cancel and Save.
void TestTheSaveWindowIsAsTheSpecSays() {
  Rig rig;
  Expect(rig.chooser->ShowSave("Untitled.csv", "", ""));

  rig.RunWithNothingRejected();

  const auto created = TheCreatedWindow(rig);
  Expect(created.title == "Save");
  Expect(created.width == 600 && created.height == 440);
  Expect(!created.resizable);
  Expect(TextNode(rig.Loop(), "Save as:") != 0);
  Expect(TextNode(rig.Loop(), "Documents") != 0);
  Expect(ButtonWith(rig.Loop(), "Cancel") != 0);
  Expect(ButtonWith(rig.Loop(), "Save") != 0);
  Expect(ButtonWith(rig.Loop(), "Cancel") < ButtonWith(rig.Loop(), "Save"));
}

// Covers: spreadsheet R53: an Open window has no name row, and Cancel and
// Open.
void TestTheOpenWindowHasNoNameRow() {
  Rig rig;
  Expect(rig.chooser->ShowOpen("", ""));

  rig.RunWithNothingRejected();

  Expect(TheCreatedWindow(rig).title == "Open");
  Expect(TextNode(rig.Loop(), "Save as:") == 0);
  Expect(ButtonWith(rig.Loop(), "Cancel") != 0);
  Expect(ButtonWith(rig.Loop(), "Open") != 0);
}

// Covers: spreadsheet R53: the list begins in the given folder, else in the
// document's folder when that is below home, else in `documents`.
void TestTheListBeginsWhereTheSpecSays() {
  struct Case {
    std::string folder;
    std::string path;
    std::string begins;
  };
  const std::vector<Case> cases = {
      {.folder = kHome + "/downloads",
       .path = kHome + "/documents/notes.csv",
       .begins = kHome + "/downloads"},
      {.folder = "",
       .path = kHome + "/documents/sub/deep.csv",
       .begins = kHome + "/documents/sub"},
      {.folder = "",
       .path = kHome + "/notes.csv",
       .begins = kHome + "/documents"},
      {.folder = "",
       .path = "/elsewhere/notes.csv",
       .begins = kHome + "/documents"},
      {.folder = "", .path = "", .begins = kHome + "/documents"},
      {.folder = "/elsewhere", .path = "", .begins = kHome + "/documents"}};
  for (const Case &each : cases) {
    Rig rig;
    Expect(rig.chooser->ShowSave("a.csv", each.folder, each.path));
    rig.RunWithNothingRejected();
    Expect(LastRead(rig) == each.begins);
  }
  Rig open;
  Expect(open.chooser->ShowOpen("", kHome + "/documents/sub/deep.csv"));
  open.RunWithNothingRejected();
  Expect(LastRead(open) == kHome + "/documents/sub");
}

// Covers: spreadsheet R32: Save is enabled while the name is 1 to 255 bytes,
// not `.` or `..`, with no `/` and no leading dot.
void TestSaveIsEnabledByTheName() {
  const std::vector<std::pair<std::string, bool>> names = {
      {"notes.csv", true},
      {"", false},
      {".", false},
      {"..", false},
      {".hidden", false},
      {"a/b", false},
      {std::string(255, 'n'), true},
      {std::string(256, 'n'), false}};
  for (const auto &[name, enabled] : names) {
    Rig rig;
    Expect(rig.chooser->ShowSave(name, "", ""));
    rig.RunWithNothingRejected();
    Expect(Enabled(rig, "Save") == enabled);
  }
}

// Covers: spreadsheet R32, R53; toolkit-parts R41: Save answers once, after
// the window has gone, with the shown folder and the name as typed.
void TestSaveAnswersTheFolderAndTheNameOnce() {
  Rig rig;
  Expect(rig.chooser->ShowSave("sums.csv", kHome + "/documents/sub", ""));
  rig.Loop().Then([&rig] {
    ClickButton(rig, kWindow, SizeD{.width = 600, .height = 440}, "Save");
  });

  rig.RunWithNothingRejected();

  const std::optional<SaveTarget> target = OnlySave(rig);
  if (!target) {
    Expect(false);
    return;
  }
  Expect(target->folder == kHome + "/documents/sub");
  Expect(target->name == "sums.csv");
  Expect(solibre::toolkit::testing::WindowsDestroyed(rig) == 1);
}

// Covers: spreadsheet R53; toolkit-parts R41: Open is enabled while a document
// row is selected, and presses to open it.
void TestOpenIsEnabledByASelectedDocumentAndOpensIt() {
  Rig rig;
  Expect(rig.chooser->ShowOpen("", ""));
  rig.Loop().Then([&rig] {
    Expect(!Enabled(rig, "Open"));
    ClickOn(rig, "sub");
  });
  rig.Loop().Then([&rig] {
    Expect(!Enabled(rig, "Open"));
    ClickOn(rig, "notes.csv");
  });
  rig.Loop().Then([&rig] {
    Expect(Enabled(rig, "Open"));
    ClickOn(rig, "Open");
  });

  rig.RunWithNothingRejected();

  Expect(rig.answers.opens == std::vector<std::optional<std::string>>{
                                  kHome + "/documents/notes.csv"});
}

// Covers: spreadsheet R53: a click of count 2 on a document in the Open window
// opens it, and one on a folder shows it; a document in the Save window opens
// nothing.
void TestACountOf2OpensADocumentOrShowsAFolder() {
  Rig rig;
  Expect(rig.chooser->ShowOpen("", ""));
  rig.Loop().Then([&rig] { ClickOn(rig, "todo.csv", 2); });
  rig.RunWithNothingRejected();
  Expect(rig.answers.opens == std::vector<std::optional<std::string>>{
                                  kHome + "/documents/todo.csv"});

  Rig folder;
  Expect(folder.chooser->ShowOpen("", ""));
  folder.Loop().Then([&folder] { ClickOn(folder, "sub", 2); });
  folder.Loop().Then([&folder] {
    Expect(LastRead(folder) == kHome + "/documents/sub");
    Expect(TextNode(folder.Loop(), "deep.csv") != 0);
  });
  folder.RunWithNothingRejected();
  Expect(folder.answers.opens.empty());

  Rig save;
  Expect(save.chooser->ShowSave("a.csv", "", ""));
  save.Loop().Then([&save] { ClickOn(save, "todo.csv", 2); });
  save.RunWithNothingRejected();
  Expect(save.answers.opens.empty());
  Expect(save.answers.saves.empty());
}

// Covers: spreadsheet R53; toolkit-parts R41: Cancel, Escape and the close
// button, which Super+W is too, each answer none once, after the window has
// gone.
void TestCancelEscapeAndTheCloseButtonAnswerNone() {
  for (int way = 0; way < 3; ++way) {
    Rig rig;
    Expect(rig.chooser->ShowSave("a.csv", "", ""));
    rig.Loop().Then([&rig, way] {
      if (way == 0) {
        ClickOn(rig, "Cancel");
      } else if (way == 1) {
        PressKey(rig, kWindow, 0xff1b);
      } else {
        PressCloseButton(rig, kWindow);
      }
    });

    rig.RunWithNothingRejected();

    Expect(rig.answers.saves.size() == 1);
    Expect(!rig.answers.saves.front().has_value());
    Expect(solibre::toolkit::testing::WindowsDestroyed(rig) == 1);
  }
}

// Covers: spreadsheet R53; toolkit-parts R41: closing destroys the window and
// answers none once, in the turn after.
void TestClosingAnswersNoneOnceAfterward() {
  Rig rig;
  Expect(rig.chooser->ShowOpen("", ""));
  rig.Loop().Then([&rig] {
    rig.chooser->Close();
    Expect(rig.answers.opens.empty());
  });
  rig.Loop().Then([&rig] { Expect(rig.answers.opens.size() == 1); });

  rig.RunWithNothingRejected();

  Expect(rig.answers.opens ==
         std::vector<std::optional<std::string>>{std::nullopt});
  Expect(solibre::toolkit::testing::WindowsDestroyed(rig) == 1);
}

// Covers: spreadsheet R53: a display that refuses the window gives false for
// either, and leaves none.
void TestADisplayThatRefusesTheWindowGivesFalse() {
  Rig save;
  FillTheDisplayWithWindows(save);
  Expect(!save.chooser->ShowSave("a.csv", "", ""));

  Rig open;
  FillTheDisplayWithWindows(open);
  Expect(!open.chooser->ShowOpen("", ""));
}

// Covers: files-app R31, R14: the windows show the path bar above the list,
// the pinned folders they are given after the places, and no Trash place, no
// Modified column.
void TestTheWindowsShowThePathBarThePinsAndNoTrashOrModifiedColumn() {
  Rig rig({kHome + "/downloads"});
  Expect(rig.chooser->ShowOpen(kHome + "/documents/sub", ""));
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

// A turn in which the worker draws what it is due to and the app's timers
// that fell due run, after `microseconds` of the clock, so the next turn sees
// the change.
void Settle(Rig &rig, std::int64_t microseconds = 1000) {
  rig.Loop().Then([&rig, microseconds] {
    rig.Worker().Output().Advance(microseconds);
    for (int turn = 0; turn < 3 && rig.Worker().Settle(); ++turn) {
    }
    rig.joined.application.Post([] {});
  });
}

// Covers: pinned-folders R39: an open window shows the pinned folders at once
// when they change, and a window that is closed is left alone.
void TestAnOpenWindowFollowsAChangeAndAClosedOneIsForgotten() {
  Rig rig({kHome + "/downloads"});
  Expect(rig.chooser->ShowOpen("", ""));
  rig.Loop().Then([&rig] {
    Expect(ButtonWith(rig.Loop(), "projects") == 0);
    rig.pins.Change({kHome + "/downloads", kHome + "/projects"});
  });
  Settle(rig);
  rig.Loop().Then([&rig] {
    Expect(ButtonWith(rig.Loop(), "projects") != 0);
    Expect(ButtonWith(rig.Loop(), "downloads") != 0);
    rig.chooser->Close();
  });
  Settle(rig);
  std::size_t reads = 0;
  rig.Loop().Then([&rig, &reads] {
    reads = rig.pins.reads;
    rig.pins.Change({kHome + "/downloads"});
  });
  rig.RunWithNothingRejected();
  Expect(rig.pins.reads == reads);
}

// Covers: files-app R31, R16, R17, R41: in the Open window a press of text
// selects the first row that starts with it, and Home and End select the first
// and last row; with Super held a press of text searches nothing, until the
// window loses the focus, which forgets the Super; the Save window, whose name
// field takes the text, does neither. One window serves the whole run, which
// is slow to build.
void TestTheOpenWindowSearchesAndJumpsByKey() {
  namespace worker_if = solibre::display::protocol::worker;
  Rig rig;
  Expect(rig.chooser->ShowOpen("", ""));
  rig.Loop().Then([&rig] {
    Expect(!Enabled(rig, "Open"));
    PressText(rig, "t");
  });
  ThenOpenIsThenPress(rig, true, kHomeKey);
  // The first row is the folder `sub`.
  ThenOpenIsThenPress(rig, false, kEndKey);
  ThenOpenIsThenPress(rig, true, kHomeKey);
  rig.Loop().Then([&rig] {
    Expect(!Enabled(rig, "Open"));
    PressFocused(rig, kSuperKey);
    PressText(rig, "t");
  });
  rig.Loop().Then([&rig] {
    Expect(!Enabled(rig, "Open"));
    Expect(rig.Worker()
               .Core()
               .OnCore(worker_if::Focus{.window = kWindow, .focused = false})
               .has_value());
  });
  rig.Loop().Then([&rig] {
    // The first search has ended by the clock, which would add to it.
    rig.Worker().Output().Advance(2'000'000);
    PressText(rig, "t");
  });
  rig.Loop().Then([&rig] { Expect(Enabled(rig, "Open")); });
  rig.RunWithNothingRejected();

  Rig save;
  Expect(save.chooser->ShowSave("a.csv", "", ""));
  save.Loop().Then([&save] { PressFocused(save, kEndKey); });
  save.Loop().Then([&save] { Expect(Enabled(save, "Save")); });
  save.RunWithNothingRejected();
}

// The fields of the committed scene, the texts they hold, in order.
std::vector<std::string> FieldTexts(const Rig &rig) {
  std::vector<std::string> texts;
  for (const solibre::display::NodeId id : Scene(rig).Ids()) {
    if (const auto *field = std::get_if<solibre::display::FieldProps>(
            &Scene(rig).Find(id)->props)) {
      texts.push_back(field->text);
    }
  }
  return texts;
}

constexpr std::uint32_t kShiftKey = solibre::display::keysym::kShiftLeft;
constexpr std::uint32_t kReturnKey = 0xff0d;
constexpr std::uint32_t kBackSpaceKey = 0xff08;
constexpr std::uint32_t kEscapeKey = 0xff1b;
constexpr std::uint32_t kLeftKey = 0xff51;
constexpr std::uint32_t kUpKey = 0xff52;
constexpr std::uint32_t kRightKey = 0xff53;
constexpr std::uint32_t kDownKey = 0xff54;
const std::string kNoFolderLine = "There's no folder at";
const std::string kTrashLine = "The Trash can't be shown here";

// The release of a key.
void ReleaseKey(Rig &rig, std::uint32_t keysym) {
  namespace worker_if = solibre::display::protocol::worker;
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Key{.window = kWindow,
                                    .keysym = keysym,
                                    .text = "",
                                    .pressed = false})
             .has_value());
}

// Super+Shift+G, as the keyboard sends it, in the focused window.
void PressGoTo(Rig &rig) {
  solibre::toolkit::testing::FocusWindow(rig, kWindow);
  PressKey(rig, kWindow, kSuperKey);
  PressKey(rig, kWindow, kShiftKey);
  PressKey(rig, kWindow, 'G', "G");
  ReleaseKey(rig, 'G');
  ReleaseKey(rig, kShiftKey);
  ReleaseKey(rig, kSuperKey);
}

// Types `text` and presses Enter in the field that has the focus.
void TypeAndEnter(Rig &rig, const std::string &text) {
  for (const char each : text) {
    PressKey(rig, kWindow, static_cast<std::uint32_t>(each),
             std::string(1, each));
  }
  PressKey(rig, kWindow, kReturnKey);
}

// Opens Go to Folder's field, types `text` after what it holds, or in place of
// it when `replace`, presses Enter, and lets the turns that follow pass.
void GoToText(Rig &rig, const std::string &text, bool replace = false) {
  rig.Loop().Then([&rig] { PressGoTo(rig); });
  Settle(rig, 100'000);
  rig.Loop().Then([&rig, text, replace] {
    for (int i = 0; replace && i < 16; ++i) {
      PressKey(rig, kWindow, kBackSpaceKey);
    }
    TypeAndEnter(rig, text);
  });
  Settle(rig, 100'000);
}

// Covers: file-libraries R6: Super+Shift+G in the Open window puts Go to
// Folder's field in the path bar's place, holding the shown folder, focused.
void TestSuperShiftGOpensTheFieldInThePathBarsPlace() {
  Rig rig;
  Expect(rig.chooser->ShowOpen("", ""));
  rig.Loop().Then([&rig] {
    Expect(TextNodeStartingWith(rig, "documents") != 0);
    PressGoTo(rig);
  });
  Settle(rig, 100'000);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig) == std::vector<std::string>{"~/documents"});
    Expect(TextNodeStartingWith(rig, "documents") == 0);
    PressKey(rig, kWindow, 'x', "x");
  });
  Settle(rig, 100'000);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig) == std::vector<std::string>{"~/documentsx"});
  });
  rig.RunWithNothingRejected();
}

// Covers: file-libraries R6: Enter in the field shows the folder it names and
// never presses Open or Save: nothing is answered, and the path bar is back.
void TestEnterShowsTheFolderAndNeverAnswers() {
  for (const bool save : {false, true}) {
    Rig rig;
    Expect(save ? rig.chooser->ShowSave("a.csv", "", "")
                : rig.chooser->ShowOpen("", ""));
    GoToText(rig, "/sub");
    rig.Loop().Then([&rig, save] {
      Expect(LastRead(rig) == kHome + "/documents/sub");
      Expect(rig.answers.opens.empty() && rig.answers.saves.empty());
      Expect(ButtonWith(rig.Loop(), "sub") != 0);
      Expect(FieldTexts(rig) == (save ? std::vector<std::string>{"a.csv"}
                                      : std::vector<std::string>{}));
    });
    rig.RunWithNothingRejected();
  }
}

// Shows a Save window naming `a` and opens Go to Folder's field from the name
// field.
void ShowSaveWithTheFieldOpen(Rig &rig) {
  Expect(rig.chooser->ShowSave("a", "", ""));
  rig.Loop().Then([&rig] { PressGoTo(rig); });
  Settle(rig, 100'000);
}

// Covers: file-libraries R6: Super+Shift+G works while the Save window's name
// field has the focus, and focus returns to the name field after Enter and
// after Escape, so the next key types in it.
void TestTheFieldOpensFromTheNameFieldAndFocusReturnsToIt() {
  Rig rig;
  ShowSaveWithTheFieldOpen(rig);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig) == (std::vector<std::string>{"a", "~/documents"}));
    PressKey(rig, kWindow, kEscapeKey);
  });
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig) == std::vector<std::string>{"a"});
    Expect(rig.answers.saves.empty());
    PressKey(rig, kWindow, 'b', "b");
  });
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig) == std::vector<std::string>{"ab"});
    PressGoTo(rig);
  });
  rig.Loop().Then([&rig] { TypeAndEnter(rig, "/sub"); });
  Settle(rig, 100'000);
  rig.Loop().Then([&rig] { PressKey(rig, kWindow, 'c', "c"); });
  rig.Loop().Then(
      [&rig] { Expect(FieldTexts(rig) == std::vector<std::string>{"abc"}); });
  rig.RunWithNothingRejected();
}

// Covers: file-libraries R6: a refusal shows its line between the list and the
// buttons, the field stays open, and Escape closes only the field, which also
// ends the line; the window answers nothing.
void TestARefusalShowsItsLineAndEscapeClosesOnlyTheField() {
  Rig rig;
  Expect(rig.chooser->ShowOpen("", ""));
  GoToText(rig, "x");
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig).size() == 1);
    // The field held `~/documents`, so the text names `documentsx`.
    Expect(TextNode(rig.Loop(), kNoFolderLine + " " + kHome + "/documentsx") !=
           0);
    Expect(rig.answers.opens.empty());
    PressKey(rig, kWindow, kEscapeKey);
  });
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig).empty());
    Expect(TextNodeStartingWith(rig, kNoFolderLine) == 0);
    Expect(rig.answers.opens.empty());
    Expect(solibre::toolkit::testing::WindowsDestroyed(rig) == 0);
  });
  rig.RunWithNothingRejected();
}

// Covers: file-libraries R6: the line goes at the window's next key, the field
// staying open.
void TestTheLineGoesAtTheNextKey() {
  Rig rig;
  Expect(rig.chooser->ShowOpen("", ""));
  GoToText(rig, "x");
  rig.Loop().Then([&rig] {
    Expect(TextNodeStartingWith(rig, kNoFolderLine) != 0);
    PressKey(rig, kWindow, kDownKey);
  });
  rig.Loop().Then([&rig] {
    Expect(TextNodeStartingWith(rig, kNoFolderLine) == 0);
    Expect(FieldTexts(rig).size() == 1);
  });
  rig.RunWithNothingRejected();
}

// The list of the committed scene, or 0.
solibre::display::NodeId ListNode(const Rig &rig) {
  for (const solibre::display::NodeId id : Scene(rig).Ids()) {
    if (std::holds_alternative<solibre::display::ListProps>(
            Scene(rig).Find(id)->props)) {
      return id;
    }
  }
  return 0;
}

// The height of the list, as laid out in the window.
double ListHeight(Rig &rig) {
  const auto layout =
      rig.Worker().Laid(Scene(rig), SizeD{.width = 600, .height = 440});
  return BoxOf(layout, ListNode(rig)).height;
}

// Covers: file-libraries R6: a refusal's line sits between the list and the
// buttons, makes the list one line shorter, and goes at a click in the list,
// which also closes the field; the list gets its height back.
void TestTheLineSitsBelowTheListAndShortensIt() {
  Rig rig;
  Expect(rig.chooser->ShowOpen("", ""));
  double plain = 0;
  rig.Loop().Then([&rig, &plain] { plain = ListHeight(rig); });
  GoToText(rig, "x");
  rig.Loop().Then([&rig, &plain] {
    const auto layout =
        rig.Worker().Laid(Scene(rig), SizeD{.width = 600, .height = 440});
    const auto list = BoxOf(layout, ListNode(rig));
    const auto line = BoxOf(layout, TextNodeStartingWith(rig, kNoFolderLine));
    const auto open = BoxOf(layout, ButtonWith(rig.Loop(), "Open"));
    Expect(line.y >= list.y + list.height);
    Expect(line.y + line.height <= open.y);
    // The line sits one column gap below the list and one above the buttons,
    // and the list gave up the line and a gap of the column, no more.
    const double gap = open.y - (line.y + line.height);
    Expect(std::abs(line.y - (list.y + list.height) - gap) < 0.01);
    const double shrink = plain - list.height;
    Expect(shrink >= line.height + gap);
    Expect(shrink <= line.height + 2 * gap);
    ClickOn(rig, "sub");
  });
  Settle(rig, 100'000);
  rig.Loop().Then([&rig, &plain] {
    Expect(TextNodeStartingWith(rig, kNoFolderLine) == 0);
    Expect(FieldTexts(rig).empty());
    Expect(ListHeight(rig) == plain);
  });
  rig.RunWithNothingRejected();
}

// Covers: file-libraries R6; files-whole-filesystem R2, R7: a path outside the
// home folder, and text that is no path, are refused with the windows' own
// line.
void TestAPathOutsideTheHomeFolderIsRefusedWithTheWindowsLine() {
  for (const std::string text : {"/etc", "/system", "foo"}) {
    Rig rig;
    Expect(rig.chooser->ShowOpen("", ""));
    GoToText(rig, text, true);
    rig.Loop().Then([&rig] {
      Expect(TextNode(rig.Loop(),
                      "Only folders in your home folder can be shown") != 0);
      Expect(FieldTexts(rig).size() == 1);
    });
    rig.RunWithNothingRejected();
  }
}

// Covers: files-whole-filesystem R2: the windows' sidebar has no Computer, and
// no pinned folder outside the home folder.
void TestTheWindowsHaveNoComputerAndNoPinOutsideTheHomeFolder() {
  Rig rig({"/data", kHome + "/downloads"});
  Expect(rig.chooser->ShowOpen("", ""));
  rig.RunWithNothingRejected();
  Expect(ButtonWith(rig.Loop(), "Computer") == 0);
  Expect(ButtonWith(rig.Loop(), "data") == 0);
  Expect(ButtonWith(rig.Loop(), "downloads") != 0);
}

// Covers: file-libraries R6: a click on a row or on a sidebar button closes
// Go to Folder's field and brings the path bar back, as in Files.
void TestAClickOnARowOrASidebarButtonClosesTheField() {
  for (const bool row : {true, false}) {
    Rig rig;
    Expect(rig.chooser->ShowOpen("", ""));
    rig.Loop().Then([&rig] { PressGoTo(rig); });
    Settle(rig, 100'000);
    rig.Loop().Then([&rig, row] {
      Expect(FieldTexts(rig).size() == 1);
      if (row) {
        ClickOn(rig, "sub");
      } else {
        ClickButton(rig, kWindow, SizeD{.width = 600, .height = 440}, "Videos");
      }
    });
    Settle(rig, 100'000);
    rig.Loop().Then([&rig, row] {
      Expect(FieldTexts(rig).empty());
      Expect(ButtonWith(rig.Loop(), "Home") != 0);
      // A row click selects, and a sidebar click shows another folder.
      Expect((LastRead(rig) == kHome + "/documents") == row);
    });
    rig.RunWithNothingRejected();
  }
}

// Covers: file-libraries R6: in the Save window, a click on a row or Tab closes
// the field and the window does not take the focus back to the name field: the
// click or Tab puts it elsewhere, so the key typed after it doesn't reach the
// name.
void TestAClickOrTabClosingTheFieldDoesNotTakeTheFocusBack() {
  for (const bool click : {true, false}) {
    Rig rig;
    ShowSaveWithTheFieldOpen(rig);
    rig.Loop().Then([&rig, click] {
      Expect(FieldTexts(rig).size() == 2);
      if (click) {
        ClickOn(rig, "sub");
      } else {
        PressKey(rig, kWindow, solibre::display::keysym::kTab);
      }
    });
    Settle(rig, 100'000);
    rig.Loop().Then([&rig] {
      Expect(FieldTexts(rig) == std::vector<std::string>{"a"});
      PressKey(rig, kWindow, 'b', "b");
    });
    Settle(rig, 100'000);
    rig.Loop().Then(
        [&rig] { Expect(FieldTexts(rig) == std::vector<std::string>{"a"}); });
    rig.RunWithNothingRejected();
  }
}

// Covers: file-libraries R6: the windows show no folder at or below the Trash
// by any route: Go to Folder refuses it with its line, and the `trash` row of
// the `library` folder is left out.
void TestNoFolderAtOrBelowTheTrashIsShown() {
  Rig rig;
  Expect(rig.chooser->ShowOpen(kHome + "/library", ""));
  rig.Loop().Then([&rig] {
    Expect(TextNode(rig.Loop(), "settings.csv") != 0);
    Expect(TextNode(rig.Loop(), "trash") == 0);
  });
  GoToText(rig, "~/library/trash/items", true);
  rig.Loop().Then([&rig] {
    Expect(TextNodeStartingWith(rig, kTrashLine) != 0);
    Expect(LastRead(rig) != kHome + "/library/trash/items");
  });
  rig.RunWithNothingRejected();
}

// Covers: file-libraries R6: a hidden folder is shown, and the Save window
// saves into it.
void TestAHiddenFolderIsShownAndSavedInto() {
  Rig rig;
  Expect(rig.chooser->ShowSave("n.csv", "", ""));
  GoToText(rig, "~/.notes", true);
  rig.Loop().Then([&rig] {
    Expect(TextNode(rig.Loop(), "a.csv") != 0);
    Expect(TextNode(rig.Loop(), ".hidden.csv") == 0);
    // Enter answered nothing: the window is still there.
    Expect(rig.Loop().Mirror().Committed(kWindow) != nullptr);
    Expect(rig.answers.saves.empty());
    ClickButton(rig, kWindow, SizeD{.width = 600, .height = 440}, "Save");
  });
  rig.RunWithNothingRejected();
  const std::optional<SaveTarget> saved = OnlySave(rig);
  Expect(saved.has_value());
  if (saved) {
    Expect(saved->folder == kHome + "/.notes");
  }
}

// Covers: file-libraries R5, R6; files-whole-filesystem R2, R7: Super+Left,
// Super+Right and Super+Up stay the name field's: they move nothing in the
// folders, and the windows have no Back, Forward or Enclosing Folder.
void TestSuperLeftRightAndUpStayTheNameFields() {
  Rig rig;
  Expect(rig.chooser->ShowSave("abc", kHome + "/documents/sub", ""));
  rig.Loop().Then([&rig] {
    solibre::toolkit::testing::FocusWindow(rig, kWindow);
    PressKey(rig, kWindow, kSuperKey);
    PressKey(rig, kWindow, kLeftKey);
    PressKey(rig, kWindow, kRightKey);
    PressKey(rig, kWindow, kUpKey);
    ReleaseKey(rig, kSuperKey);
  });
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig) == std::vector<std::string>{"abc"});
    Expect(LastRead(rig) == kHome + "/documents/sub");
  });
  rig.RunWithNothingRejected();

  // The Open window has a step of history to go back to, and does not.
  Rig open;
  Expect(open.chooser->ShowOpen("", ""));
  open.Loop().Then([&open] { ClickOn(open, "sub", 2); });
  open.Loop().Then([&open] {
    Expect(LastRead(open) == kHome + "/documents/sub");
    solibre::toolkit::testing::FocusWindow(open, kWindow);
    PressKey(open, kWindow, kSuperKey);
    PressKey(open, kWindow, kLeftKey);
    PressKey(open, kWindow, kUpKey);
    ReleaseKey(open, kSuperKey);
  });
  open.Loop().Then(
      [&open] { Expect(LastRead(open) == kHome + "/documents/sub"); });
  open.RunWithNothingRejected();
}

// Covers: file-libraries R5: with no pins port the sidebar shows no pinned
// folders.
void TestNoPinsPortGivesNoPinnedFolders() {
  Rig rig({kHome + "/projects"}, false);
  Expect(rig.chooser->ShowOpen("", ""));
  rig.RunWithNothingRejected();
  Expect(ButtonWith(rig.Loop(), "Videos") != 0);
  Expect(ButtonWith(rig.Loop(), "projects") == 0);
}

// Gives `rig` the folders and icons of Text Editor's documents, which the
// references show.
void PutTextFiles(Rig &rig) {
  AddKindIcon(rig.Loop().IconFiles(), "text");
  rig.folders.Set(
      kHome + "/documents",
      {Folder("sub"), Document("notes.txt", 12), Document("todo.md", 40)});
  rig.folders.Set(kHome + "/documents/sub", {Document("deep.txt", 3)});
  rig.folders.Set(kHome + "/downloads", {Document("fetched.txt", 9)});
}

// Covers: text-editor R25, R26, Save and Open windows: the windows look as
// their references do.
void TestTheWindowsMatchTheirReferences() {
  Rig save;
  PutTextFiles(save);
  Expect(save.chooser->ShowSave("notes.txt", "", ""));
  save.RunWithNothingRejected();
  Expect(MatchesReference("save-window", save.Worker().Frame(kWindow)));

  Rig open;
  PutTextFiles(open);
  Expect(open.chooser->ShowOpen("", ""));
  open.Loop().Then([&open] { ClickOn(open, "notes.txt"); });
  open.RunWithNothingRejected();
  Expect(MatchesReference("open-window", open.Worker().Frame(kWindow)));
}

}  // namespace
// NOLINTEND(misc-include-cleaner)
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheSaveWindowIsAsTheSpecSays();
  TestTheOpenWindowHasNoNameRow();
  TestTheListBeginsWhereTheSpecSays();
  TestSaveIsEnabledByTheName();
  TestSaveAnswersTheFolderAndTheNameOnce();
  TestOpenIsEnabledByASelectedDocumentAndOpensIt();
  TestACountOf2OpensADocumentOrShowsAFolder();
  TestCancelEscapeAndTheCloseButtonAnswerNone();
  TestClosingAnswersNoneOnceAfterward();
  TestADisplayThatRefusesTheWindowGivesFalse();
  TestTheWindowsShowThePathBarThePinsAndNoTrashOrModifiedColumn();
  TestAnOpenWindowFollowsAChangeAndAClosedOneIsForgotten();
  TestTheOpenWindowSearchesAndJumpsByKey();
  TestSuperShiftGOpensTheFieldInThePathBarsPlace();
  TestEnterShowsTheFolderAndNeverAnswers();
  TestTheFieldOpensFromTheNameFieldAndFocusReturnsToIt();
  TestARefusalShowsItsLineAndEscapeClosesOnlyTheField();
  TestTheLineGoesAtTheNextKey();
  TestTheLineSitsBelowTheListAndShortensIt();
  TestAPathOutsideTheHomeFolderIsRefusedWithTheWindowsLine();
  TestTheWindowsHaveNoComputerAndNoPinOutsideTheHomeFolder();
  TestAClickOnARowOrASidebarButtonClosesTheField();
  TestAClickOrTabClosingTheFieldDoesNotTakeTheFocusBack();
  TestNoFolderAtOrBelowTheTrashIsShown();
  TestAHiddenFolderIsShownAndSavedInto();
  TestSuperLeftRightAndUpStayTheNameFields();
  TestNoPinsPortGivesNoPinnedFolders();
  TestTheWindowsMatchTheirReferences();
  return check_status();
}
