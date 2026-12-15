// Covers: desktop R53
//
// Files as an app over the whole scene worker: its `File` menu, the windows it
// opens at its start, on `New Window` and on `reopen`, up to 8, the window
// `Close Window` closes, and the states of the two items.
#include "files_main.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../core/fakes.h"
#include "browse/core/files_ports.h"
#include "browse/core/listing.h"
#include "browse/core/places.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "core/system_ports.h"
#include "fakes.h"
#include "protocol/app.h"
#include "protocol/worker.h"

// The numbers are window ids and counts.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
namespace fakes = solibre::files::fakes;
using solibre::display::FieldProps;
using solibre::display::NodeId;
using solibre::display::SizeD;
using solibre::display::Tree;
using solibre::files::FilesMain;
using solibre::files::Kind;
using solibre::files::PlacesOf;
using solibre::files::Ports;
using solibre::files::WindowRecord;
using solibre::files::testing::Document;
using solibre::files::testing::FakeClock;
using solibre::files::testing::FakeFolders;
using solibre::files::testing::FakePins;
using solibre::files::testing::Folder;
using solibre::files::testing::kHome;
using solibre::testing::Expect;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::StageOptions;

// The store of the windows' records, holding the ones that were remembered.
class Remembered final : public solibre::files::WindowStore {
 public:
  explicit Remembered(std::vector<WindowRecord> held)
      : records_(std::move(held)) {}
  std::vector<WindowRecord> Load() override { return records_; }
  void Store(std::vector<WindowRecord> stored) override {
    records_ = std::move(stored);
  }
  [[nodiscard]] const std::vector<WindowRecord> &Records() const {
    return records_;
  }

 private:
  std::vector<WindowRecord> records_;
};

// Files over a worker, started.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
  // `arrange` sets the folders, the disk, the pins and the records before
  // Files starts.
  explicit Rig(const std::function<void(Rig &)> &arrange = {},
               std::vector<WindowRecord> remembered = {})
      : JoinedRig(StageOptions{
            1, false, "/system/current/applications/files.app", 1280, 720}),
        windows(std::move(remembered)),
        files(joined.application,
              Ports{.folders = folders,
                    .clock = clock,
                    .files = disk,
                    .records = records,
                    .pins = pins,
                    .windows = windows,
                    .places = PlacesOf(kHome)},
              [this] {
                ++pumped;
                return true;
              },
              {}) {
    folders.Set(kHome, {});
    disk.AddFolders(kHome + "/library");
    if (arrange) {
      arrange(*this);
    }
    Expect(files.Start());
  }

  FakeFolders folders;
  FakeClock clock;
  fakes::FileSystem disk;
  fakes::TrashRecords records;
  FakePins pins;
  Remembered windows;
  int pumped = 0;
  FilesMain files;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// The windows the toolkit made, by id, and those it destroyed.
std::vector<std::uint32_t> Made(const Rig &rig) {
  std::vector<std::uint32_t> made;
  for (const auto &message : rig.Loop().Sent()) {
    if (const auto *create = std::get_if<app::CreateWindow>(&message)) {
      made.push_back(create->window);
    }
  }
  return made;
}

std::size_t Destroyed(const Rig &rig, std::uint32_t window) {
  std::size_t count = 0;
  for (const auto &message : rig.Loop().Sent()) {
    const auto *destroy = std::get_if<app::DestroyWindow>(&message);
    count += destroy != nullptr && destroy->window == window ? 1 : 0;
  }
  return count;
}

// The menu of that title as the toolkit last sent it.
std::optional<app::SetMenu> MenuNamed(const Rig &rig,
                                      const std::string &title) {
  std::optional<app::SetMenu> found;
  for (const auto &message : rig.Loop().Sent()) {
    if (const auto *menu = std::get_if<app::SetMenu>(&message)) {
      if (menu->title == title) {
        found = *menu;
      }
    }
  }
  return found;
}

// The item of that title in the last of the four menus that has one.
std::optional<app::MenuItem> ItemNamed(const Rig &rig,
                                       const std::string &title) {
  for (const char *menu : {"File", "Edit", "View", "Go"}) {
    for (const auto &item :
         MenuNamed(rig, menu).value_or(app::SetMenu{}).items) {
      if (item.title == title) {
        return item;
      }
    }
  }
  return std::nullopt;
}

// The id of the item of that title, which is 0 when no menu has one.
std::uint32_t ItemId(const Rig &rig, const std::string &title) {
  return ItemNamed(rig, title).value_or(app::MenuItem{}).item;
}

bool ItemEnabled(const Rig &rig, const std::string &title) {
  return ItemNamed(rig, title).value_or(app::MenuItem{}).enabled;
}

void Pick(Rig &rig, const std::string &title) {
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Picked{ItemId(rig, title)})
             .has_value());
}

void Focus(Rig &rig, std::uint32_t window) {
  Expect(
      rig.Worker().Core().OnCore(worker_if::Focus{window, true}).has_value());
}

// Gives `window` the focus in one turn, and picks `Close Window` in the next.
void FocusThenCloseWindow(Rig &rig, std::uint32_t window) {
  rig.Loop().Then([&rig, window] { Focus(rig, window); });
  rig.Loop().Then([&rig] { Pick(rig, "Close Window"); });
}

void Reopen(Rig &rig) {
  Expect(rig.Worker().Core().OnCore(worker_if::Reopen{}).has_value());
}

// The titles and shortcuts of a menu's items in order, a separator as `-`.
std::vector<std::string> ItemsOf(const Rig &rig, const std::string &menu) {
  std::vector<std::string> items;
  for (const auto &item : MenuNamed(rig, menu).value_or(app::SetMenu{}).items) {
    items.push_back(item.title.empty() ? "-"
                                       : item.title + "|" + item.shortcut);
  }
  return items;
}

// Covers: desktop R53, files-app R32, Menus: Files opens one window at its
// start, and its four menus hold the items of the Menus table, with the
// shortcuts that are letters and none for the keys that aren't.
void TestFilesOpensAWindowAndHasTheFourMenusOfTheMenusTable() {
  Rig rig;
  Expect(rig.Run() == 1);

  Expect(Made(rig) == std::vector<std::uint32_t>{1});
  Expect(ItemsOf(rig, "File") ==
         (std::vector<std::string>{
             "New Window|Super+N", "New Folder|Super+Shift+N", "Open|Super+O",
             "Close Window|", "-", "Properties|Super+I", "Rename|",
             "Duplicate|Super+D", "-", "Move to Trash|", "Put Back|",
             "Empty Trash\xE2\x80\xA6|", "-", "Add to Sidebar|",
             "Remove from Sidebar|"}));
  Expect(ItemsOf(rig, "Edit") == std::vector<std::string>{"Undo|Super+Z"});
  Expect(ItemsOf(rig, "View") ==
         (std::vector<std::string>{"Show Hidden Files|", "Filter|Super+F"}));
  Expect(ItemsOf(rig, "Go") ==
         (std::vector<std::string>{"Back|", "Forward|",
                                   "Go to Folder\xE2\x80\xA6|Super+Shift+G"}));
  Expect(ItemEnabled(rig, "New Window") && ItemEnabled(rig, "Close Window"));
  Expect(ItemEnabled(rig, "New Folder") && ItemEnabled(rig, "Properties"));
  Expect(!ItemEnabled(rig, "Rename") && !ItemEnabled(rig, "Undo"));
  Expect(!ItemEnabled(rig, "Empty Trash\xE2\x80\xA6"));
  Expect(!ItemEnabled(rig, "Back") && !ItemEnabled(rig, "Forward"));
  Expect(rig.Loop().Rejected().empty());
}

// Covers: desktop R53: `New Window` opens another window and is never
// disabled, past the 8 the display once allowed.
void TestNewWindowOpensAnotherAndIsNeverDisabled() {
  Rig rig;
  for (int each = 0; each < 10; ++each) {
    rig.Loop().Then([&rig] { Pick(rig, "New Window"); });
  }
  Expect(rig.Run() == 1);

  Expect(Made(rig).size() == 11);
  Expect(ItemEnabled(rig, "New Window") && ItemEnabled(rig, "Close Window"));
  Expect(rig.Loop().Rejected().empty());
}

// Covers: desktop R53, Assumptions (user decision): a window the display
// refuses, here the 175th of 800 by 480 units, past its 64 Mi device pixels,
// opens nothing, and Files carries on: its windows
// are unaffected, a closed one makes room and `reopen` is refused alike.
void TestAWindowTheDisplayRefusesOpensNothingAndFilesCarriesOn() {
  // 64 Mi device pixels hold 174 windows of 800 by 480.
  constexpr int kLimit = 174;
  Rig rig;
  // One window a turn, as a user opens them: a window a failed content
  // build leaves is closed, so a turn that opens many fails the later ones.
  for (int each = 1; each < kLimit; ++each) {
    rig.Loop().Then([&rig] { Pick(rig, "New Window"); });
  }
  rig.Loop().Then([&rig] {
    Expect(Made(rig).size() == kLimit);
    Pick(rig, "New Window");
    Reopen(rig);
  });
  rig.Loop().Then([&rig] {
    Expect(Made(rig).size() == kLimit);
    Expect(ItemEnabled(rig, "New Window"));
    Pick(rig, "Close Window");
  });
  rig.Loop().Then([&rig] { Pick(rig, "New Window"); });
  Expect(rig.Run() == 1);

  Expect(Made(rig).size() == kLimit + 1);
  Expect(rig.Loop().Rejected().empty());
}

// Covers: desktop R53: `Close Window` closes the window that last had the
// keyboard focus, and is disabled once Files has no window.
void TestCloseWindowClosesTheWindowThatLastHadTheFocus() {
  Rig rig;
  rig.Loop().Then([&rig] { Pick(rig, "New Window"); });
  FocusThenCloseWindow(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(Destroyed(rig, 1) == 1 && Destroyed(rig, 2) == 0);
    Expect(ItemEnabled(rig, "Close Window"));
    Pick(rig, "Close Window");
  });
  rig.Loop().Then([&rig] {
    Expect(Destroyed(rig, 2) == 1);
    Expect(!ItemEnabled(rig, "Close Window"));
    Expect(ItemEnabled(rig, "New Window"));
  });
  rig.RunWithNothingRejected();
}

// Covers: desktop R53: a window closed by its close button is forgotten, so
// `Close Window` goes on to the next that had the focus, and is disabled once
// Files has none.
void TestAWindowClosedByItsButtonIsForgotten() {
  Rig rig;
  rig.Loop().Then([&rig] { Pick(rig, "New Window"); });
  rig.Loop().Then([&rig] { Pick(rig, "New Window"); });
  rig.Loop().Then([&rig] {
    Expect(rig.Worker().Core().OnCore(worker_if::Close{3}).has_value());
  });
  FocusThenCloseWindow(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(Destroyed(rig, 1) == 1 && Destroyed(rig, 2) == 0);
    Focus(rig, 2);
  });
  rig.Loop().Then([&rig] { Pick(rig, "Close Window"); });
  rig.Loop().Then([&rig] {
    Expect(Destroyed(rig, 2) == 1);
    Expect(!ItemEnabled(rig, "Close Window"));
  });
  rig.RunWithNothingRejected();
}

// Covers: desktop R53, Assumptions (user decision): `reopen` always opens a
// window on the home folder, whether Files has some open or none.
void TestReopenAlwaysOpensAWindow() {
  Rig rig;
  rig.Loop().Then([&rig] { Reopen(rig); });
  rig.Loop().Then([&rig] { Reopen(rig); });
  rig.Loop().Then([&rig] { Reopen(rig); });
  Expect(rig.Run() == 1);

  Expect(Made(rig).size() == 4);
  Expect(rig.folders.reads.size() == 4);
  Expect(rig.Loop().Rejected().empty());
}

constexpr std::uint32_t kDown = 0xff54;
constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kEscape = 0xff1b;
constexpr std::uint32_t kBackSpace = 0xff08;
constexpr std::uint32_t kF2 = 0xffbf;
constexpr std::uint32_t kSuperL = 0xffeb;
constexpr std::uint32_t kLetterX = 0x78;
constexpr std::uint32_t kSlash = 0x2f;

const std::string kItems = kHome + "/library/trash/items";

void PressKey(Rig &rig, std::uint32_t window, std::uint32_t keysym,
              const std::string &text = "") {
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Key{window, keysym, text, true})
             .has_value());
}

void ReleaseKey(Rig &rig, std::uint32_t window, std::uint32_t keysym) {
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Key{window, keysym, "", false})
             .has_value());
}

// Lets `milliseconds` pass, so the timers of the app fall due.
void Wait(Rig &rig, std::int64_t milliseconds) {
  rig.Loop().Then([&rig, milliseconds] {
    rig.Worker().Output().Advance(milliseconds * 1000);
    // The worker draws what it is due to, so its frame shows the change.
    for (int turn = 0; turn < 3 && rig.Worker().Settle(); ++turn) {
    }
    // A turn of the app, in which the timers that fell due run.
    rig.joined.application.Post([] {});
  });
}

const Tree &SceneOf(const Rig &rig, std::uint32_t window) {
  return rig.Loop().Mirror().Committed(window)->tree;
}

// The texts of the fields of the window, in the order they were made.
std::vector<std::string> FieldTexts(const Rig &rig, std::uint32_t window) {
  std::vector<std::string> texts;
  const Tree &scene = SceneOf(rig, window);
  for (const NodeId id : scene.Ids()) {
    if (const auto *field = std::get_if<FieldProps>(&scene.Find(id)->props)) {
      texts.push_back(field->text);
    }
  }
  return texts;
}

// The node of the first text that satisfies `matches`, or 0.
NodeId TextNodeWhere(const Rig &rig, std::uint32_t window,
                     const std::function<bool(const std::string &)> &matches) {
  const Tree &scene = SceneOf(rig, window);
  for (const NodeId id : scene.Ids()) {
    if (const auto *text =
            std::get_if<solibre::display::TextProps>(&scene.Find(id)->props)) {
      if (matches(text->text)) {
        return id;
      }
    }
  }
  return 0;
}

bool HasText(const Rig &rig, std::uint32_t window, const std::string &text) {
  return TextNodeWhere(rig, window, [&text](const std::string &each) {
           return each == text;
         }) != 0;
}

// A click on the button that holds `text`, in a window of `size` units.
void ClickButtonHolding(Rig &rig, std::uint32_t window, const std::string &text,
                        SizeD size) {
  NodeId node = TextNodeWhere(
      rig, window, [&text](const std::string &each) { return each == text; });
  Expect(node != 0);
  const Tree &scene = SceneOf(rig, window);
  while (node != 0 && !std::holds_alternative<solibre::display::ButtonProps>(
                          scene.Find(node)->props)) {
    node = scene.Find(node)->parent;
  }
  Expect(node != 0);
  const auto layout = rig.Worker().Laid(scene, size);
  solibre::toolkit::testing::Click(
      rig.Worker(), solibre::toolkit::testing::BoxOf(layout, node), window);
}

std::string TitleOf(const Rig &rig, std::uint32_t window) {
  std::string title;
  for (const auto &message : rig.Loop().Sent()) {
    const auto *made = std::get_if<app::CreateWindow>(&message);
    const auto *set = std::get_if<app::SetTitle>(&message);
    if (made != nullptr && made->window == window) {
      title = made->title;
    }
    if (set != nullptr && set->window == window) {
      title = set->title;
    }
  }
  return title;
}

// F2 on the selected row, and the time for the field to be built and focused.
void StartRenaming(Rig &rig) {
  rig.Loop().Then([&rig] { PressKey(rig, 1, kF2); });
  Wait(rig, 100);
  Wait(rig, 100);
}

// Go to Folder… from the menu, and the time for its field to be focused.
void OpenGoToField(Rig &rig) {
  rig.Loop().Then([&rig] { Pick(rig, "Go to Folder\xE2\x80\xA6"); });
  Wait(rig, 1);
  Wait(rig, 100);
}

// Expects the window to be titled `title` and to hold the toolbar's filter
// field and `fields` less one more.
void ExpectFieldsAndTitle(Rig &rig, std::size_t fields,
                          const std::string &title) {
  rig.Loop().Then([&rig, fields, title] {
    Expect(TitleOf(rig, 1) == title);
    Expect(FieldTexts(rig, 1).size() == fields);
  });
}

// Whether Files made one window besides its first, of that title.
bool ShowsSmallWindow(const Rig &rig, const std::string &title) {
  return Made(rig) == std::vector<std::uint32_t>{1, 2} &&
         TitleOf(rig, 2) == title;
}

// A document `a.txt` of 5 bytes in the home folder, on the disk and listed.
void ArrangeNotes(Rig &rig) {
  rig.folders.Set(kHome, {Document("a.txt", 5)});
  rig.disk.Add(kHome + "/a.txt", Kind::kDocument, 5);
}

// The window has the focus and its first row is selected.
void FocusAndSelectTheFirstRow(Rig &rig) {
  rig.Loop().Then([&rig] {
    Focus(rig, 1);
    PressKey(rig, 1, kDown);
  });
  Wait(rig, 1);
}

// Covers: files-app R4, R6, R37: F2 puts a field holding the name in the
// selected row, focused; Enter with a valid name renames the entry.
void TestF2StartsARenameAndEnterRenamesTheEntry() {
  Rig rig(ArrangeNotes);
  FocusAndSelectTheFirstRow(rig);
  StartRenaming(rig);
  rig.Loop().Then([&rig] {
    Expect((FieldTexts(rig, 1) == std::vector<std::string>{"", "a.txt"}));
    PressKey(rig, 1, kLetterX, "x");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { PressKey(rig, 1, kReturn); });
  Wait(rig, 1);
  Wait(rig, 100);
  rig.Loop().Then([&rig] {
    Expect(rig.disk.Has(kHome + "/a.txtx") && !rig.disk.Has(kHome + "/a.txt"));
    Expect(ItemEnabled(rig, "Undo Rename"));
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R5, R6: an edit to a name that breaks a rule shows its
// message in the status bar, and Escape closes the field and restores the
// status text, renaming nothing.
void TestABadNameShowsItsMessageAndEscapeClosesTheField() {
  Rig rig(ArrangeNotes);
  FocusAndSelectTheFirstRow(rig);
  StartRenaming(rig);
  rig.Loop().Then([&rig] { PressKey(rig, 1, kSlash, "/"); });
  rig.Loop().Then([&rig] {
    Expect(HasText(rig, 1, "A name can't contain /"));
    PressKey(rig, 1, kReturn);
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig, 1).size() == 2);
    PressKey(rig, 1, kEscape);
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig, 1).size() == 1);
    Expect(!HasText(rig, 1, "A name can't contain /"));
    Expect(HasText(rig, 1, "1 item, 5 bytes \xE2\x80\x94 a.txt, 5 bytes"));
    Expect(rig.disk.Has(kHome + "/a.txt"));
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R3, R4: New Folder makes the folder, selects it and puts
// the rename field on it.
void TestNewFolderMakesTheFolderAndStartsItsRename() {
  Rig rig(
      [](Rig &made) { made.folders.Set(kHome, {Folder("untitled folder")}); });
  rig.Loop().Then([&rig] {
    Focus(rig, 1);
    Pick(rig, "New Folder");
  });
  Wait(rig, 1);
  Wait(rig, 100);
  Wait(rig, 100);
  Wait(rig, 100);
  Wait(rig, 100);
  rig.Loop().Then([&rig] {
    Expect(rig.disk.Has(kHome + "/untitled folder"));
    Expect((FieldTexts(rig, 1) ==
            std::vector<std::string>{"", "untitled folder"}));
    Expect(ItemEnabled(rig, "Undo New Folder"));
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R7, R12, R13, R41: Super and BackSpace move the selected
// entry to the Trash, the Edit menu then undoes it, and Undo puts it back.
void TestSuperBackSpaceMovesToTheTrashAndUndoPutsItBack() {
  Rig rig(ArrangeNotes);
  FocusAndSelectTheFirstRow(rig);
  rig.Loop().Then([&rig] {
    PressKey(rig, 1, kSuperL);
    PressKey(rig, 1, kBackSpace);
    ReleaseKey(rig, 1, kBackSpace);
    ReleaseKey(rig, 1, kSuperL);
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(!rig.disk.Has(kHome + "/a.txt") && rig.disk.Has(kItems + "/a.txt"));
    Expect(ItemEnabled(rig, "Undo Move to Trash"));
    Expect(ItemEnabled(rig, "Empty Trash\xE2\x80\xA6"));
    Pick(rig, "Undo Move to Trash");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(rig.disk.Has(kHome + "/a.txt") && !rig.disk.Has(kItems + "/a.txt"));
    Expect(!ItemEnabled(rig, "Undo"));
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R19, R20: Add to Sidebar pins the selected folder and
// every window's sidebar shows it; Remove from Sidebar unpins it.
void TestAddToSidebarPinsTheSelectedFolderAndRemoveUnpinsIt() {
  Rig rig([](Rig &made) {
    made.folders.Set(kHome, {Folder("docs")});
    made.disk.AddFolders(kHome + "/docs");
  });
  FocusAndSelectTheFirstRow(rig);
  rig.Loop().Then([&rig] {
    Expect(ItemEnabled(rig, "Add to Sidebar"));
    Expect(!ItemEnabled(rig, "Remove from Sidebar"));
    Pick(rig, "Add to Sidebar");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(rig.pins.pinned == std::vector<std::string>{kHome + "/docs"});
    Expect(!ItemEnabled(rig, "Add to Sidebar"));
    Expect(ItemEnabled(rig, "Remove from Sidebar"));
    Pick(rig, "Remove from Sidebar");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { Expect(rig.pins.pinned.empty()); });
  rig.RunWithNothingRejected();
}

// Covers: files-app R28: Properties shows a 400 by 220 window titled for the
// entry, asking again raises it, and Escape closes it.
void TestPropertiesShowsOneWindowPerEntryAndEscapeClosesIt() {
  Rig rig(ArrangeNotes);
  FocusAndSelectTheFirstRow(rig);
  rig.Loop().Then([&rig] { Pick(rig, "Properties"); });
  rig.Loop().Then([&rig] {
    Expect(ShowsSmallWindow(rig, "a.txt Properties"));
    Expect(HasText(rig, 2, kHome + "/a.txt"));
    Focus(rig, 1);
    Pick(rig, "Properties");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect((Made(rig) == std::vector<std::uint32_t>{1, 2}));
    PressKey(rig, 2, kEscape);
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { Expect(Destroyed(rig, 2) == 1); });
  rig.RunWithNothingRejected();
}

// Covers: files-app R10: Empty Trash… shows the question window, and its
// `Empty Trash` button empties the Trash as it is then and closes it.
void TestEmptyTrashAsksAndItsButtonEmptiesTheTrash() {
  Rig rig([](Rig &made) {
    made.disk.AddFolders(kItems);
    made.disk.Add(kItems + "/x", Kind::kDocument, 1);
  });
  rig.Loop().Then([&rig] {
    Focus(rig, 1);
    Pick(rig, "Empty Trash\xE2\x80\xA6");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(ShowsSmallWindow(rig, "Files"));
    Expect(HasText(rig, 2,
                   "Delete the 1 item in the Trash for good? This can't be "
                   "undone."));
    ClickButtonHolding(rig, 2, "Empty Trash", SizeD{420, 160});
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(!rig.disk.Has(kItems + "/x"));
    Expect(Destroyed(rig, 2) == 1);
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R29: Files opens a window for each remembered window, on
// its folder, and the record follows a change, which the config is pumped for.
void TestRememberedWindowsOpenAndTheirChangesAreRecorded() {
  Rig rig(
      [](Rig &made) {
        made.disk.AddFolders(kHome + "/documents");
        made.folders.Set(kHome + "/documents", {});
      },
      {{.folder = kHome + "/documents",
        .column = solibre::files::Column::kSize,
        .descending = true,
        .hidden = false},
       {.folder = kHome}});
  rig.Loop().Then([&rig] {
    Expect((Made(rig) == std::vector<std::uint32_t>{1, 2}));
    Expect(TitleOf(rig, 1) == "Documents" && TitleOf(rig, 2) == "Home");
    Expect(rig.pumped == 0);
    Focus(rig, 1);
    Pick(rig, "Show Hidden Files");
  });
  Wait(rig, 1);
  Wait(rig, 150);
  rig.Loop().Then([&rig] {
    Expect(rig.windows.Records().size() == 2 &&
           rig.windows.Records().at(0).hidden);
    Expect(rig.windows.Records().at(0).descending);
    Expect(rig.pumped >= 1);
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R45, R18: Open opens the selected folder, and Back and
// Forward go through the history.
void TestOpenShowsTheSelectedFolderAndBackReturns() {
  Rig rig([](Rig &made) {
    made.folders.Set(kHome, {Folder("docs")});
    made.folders.Set(kHome + "/docs", {});
    made.disk.AddFolders(kHome + "/docs");
  });
  FocusAndSelectTheFirstRow(rig);
  rig.Loop().Then([&rig] { Pick(rig, "Open"); });
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 1) == "docs");
    Expect(ItemEnabled(rig, "Back") && !ItemEnabled(rig, "Forward"));
    Pick(rig, "Back");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 1) == "Home");
    Pick(rig, "Forward");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 1) == "docs"); });
  rig.RunWithNothingRejected();
}

// Covers: files-app R15: Go to Folder… puts a field holding `~` in the path
// bar's place; Enter shows the folder typed, and a path outside the home
// folder gives its message and leaves the field open.
void TestGoToFolderShowsTheFolderTypedAndRefusesAnotherOne() {
  Rig rig([](Rig &made) {
    made.folders.Set(kHome + "/docs", {});
    made.disk.AddFolders(kHome + "/docs");
  });
  rig.Loop().Then([&rig] { Focus(rig, 1); });
  OpenGoToField(rig);
  rig.Loop().Then([&rig] {
    Expect((FieldTexts(rig, 1) == std::vector<std::string>{"", "~"}));
    for (const char letter : std::string("/docs")) {
      PressKey(rig, 1, static_cast<std::uint32_t>(letter),
               std::string(1, letter));
    }
  });
  rig.Loop().Then([&rig] { PressKey(rig, 1, kReturn); });
  Wait(rig, 100);
  ExpectFieldsAndTitle(rig, 1, "docs");
  OpenGoToField(rig);
  rig.Loop().Then([&rig] { PressKey(rig, 1, kLetterX, "x"); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { PressKey(rig, 1, kReturn); });
  Wait(rig, 100);
  ExpectFieldsAndTitle(rig, 2, "docs");
  rig.RunWithNothingRejected();
}

// jscpd:ignore-start (cases that drive the same few steps of a rig)
bool HasTextStarting(const Rig &rig, std::uint32_t window,
                     const std::string &prefix) {
  return TextNodeWhere(rig, window, [&prefix](const std::string &each) {
           return each.starts_with(prefix);
         }) != 0;
}

constexpr std::uint32_t kTab = 0xff09;

// Covers: files-app R3, R4: a New Folder that fails shows its message and
// opens no rename field, so a protected entry is never renamed.
void TestAFailedNewFolderStartsNoRename() {
  Rig rig(ArrangeNotes);
  rig.disk.failing["MakeFolder"] = EACCES;
  FocusAndSelectTheFirstRow(rig);
  rig.Loop().Then([&rig] { Pick(rig, "New Folder"); });
  Wait(rig, 1);
  Wait(rig, 100);
  Wait(rig, 100);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig, 1).size() == 1);
    Expect(HasTextStarting(rig, 1, "Couldn't make the folder"));
    Expect(!ItemEnabled(rig, "Undo New Folder"));
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R6, R26: a menu pick closes the rename field and renames
// nothing, and clears a status message of a failure.
void TestAMenuPickClosesTheRenameFieldAndClearsTheMessage() {
  Rig rig(ArrangeNotes);
  rig.disk.failing["Move"] = EACCES;
  FocusAndSelectTheFirstRow(rig);
  rig.Loop().Then([&rig] { Pick(rig, "Move to Trash"); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(HasTextStarting(rig, 1, "Couldn't move to the Trash a.txt"));
    Pick(rig, "Show Hidden Files");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(!HasTextStarting(rig, 1, "Couldn't move to the Trash"));
  });
  StartRenaming(rig);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig, 1).size() == 2);
    PressKey(rig, 1, kLetterX, "x");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { Pick(rig, "Hide Hidden Files"); });
  Wait(rig, 1);
  Wait(rig, 100);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig, 1).size() == 1);
    Expect(rig.disk.Has(kHome + "/a.txt") && !rig.disk.Has(kHome + "/a.txtx"));
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R6, R15: the field losing the focus, as by Tab, closes the
// rename field and the Go to Folder field, renaming and going nowhere.
void TestTabClosesTheRenameAndGoToFieldsWithoutEffect() {
  Rig rig(ArrangeNotes);
  FocusAndSelectTheFirstRow(rig);
  StartRenaming(rig);
  rig.Loop().Then([&rig] { PressKey(rig, 1, kLetterX, "x"); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { PressKey(rig, 1, kTab); });
  Wait(rig, 1);
  Wait(rig, 100);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig, 1).size() == 1);
    Expect(rig.disk.Has(kHome + "/a.txt") && !rig.disk.Has(kHome + "/a.txtx"));
  });
  OpenGoToField(rig);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig, 1).size() == 2);
    PressKey(rig, 1, kTab);
  });
  Wait(rig, 1);
  Wait(rig, 100);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig, 1).size() == 1);
    Expect(TitleOf(rig, 1) == "Home");
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R7, R12: with no Files window the Undo and Empty Trash
// items are disabled.
void TestWithNoWindowUndoAndEmptyTrashAreDisabled() {
  Rig rig(ArrangeNotes);
  FocusAndSelectTheFirstRow(rig);
  rig.Loop().Then([&rig] { Pick(rig, "Move to Trash"); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(ItemEnabled(rig, "Undo Move to Trash"));
    Expect(ItemEnabled(rig, "Empty Trash\xE2\x80\xA6"));
    Pick(rig, "Close Window");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(!ItemEnabled(rig, "Undo Move to Trash"));
    Expect(!ItemEnabled(rig, "Empty Trash\xE2\x80\xA6"));
  });
  rig.RunWithNothingRejected();
}

// jscpd:ignore-end
}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestFilesOpensAWindowAndHasTheFourMenusOfTheMenusTable();
  TestNewWindowOpensAnotherAndIsNeverDisabled();
  TestAWindowTheDisplayRefusesOpensNothingAndFilesCarriesOn();
  TestCloseWindowClosesTheWindowThatLastHadTheFocus();
  TestAWindowClosedByItsButtonIsForgotten();
  TestReopenAlwaysOpensAWindow();
  TestF2StartsARenameAndEnterRenamesTheEntry();
  TestABadNameShowsItsMessageAndEscapeClosesTheField();
  TestNewFolderMakesTheFolderAndStartsItsRename();
  TestSuperBackSpaceMovesToTheTrashAndUndoPutsItBack();
  TestAddToSidebarPinsTheSelectedFolderAndRemoveUnpinsIt();
  TestPropertiesShowsOneWindowPerEntryAndEscapeClosesIt();
  TestEmptyTrashAsksAndItsButtonEmptiesTheTrash();
  TestRememberedWindowsOpenAndTheirChangesAreRecorded();
  TestOpenShowsTheSelectedFolderAndBackReturns();
  TestGoToFolderShowsTheFolderTypedAndRefusesAnotherOne();
  TestAFailedNewFolderStartsNoRename();
  TestAMenuPickClosesTheRenameFieldAndClearsTheMessage();
  TestTabClosesTheRenameAndGoToFieldsWithoutEffect();
  TestWithNoWindowUndoAndEmptyTrashAreDisabled();
  return check_status();
}
