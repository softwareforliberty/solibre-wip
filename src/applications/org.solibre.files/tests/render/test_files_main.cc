// Covers: desktop R53; app-framework R18; files-whole-filesystem R7, R8, R9,
// R10, R11, R12
//
// Files as an app over the whole scene worker: its `File` menu, the windows it
// opens at its start, on `New Window` and on `reopen`, up to 8, the window
// `Close Window` closes, and the states of the two items.
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>
#include "files_main.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/file-chooser/listing.h>
#include <solibre/undo/undo_stack.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scene_probes.h"
#include "../../../../libraries/org.solibre.file-chooser/tests/support/fakes.h"
#include "../../../../libraries/org.solibre.file-operations/tests/support/fakes.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../../libraries/org.solibre.toolkit/tests/menu_lists.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "core/system_ports.h"
#include "drawing/theme.h"
#include "fakes.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/keysyms.h"

// The numbers are window ids and counts.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
namespace fofakes = solibre::fileoperations::fakes;
using solibre::display::FieldProps;
using solibre::display::NodeId;
using solibre::display::SizeD;
using solibre::display::Tree;
using solibre::display::Variant;
using solibre::display::testing::MatchesReference;
using solibre::filechooser::testing::Document;
using solibre::filechooser::testing::FakeFolders;
using solibre::filechooser::testing::FakePins;
using solibre::filechooser::testing::Folder;
using solibre::filechooser::testing::kHome;
using solibre::fileoperations::Kind;
using solibre::fileoperations::PlacesOf;
using solibre::files::FilesMain;
using solibre::files::Ports;
using solibre::files::WindowRecord;
using solibre::files::testing::FakeClock;
using solibre::files::testing::kGoToFieldBackspaces;
using solibre::testing::ButtonHolding;
using solibre::testing::Expect;
using solibre::testing::InList;
using solibre::testing::ListOf;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::LastSent;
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
      : JoinedRig(
            StageOptions{.scale = 1,
                         .desktop = false,
                         .bundle = "/system/current/applications/files.app",
                         .screen_width = 1280,
                         .screen_height = 720}),
        windows(std::move(remembered)),
        files(std::make_unique<FilesMain>(joined.application,
                                          Ports{.folders = folders,
                                                .clock = clock,
                                                .files = disk,
                                                .records = records,
                                                .pins = pins,
                                                .windows = windows,
                                                .places = PlacesOf(kHome)},
                                          FilesMain::Mark{})) {
    folders.Set(kHome, {});
    disk.AddFolders(kHome + "/library");
    if (arrange) {
      arrange(*this);
    }
    Expect(files->Start());
  }

  FakeFolders folders;
  FakeClock clock;
  fofakes::FileSystem disk;
  fofakes::TrashRecords records;
  FakePins pins;
  Remembered windows;
  // A pointer, so a test can end Files before the rig's own end.
  std::unique_ptr<FilesMain> files;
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
std::optional<solibre::toolkit::testing::Listed<app::SetMenu>> MenuNamed(
    const Rig &rig, const std::string &title) {
  std::optional<solibre::toolkit::testing::Listed<app::SetMenu>> found;
  for (const auto &menu :
       solibre::toolkit::testing::GatheredMenus(rig.Loop().Sent())) {
    if (menu.title == title) {
      found = menu;
    }
  }
  return found;
}

// The item of that title in the last of the four menus that has one.
std::optional<app::MenuItem> ItemNamed(const Rig &rig,
                                       const std::string &title) {
  for (const char *menu : {"File", "Edit", "View", "Go"}) {
    for (const auto &item :
         MenuNamed(rig, menu)
             .value_or(solibre::toolkit::testing::Listed<app::SetMenu>{})
             .items) {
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

bool ItemChecked(const Rig &rig, const std::string &title) {
  return ItemNamed(rig, title).value_or(app::MenuItem{}).checked;
}

void Pick(Rig &rig, const std::string &title) {
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Picked{ItemId(rig, title)})
             .has_value());
}

void Focus(Rig &rig, std::uint32_t window) {
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Focus{.window = window, .focused = true})
             .has_value());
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
  for (const auto &item :
       MenuNamed(rig, menu)
           .value_or(solibre::toolkit::testing::Listed<app::SetMenu>{})
           .items) {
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
         (std::vector<std::string>{"Back|", "Forward|", "Enclosing Folder|",
                                   "Go to Folder\xE2\x80\xA6|Super+Shift+G"}));
  Expect(ItemEnabled(rig, "Enclosing Folder"));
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
constexpr std::uint32_t kUp = 0xff52;
constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kEscape = 0xff1b;
constexpr std::uint32_t kBackSpace = 0xff08;
constexpr std::uint32_t kF2 = 0xffbf;
constexpr std::uint32_t kSuperL = solibre::display::keysym::kSuperLeft;
constexpr std::uint32_t kLetterX = 0x78;
constexpr std::uint32_t kLetterZ = 0x7a;
constexpr std::uint32_t kSlash = 0x2f;

const std::string kItems = kHome + "/library/trash/items";

void PressKey(Rig &rig, std::uint32_t window, std::uint32_t keysym,
              const std::string &text = "") {
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Key{.window = window,
                                    .keysym = keysym,
                                    .text = text,
                                    .pressed = true})
             .has_value());
}

void ReleaseKey(Rig &rig, std::uint32_t window, std::uint32_t keysym) {
  Expect(
      rig.Worker()
          .Core()
          .OnCore(worker_if::Key{
              .window = window, .keysym = keysym, .text = "", .pressed = false})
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
            std::get_if<solibre::display::TextProps>(&scene.Find(id)->props);
        text && matches(text->text)) {
      return id;
    }
  }
  return 0;
}

bool HasText(const Rig &rig, std::uint32_t window, const std::string &text) {
  return TextNodeWhere(rig, window, [&text](const std::string &each) {
           return each == text;
         }) != 0;
}

// A click on the button that holds `text`, in a window of `size` units, whose
// press the input made at `time_ms`.
void ClickButtonHolding(Rig &rig, std::uint32_t window, const std::string &text,
                        SizeD size, std::uint64_t time_ms = 0) {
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
  auto box = solibre::toolkit::testing::BoxOf(layout, node);
  // A row is placed from the list's frame.
  if (InList(scene, node)) {
    const auto list = solibre::toolkit::testing::BoxOf(layout, ListOf(scene));
    box.x += list.x;
    box.y += list.y;
  }
  solibre::toolkit::testing::Click(rig.Worker(), box, window, time_ms * 1000);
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

// Whether the window was made as an ordinary window with the close button
// only, that is not resizable, and no owner.
bool WasMadeCloseOnlyFixedAndUnowned(const Rig &rig, std::uint32_t window) {
  bool found = false;
  for (const auto &message : rig.Loop().Sent()) {
    const auto *made = std::get_if<app::CreateWindow>(&message);
    if (made != nullptr && made->window == window) {
      found = made->kind == app::WindowKind::kNormal && !made->resizable &&
              made->buttons == 1 && made->owner == -1;
    }
  }
  return found;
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

// Covers: file-tracking R40, files-app R4: the rename field is kept out of the
// window's stack and has one of its own: Super+Z in it undoes the typing,
// putting the name back, and renames nothing.
void TestSuperZInTheRenameFieldUndoesItsTyping() {
  Rig rig(ArrangeNotes);
  FocusAndSelectTheFirstRow(rig);
  StartRenaming(rig);
  rig.Loop().Then([&rig] { PressKey(rig, 1, kLetterX, "x"); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect((FieldTexts(rig, 1) == std::vector<std::string>{"", "a.txtx"}));
    PressKey(rig, 1, kSuperL);
    PressKey(rig, 1, kLetterZ, "z");
    ReleaseKey(rig, 1, kLetterZ);
    ReleaseKey(rig, 1, kSuperL);
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect((FieldTexts(rig, 1) == std::vector<std::string>{"", "a.txt"}));
    Expect(rig.disk.Has(kHome + "/a.txt"));
    Expect(!ItemEnabled(rig, "Undo"));
  });
  rig.RunWithNothingRejected();
}

// jscpd:ignore-start (the two Super+Z cases press the same chord)
// Covers: file-tracking R40: Super+Z in the rename field before any typing
// changes nothing.
void TestSuperZInTheRenameFieldBeforeTypingChangesNothing() {
  Rig rig(ArrangeNotes);
  FocusAndSelectTheFirstRow(rig);
  StartRenaming(rig);
  rig.Loop().Then([&rig] {
    PressKey(rig, 1, kSuperL);
    PressKey(rig, 1, kLetterZ, "z");
    ReleaseKey(rig, 1, kLetterZ);
    ReleaseKey(rig, 1, kSuperL);
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect((FieldTexts(rig, 1) == std::vector<std::string>{"", "a.txt"}));
    Expect(!ItemEnabled(rig, "Undo"));
  });
  rig.RunWithNothingRejected();
}
// jscpd:ignore-end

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
    Expect(rig.pins.paths == std::vector<std::string>{kHome + "/docs"});
    Expect(!ItemEnabled(rig, "Add to Sidebar"));
    Expect(ItemEnabled(rig, "Remove from Sidebar"));
    Pick(rig, "Remove from Sidebar");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { Expect(rig.pins.paths.empty()); });
  rig.RunWithNothingRejected();
}

// Covers: files-app R28, toolkit-parts R16: Properties shows a 400 by 220
// window titled for the entry, with the close button only, not resizable and
// ownerless, asking again raises it, and Escape closes it.
void TestPropertiesShowsOneWindowPerEntryAndEscapeClosesIt() {
  Rig rig(ArrangeNotes);
  FocusAndSelectTheFirstRow(rig);
  rig.Loop().Then([&rig] { Pick(rig, "Properties"); });
  rig.Loop().Then([&rig] {
    Expect(ShowsSmallWindow(rig, "a.txt Properties"));
    Expect(WasMadeCloseOnlyFixedAndUnowned(rig, 2));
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

// The Trash holds one entry, `x`.
void ArrangeOneTrashed(Rig &rig) {
  rig.disk.AddFolders(kItems);
  rig.disk.Add(kItems + "/x", Kind::kDocument, 1);
}

// Gives window 1 the focus, picks Empty Trash…, and waits for the question.
void AskToEmptyTheTrash(Rig &rig) {
  rig.Loop().Then([&rig] {
    Focus(rig, 1);
    Pick(rig, "Empty Trash\xE2\x80\xA6");
  });
  Wait(rig, 1);
}

// Covers: files-app R10, toolkit-parts R15, Reference cases (`empty trash`):
// Empty Trash… shows the question dialog, and its
// `Empty Trash` button empties the Trash as it is then and closes it.
void TestEmptyTrashAsksAndItsButtonEmptiesTheTrash() {
  Rig rig(ArrangeOneTrashed);
  AskToEmptyTheTrash(rig);
  rig.Loop().Then([&rig] {
    Expect(ShowsSmallWindow(rig, "Files"));
    Expect(HasText(rig, 2,
                   "Delete the 1 item in the Trash for good? This can't be "
                   "undone."));
    Expect(MatchesReference(
        "empty-trash",
        rig.Worker().Drawn(SceneOf(rig, 2), SizeD{.width = 420, .height = 160},
                           Variant::kLight)));
    ClickButtonHolding(rig, 2, "Empty Trash",
                       SizeD{.width = 420, .height = 160});
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(!rig.disk.Has(kItems + "/x"));
    Expect(Destroyed(rig, 2) == 1);
  });
  rig.RunWithNothingRejected();
}

// Covers: toolkit-parts R15, files-app R10: the question is a dialog owned by
// the window Empty Trash… was picked in, so that window's close closes it, and
// asking again raises it instead of opening another.
void TestTheEmptyTrashDialogBelongsToItsWindowAndClosesWithIt() {
  Rig rig(ArrangeOneTrashed);
  rig.Loop().Then([&rig] { Pick(rig, "New Window"); });
  AskToEmptyTheTrash(rig);
  rig.Loop().Then([&rig] {
    Expect((Made(rig) == std::vector<std::uint32_t>{1, 2, 3}));
    Pick(rig, "Empty Trash\xE2\x80\xA6");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { Expect(Made(rig).size() == 3); });
  FocusThenCloseWindow(rig, 1);
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(Destroyed(rig, 1) == 1 && Destroyed(rig, 3) == 1);
    Expect(Destroyed(rig, 2) == 0);
    Expect(rig.disk.Has(kItems + "/x"));
  });
  rig.RunWithNothingRejected();
}

// Covers: toolkit-parts R15, files-app R10: the question's Cancel button, and
// Escape, close it and empty nothing.
void TestCancelAndEscapeCloseTheEmptyTrashQuestionAndEmptyNothing() {
  Rig cancelled(ArrangeOneTrashed);
  AskToEmptyTheTrash(cancelled);
  cancelled.Loop().Then([&cancelled] {
    ClickButtonHolding(cancelled, 2, "Cancel",
                       SizeD{.width = 420, .height = 160});
  });
  Wait(cancelled, 1);
  cancelled.Loop().Then([&cancelled] {
    Expect(cancelled.disk.Has(kItems + "/x"));
    Expect(Destroyed(cancelled, 2) == 1);
  });
  cancelled.RunWithNothingRejected();

  Rig escaped(ArrangeOneTrashed);
  AskToEmptyTheTrash(escaped);
  escaped.Loop().Then([&escaped] {
    Focus(escaped, 2);
    PressKey(escaped, 2, kEscape);
  });
  Wait(escaped, 1);
  escaped.Loop().Then([&escaped] {
    Expect(escaped.disk.Has(kItems + "/x"));
    Expect(Destroyed(escaped, 2) == 1);
  });
  escaped.RunWithNothingRejected();
}

// Covers: toolkit-parts R15: Enter does nothing in the question, whose
// destructive button is not the default.
void TestEnterDoesNothingInTheEmptyTrashQuestion() {
  Rig rig(ArrangeOneTrashed);
  AskToEmptyTheTrash(rig);
  rig.Loop().Then([&rig] {
    Focus(rig, 2);
    PressKey(rig, 2, kReturn);
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(rig.disk.Has(kItems + "/x"));
    Expect(Destroyed(rig, 2) == 0);
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R24, R29: Files opens a window for each remembered window,
// on its folder, and the record follows a change; Show Hidden Files keeps its
// title and carries a check mark while the window shows hidden entries.
void TestRememberedWindowsOpenAndTheirChangesAreRecorded() {
  Rig rig(
      [](Rig &made) {
        made.disk.AddFolders(kHome + "/documents");
        made.folders.Set(kHome + "/documents", {});
      },
      {{.folder = kHome + "/documents",
        .column = solibre::filechooser::Column::kSize,
        .descending = true,
        .hidden = false},
       {.folder = kHome}});
  rig.Loop().Then([&rig] {
    Expect((Made(rig) == std::vector<std::uint32_t>{1, 2}));
    Expect(TitleOf(rig, 1) == "Documents" && TitleOf(rig, 2) == "Home");
    Focus(rig, 1);
    Expect(ItemNamed(rig, "Show Hidden Files")
               .value_or(app::MenuItem{})
               .checkable);
    Expect(!ItemChecked(rig, "Show Hidden Files"));
    Pick(rig, "Show Hidden Files");
  });
  Wait(rig, 1);
  Wait(rig, 150);
  rig.Loop().Then([&rig] {
    Expect(rig.windows.Records().size() == 2 &&
           rig.windows.Records().at(0).hidden);
    Expect(rig.windows.Records().at(0).descending);
    Expect(ItemChecked(rig, "Show Hidden Files"));
    Expect(ItemsOf(rig, "View") ==
           (std::vector<std::string>{"Show Hidden Files|", "Filter|Super+F"}));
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
  rig.Loop().Then([&rig] {
    Expect(TextNodeWhere(rig, 1, [](const std::string &text) {
             return text.starts_with("There's no folder at");
           }) != 0);
  });
  rig.RunWithNothingRejected();
}

// jscpd:ignore-start (cases that drive the same few steps of a rig)
void TypeText(Rig &rig, const std::string &text) {
  for (const char letter : text) {
    PressKey(rig, 1, static_cast<std::uint32_t>(letter),
             std::string(1, letter));
  }
}

// Two documents in the home folder, on the disk and listed, and a folder
// `docs` that is there to go to.
void ArrangeNotesAndDocs(Rig &rig) {
  rig.folders.Set(kHome, {Document("a.txt", 5), Document("b.txt", 7)});
  rig.disk.Add(kHome + "/a.txt", Kind::kDocument, 5);
  rig.disk.Add(kHome + "/b.txt", Kind::kDocument, 7);
  rig.folders.Set(kHome + "/docs", {});
  rig.disk.AddFolders(kHome + "/docs");
  rig.folders.Set(kHome + "/documents", {});
  rig.disk.AddFolders(kHome + "/documents");
}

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
  rig.Loop().Then([&rig] { Pick(rig, "Show Hidden Files"); });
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
  Rig rig(ArrangeNotesAndDocs);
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
    TypeText(rig, "/docs");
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

// Covers: files-app R10, R12: with no Files window the Undo and Empty Trash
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

// Covers: toolkit-parts R33, files-app R10, R32: Files' About window is no
// window of Files' for the items that want one: with it the only window,
// Empty Trash… and Close Window stay disabled.
void TestAnAboutWindowAloneIsNoWindowForEmptyTrashAndCloseWindow() {
  Rig rig(ArrangeOneTrashed);
  rig.Loop().Then([&rig] { Pick(rig, "Close Window"); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(rig.Worker().Core().OnCore(worker_if::About{}).has_value());
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect((Made(rig) == std::vector<std::uint32_t>{1, 2}));
    Expect(!ItemEnabled(rig, "Empty Trash\xE2\x80\xA6"));
    Expect(!ItemEnabled(rig, "Close Window"));
  });
  rig.RunWithNothingRejected();
}

constexpr SizeD kWindowSize{.width = 800, .height = 480};

void ClickIn(Rig &rig, const std::string &text) {
  ClickButtonHolding(rig, 1, text, kWindowSize);
}

// A click on the toolbar's Forward button, `âº`.
void ClickForward(Rig &rig) { ClickIn(rig, "\xE2\x80\xBA"); }

// Expects the home folder's documents, and the folder `docs` to go to, to be
// as they were: nothing was renamed or made.
void ExpectNothingRenamed(const Rig &rig) {
  for (const char *name : {"a.txt", "b.txt", "docs"}) {
    Expect(rig.disk.Has(kHome + "/" + name) &&
           !rig.disk.Has(kHome + "/" + name + "x"));
  }
}

// Covers: files-app R6: a click on a row, a header button or a sidebar button
// closes the rename field, and renames nothing.
void ExpectAClickClosesTheRenameField(const std::function<void(Rig &)> &click) {
  Rig rig(ArrangeNotesAndDocs);
  FocusAndSelectTheFirstRow(rig);
  StartRenaming(rig);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig, 1).size() == 2);
    PressKey(rig, 1, kLetterX, "x");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig, &click] { click(rig); });
  Wait(rig, 1);
  Wait(rig, 100);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig, 1).size() == 1);
    Expect(rig.disk.Has(kHome + "/a.txt") && !rig.disk.Has(kHome + "/a.txtx"));
    Expect(!rig.disk.Has(kHome + "/b.txtx"));
  });
  rig.RunWithNothingRejected();
}

void TestAClickElsewhereClosesTheRenameField() {
  ExpectAClickClosesTheRenameField([](Rig &rig) { ClickIn(rig, "b.txt"); });
  ExpectAClickClosesTheRenameField([](Rig &rig) { ClickIn(rig, "Size"); });
  ExpectAClickClosesTheRenameField([](Rig &rig) { ClickIn(rig, "Documents"); });
}

// Covers: files-app R15: a click on a row, a header button or a sidebar button
// closes the Go to Folder field, and goes nowhere.
void ExpectAClickClosesTheGoToField(const std::function<void(Rig &)> &click,
                                    const std::string &title) {
  Rig rig(ArrangeNotesAndDocs);
  rig.Loop().Then([&rig] { Focus(rig, 1); });
  OpenGoToField(rig);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig, 1).size() == 2);
    TypeText(rig, "/docs");
  });
  rig.Loop().Then([&rig, &click] { click(rig); });
  Wait(rig, 1);
  Wait(rig, 100);
  ExpectFieldsAndTitle(rig, 1, title);
  rig.RunWithNothingRejected();
}

void TestAClickElsewhereClosesTheGoToField() {
  ExpectAClickClosesTheGoToField([](Rig &rig) { ClickIn(rig, "b.txt"); },
                                 "Home");
  ExpectAClickClosesTheGoToField([](Rig &rig) { ClickIn(rig, "Size"); },
                                 "Home");
  ExpectAClickClosesTheGoToField([](Rig &rig) { ClickIn(rig, "Documents"); },
                                 "Documents");
}

// Covers: files-app R6, R15: a change of folder, here the Forward button,
// closes the rename field and the Go to Folder field, renaming and going
// nowhere but where the history goes.
void TestAChangeOfFolderClosesTheRenameAndGoToFields() {
  Rig rig([](Rig &made) {
    ArrangeNotesAndDocs(made);
    made.folders.Set(kHome, {Folder("docs"), Document("a.txt", 5)});
  });
  FocusAndSelectTheFirstRow(rig);
  rig.Loop().Then([&rig] { Pick(rig, "Open"); });
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 1) == "docs");
    Pick(rig, "Back");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 1) == "Home");
    PressKey(rig, 1, kDown);
  });
  Wait(rig, 1);
  StartRenaming(rig);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig, 1).size() == 2);
    PressKey(rig, 1, kLetterX, "x");
    ClickForward(rig);
  });
  Wait(rig, 1);
  Wait(rig, 100);
  ExpectFieldsAndTitle(rig, 1, "docs");
  rig.Loop().Then([&rig] { Pick(rig, "Back"); });
  Wait(rig, 1);
  OpenGoToField(rig);
  rig.Loop().Then([&rig] {
    Expect(FieldTexts(rig, 1).size() == 2);
    ClickForward(rig);
  });
  Wait(rig, 1);
  Wait(rig, 100);
  ExpectFieldsAndTitle(rig, 1, "docs");
  rig.Loop().Then([&rig] { ExpectNothingRenamed(rig); });
  rig.RunWithNothingRejected();
}

// A folder `docs` that is pinned, listed in the home folder and shown by a
// second window.
void ArrangePinnedDocs(Rig &rig) {
  rig.folders.Set(kHome, {Folder("docs")});
  rig.folders.Set(kHome + "/docs", {});
  rig.disk.AddFolders(kHome + "/docs");
}

// Add to Sidebar on the selected folder.
void PinTheSelectedFolder(Rig &rig) {
  rig.Loop().Then([&rig] { Pick(rig, "Add to Sidebar"); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(rig.pins.paths == std::vector<std::string>{kHome + "/docs"});
  });
}

const std::vector<WindowRecord> kHomeAndDocs{{.folder = kHome},
                                             {.folder = kHome + "/docs"}};

// Covers: pinned-folders R37: a change another client made reaches every
// window's sidebar and the menus at once, and so does its undoing.
void TestAnotherClientsChangeReachesEveryWindowAndTheMenus() {
  Rig rig(ArrangePinnedDocs, kHomeAndDocs);
  FocusAndSelectTheFirstRow(rig);
  rig.Loop().Then([&rig] {
    Expect(ItemEnabled(rig, "Add to Sidebar"));
    Expect(ButtonHolding(SceneOf(rig, 1), "projects") == 0);
    Expect(ButtonHolding(SceneOf(rig, 2), "projects") == 0);
    rig.pins.Change({kHome + "/docs", kHome + "/projects"});
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(ButtonHolding(SceneOf(rig, 1), "projects") != 0);
    Expect(ButtonHolding(SceneOf(rig, 2), "projects") != 0);
    Expect(!ItemEnabled(rig, "Add to Sidebar"));
    Expect(ItemEnabled(rig, "Remove from Sidebar"));
    rig.pins.Change({});
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(ButtonHolding(SceneOf(rig, 1), "projects") == 0);
    Expect(ButtonHolding(SceneOf(rig, 2), "projects") == 0);
    Expect(ItemEnabled(rig, "Add to Sidebar"));
  });
  rig.RunWithNothingRejected();
}

// Covers: pinned-folders R37, R38: a change that arrives after Files is gone,
// in the wait that follows the run, reaches nothing of it.
void TestAChangeAfterFilesIsGoneReachesNothingOfIt() {
  Rig rig;
  rig.files.reset();
  rig.pins.Change({kHome + "/projects"});
  rig.RunWithNothingRejected();
}

// Covers: files-app R18: Files' step and its change handler are gone from the
// application's stack with Files, so a change or an undo made after reaches
// nothing of it.
void TestTheApplicationsStackHoldsNothingOfFilesAfterItIsGone() {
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
    auto &stack = rig.joined.application.UndoStack();
    Expect(stack.CanUndo());
    rig.files.reset();
    Expect(!stack.CanUndo());
    // A change now would call Files' handler, an undo its step.
    std::ignore = stack.Register(
        "Other", [] { return solibre::undo::UndoResult::kChanged; });
    std::ignore = stack.Undo();
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R29, desktop R53: a `reopen` that arrives after Files is
// gone opens nothing and touches nothing of it.
void TestAReopenAfterFilesIsGoneReachesNothingOfIt() {
  Rig rig;
  rig.files.reset();
  rig.Loop().Then([&rig] { Reopen(rig); });
  rig.RunWithNothingRejected();
}

// Covers: files-app R20: renaming a pinned folder that another window shows
// moves the pin and that window to the new name.
void TestRenamingAPinnedFolderMovesItsPinAndTheOtherWindow() {
  Rig rig(ArrangePinnedDocs, kHomeAndDocs);
  FocusAndSelectTheFirstRow(rig);
  PinTheSelectedFolder(rig);
  StartRenaming(rig);
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 2) == "docs");
    PressKey(rig, 1, kLetterX, "x");
    rig.folders.Set(kHome, {Folder("docsx")});
    rig.folders.Set(kHome + "/docsx", {});
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { PressKey(rig, 1, kReturn); });
  Wait(rig, 1);
  Wait(rig, 100);
  rig.Loop().Then([&rig] {
    Expect(rig.disk.Has(kHome + "/docsx") && !rig.disk.Has(kHome + "/docs"));
    Expect(rig.pins.paths == std::vector<std::string>{kHome + "/docsx"});
    Expect(TitleOf(rig, 2) == "docsx");
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R20: moving a pinned folder to the Trash unpins it and
// sends the window that shows it to its parent.
void TestTrashingAPinnedFolderUnpinsItAndSendsTheOtherWindowUp() {
  Rig rig(ArrangePinnedDocs, kHomeAndDocs);
  FocusAndSelectTheFirstRow(rig);
  PinTheSelectedFolder(rig);
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 2) == "docs");
    Pick(rig, "Move to Trash");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(rig.disk.Has(kItems + "/docs") && !rig.disk.Has(kHome + "/docs"));
    Expect(rig.pins.paths.empty());
    Expect(TitleOf(rig, 2) == "Home");
  });
  rig.RunWithNothingRejected();
}

// Types `a` in the filter of window 1, whose menu item `Filter` was picked.
void FilterByA(Rig &rig) {
  rig.Loop().Then([&rig] { Pick(rig, "Filter"); });
  Wait(rig, 1);
  Wait(rig, 100);
  rig.Loop().Then([&rig] { PressKey(rig, 1, 0x61, "a"); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { Expect(FieldTexts(rig, 1).front() == "a"); });
}

// Covers: files-app R3, R30: New Folder empties the filter, and a second
// window that shows the folder lists the new entry.
void TestNewFolderEmptiesTheFilterAndAnotherWindowShowsTheFolder() {
  Rig rig([](Rig &made) { ArrangeNotes(made); },
          std::vector<WindowRecord>{{.folder = kHome}, {.folder = kHome}});
  rig.Loop().Then([&rig] { Focus(rig, 1); });
  FilterByA(rig);
  rig.Loop().Then([&rig] {
    Expect(!HasText(rig, 2, "untitled folder"));
    rig.folders.Set(kHome, {Document("a.txt", 5), Folder("untitled folder")});
    Pick(rig, "New Folder");
  });
  Wait(rig, 1);
  Wait(rig, 100);
  Wait(rig, 100);
  Wait(rig, 100);
  rig.Loop().Then([&rig] {
    Expect(rig.disk.Has(kHome + "/untitled folder"));
    Expect(FieldTexts(rig, 1).front().empty());
    Expect(HasText(rig, 2, "untitled folder"));
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R11, R30, R12: Duplicate empties the filter, copies the
// selected entry and selects the copy, and the Edit menu offers its undo.
void TestDuplicateEmptiesTheFilterCopiesAndSelectsTheCopy() {
  Rig rig(ArrangeNotes);
  FocusAndSelectTheFirstRow(rig);
  FilterByA(rig);
  rig.Loop().Then([&rig] {
    rig.folders.Set(kHome, {Document("a.txt", 5), Document("a copy.txt", 5)});
    Pick(rig, "Duplicate");
  });
  Wait(rig, 1);
  Wait(rig, 100);
  rig.Loop().Then([&rig] {
    Expect(rig.disk.Has(kHome + "/a copy.txt"));
    Expect(FieldTexts(rig, 1).front().empty());
    Expect(
        HasText(rig, 1, "2 items, 10 bytes \xE2\x80\x94 a copy.txt, 5 bytes"));
    Expect(ItemEnabled(rig, "Undo Duplicate"));
  });
  rig.RunWithNothingRejected();
}

// A Trash that holds `a.txt`, with its record, and a folder `docs` that holds
// an `a.txt` of its own.
void ArrangeTrash(Rig &rig) {
  rig.disk.AddFolders(kItems + "/docs");
  rig.disk.Add(kItems + "/a.txt", Kind::kDocument, 5);
  rig.disk.Add(kItems + "/docs/a.txt", Kind::kDocument, 5);
  rig.records.origins["a.txt"] = kHome + "/a.txt";
  rig.folders.Set(kItems, {Document("a.txt", 5), Folder("docs")});
  rig.folders.Set(kItems + "/docs", {Document("a.txt", 5)});
}

// Covers: files-app R9: Put Back, on a Trash entry, moves it to its record's
// path and deletes the record.
void TestPutBackMovesATrashEntryHomeAndDeletesItsRecord() {
  Rig rig(ArrangeTrash);
  rig.Loop().Then([&rig] { Focus(rig, 1); });
  rig.Loop().Then([&rig] { ClickIn(rig, "Trash"); });
  Wait(rig, 1);
  // The folder `docs` is the first row, `a.txt` the second.
  rig.Loop().Then([&rig] { PressKey(rig, 1, kDown); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { PressKey(rig, 1, kDown); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(ItemEnabled(rig, "Put Back"));
    Pick(rig, "Put Back");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(rig.disk.Has(kHome + "/a.txt") && !rig.disk.Has(kItems + "/a.txt"));
    Expect(rig.records.origins.empty());
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R9: Put Back is disabled on an entry inside a folder that
// was trashed, though a record by its name exists, and picking it moves
// nothing.
void TestPutBackRefusesAnEntryInsideATrashedFolder() {
  Rig rig(ArrangeTrash);
  rig.Loop().Then([&rig] { Focus(rig, 1); });
  rig.Loop().Then([&rig] { ClickIn(rig, "Trash"); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { PressKey(rig, 1, kDown); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { Pick(rig, "Open"); });
  Wait(rig, 1);
  Wait(rig, 100);
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 1) == "docs");
    PressKey(rig, 1, kDown);
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(HasText(rig, 1, "1 item, 5 bytes \xE2\x80\x94 a.txt, 5 bytes"));
    Expect(!ItemEnabled(rig, "Put Back"));
    Pick(rig, "Put Back");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(rig.disk.Has(kItems + "/docs/a.txt") &&
           rig.disk.Has(kItems + "/a.txt"));
    Expect(!rig.disk.Has(kHome + "/a.txt"));
    Expect(rig.records.origins.size() == 1);
  });
  rig.RunWithNothingRejected();
}

// Go to Folder… to the absolute `path`: its field opens holding `~`, so it is
// emptied first.
void GoToPath(Rig &rig, const std::string &path) {
  OpenGoToField(rig);
  rig.Loop().Then([&rig, path] {
    for (int press = 0; press < kGoToFieldBackspaces; ++press) {
      PressKey(rig, 1, kBackSpace);
    }
    TypeText(rig, path);
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { PressKey(rig, 1, kReturn); });
  Wait(rig, 100);
}

// Covers: files-whole-filesystem R10: in a folder that can't be read, New
// Folder is disabled.
void TestNewFolderIsDisabledInAFolderThatCannotBeRead() {
  Rig rig(
      [](Rig &made) { made.folders.Fail("/virtual/processes/1/fd", EACCES); });
  rig.Loop().Then([&rig] { Focus(rig, 1); });
  GoToPath(rig, "/virtual/processes/1/fd");
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 1) == "fd");
    Expect(!ItemEnabled(rig, "New Folder"));
  });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R12: in `/users` the `user` row, the home
// folder's own, can be neither renamed nor moved to the Trash.
void TestAFolderAboveTheTrashCannotBeRenamedOrTrashed() {
  Rig rig([](Rig &made) { made.folders.Set("/users", {Folder("user")}); });
  rig.Loop().Then([&rig] { Focus(rig, 1); });
  GoToPath(rig, "/users");
  rig.Loop().Then([&rig] { PressKey(rig, 1, kDown); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 1) == "users");
    Expect(!ItemEnabled(rig, "Rename") && !ItemEnabled(rig, "Move to Trash"));
  });
  rig.RunWithNothingRejected();
}

// A read-only folder `ro` in the home folder, holding the document `a.txt`.
void ArrangeReadOnly(Rig &rig) {
  rig.folders.Set(kHome, {Folder("ro")});
  rig.disk.AddFolders(kHome + "/ro");
  rig.folders.Set(kHome + "/ro", {Document("a.txt", 5)});
  rig.folders.unwritable.insert(kHome + "/ro");
  rig.disk.Add(kHome + "/ro/a.txt", Kind::kDocument, 5);
}

// Opens `ro` and selects its document.
void OpenReadOnlyAndSelectItsDocument(Rig &rig) {
  FocusAndSelectTheFirstRow(rig);
  rig.Loop().Then([&rig] { Pick(rig, "Open"); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] { PressKey(rig, 1, kDown); });
  Wait(rig, 1);
}

// Covers: files-whole-filesystem R11: in a folder that can't be written, the
// four File items that change it are disabled.
void TestAReadOnlyFolderDisablesTheItemsThatChangeIt() {
  Rig rig(ArrangeReadOnly);
  OpenReadOnlyAndSelectItsDocument(rig);
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 1) == "ro");
    Expect(!ItemEnabled(rig, "New Folder") && !ItemEnabled(rig, "Rename"));
    Expect(!ItemEnabled(rig, "Duplicate") &&
           !ItemEnabled(rig, "Move to Trash"));
  });
  rig.RunWithNothingRejected();
}

// Checks what no route into the read-only folder may have changed: no rename
// field, `a.txt` where it was, nothing in the Trash, no new folder, no copy.
void ExpectTheReadOnlyFolderUnchanged(const Rig &rig) {
  Expect((FieldTexts(rig, 1) == std::vector<std::string>{""}));
  Expect(rig.disk.Has(kHome + "/ro/a.txt"));
  Expect(!rig.disk.Has(kItems + "/a.txt"));
  Expect(!rig.disk.Has(kHome + "/ro/untitled folder"));
  Expect(!rig.disk.Has(kHome + "/ro/a copy.txt"));
}

// Covers: files-whole-filesystem R11: in a folder that can't be written, F2,
// Enter and Super+Backspace change nothing and open no field.
void TestAReadOnlyFolderTakesNoKeyThatChangesIt() {
  Rig rig(ArrangeReadOnly);
  OpenReadOnlyAndSelectItsDocument(rig);
  StartRenaming(rig);
  rig.Loop().Then([&rig] {
    // F2 opened no field, so Enter has none to commit.
    Expect((FieldTexts(rig, 1) == std::vector<std::string>{""}));
    PressKey(rig, 1, kReturn);
    PressKey(rig, 1, kSuperL);
    PressKey(rig, 1, kBackSpace);
    ReleaseKey(rig, 1, kBackSpace);
    ReleaseKey(rig, 1, kSuperL);
  });
  Wait(rig, 100);
  rig.Loop().Then([&rig] { ExpectTheReadOnlyFolderUnchanged(rig); });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R11: in a folder that can't be written, a
// menu pick of Duplicate or New Folder changes nothing and opens no field.
void TestAReadOnlyFolderTakesNoMenuPickThatChangesIt() {
  Rig rig(ArrangeReadOnly);
  OpenReadOnlyAndSelectItsDocument(rig);
  rig.Loop().Then([&rig] {
    Pick(rig, "Duplicate");
    Pick(rig, "New Folder");
  });
  Wait(rig, 100);
  rig.Loop().Then([&rig] { ExpectTheReadOnlyFolderUnchanged(rig); });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R11: in a folder that can't be written, the
// slow second click opens no rename field.
void TestAReadOnlyFolderTakesNoSlowClickThatRenames() {
  Rig rig(ArrangeReadOnly);
  OpenReadOnlyAndSelectItsDocument(rig);
  rig.Loop().Then([&rig] {
    ClickButtonHolding(rig, 1, "a.txt", kWindowSize, 1000);
    ClickButtonHolding(rig, 1, "a.txt", kWindowSize, 3000);
  });
  Wait(rig, 600);
  rig.Loop().Then([&rig] { ExpectTheReadOnlyFolderUnchanged(rig); });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R11: after Back to a writable folder the
// items and F2 work again.
void TestBackToAWritableFolderEnablesTheItemsAgain() {
  Rig rig(ArrangeReadOnly);
  OpenReadOnlyAndSelectItsDocument(rig);
  rig.Loop().Then([&rig] { Pick(rig, "Back"); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 1) == "Home");
    Expect(ItemEnabled(rig, "New Folder"));
    PressKey(rig, 1, kDown);
  });
  Wait(rig, 1);
  StartRenaming(rig);
  rig.Loop().Then([&rig] {
    Expect((FieldTexts(rig, 1) == std::vector<std::string>{"", "ro"}));
  });
  rig.RunWithNothingRejected();
}

// Files started in `/system/current`, whose parent `/system` holds it as its
// second row.
void ArrangeSystemCurrent(Rig &rig) {
  rig.folders.Set("/system", {Folder("a"), Folder("current")});
  rig.folders.Set("/system/current", {});
}

const std::vector<WindowRecord> kAtSystemCurrent{{.folder = "/system/current"}};

// Expects the window to show `/system`, with `current` its selected row, which
// the list scrolled to.
void ExpectSystemWithCurrentSelected(const Rig &rig) {
  Expect(TitleOf(rig, 1) == "system");
  const auto scroll = LastSent<app::ScrollToRow>(rig);
  Expect(scroll && scroll->row == 1);
}

// Covers: files-whole-filesystem R7: Super+Up shows the enclosing folder,
// selecting the folder it came from and scrolling to it.
void TestSuperUpShowsTheEnclosingFolderWithTheFolderItCameFromSelected() {
  Rig rig(ArrangeSystemCurrent, kAtSystemCurrent);
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 1) == "current");
    Focus(rig, 1);
    PressKey(rig, 1, kSuperL);
    PressKey(rig, 1, kUp);
    ReleaseKey(rig, 1, kUp);
    ReleaseKey(rig, 1, kSuperL);
  });
  Wait(rig, 1);
  Wait(rig, 100);
  rig.Loop().Then([&rig] { ExpectSystemWithCurrentSelected(rig); });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R7: the Go menu's Enclosing Folder does the
// same.
void TestTheEnclosingFolderItemShowsTheEnclosingFolder() {
  Rig rig(ArrangeSystemCurrent, kAtSystemCurrent);
  rig.Loop().Then([&rig] {
    Focus(rig, 1);
    Expect(ItemEnabled(rig, "Enclosing Folder"));
    Pick(rig, "Enclosing Folder");
  });
  Wait(rig, 1);
  Wait(rig, 100);
  rig.Loop().Then([&rig] { ExpectSystemWithCurrentSelected(rig); });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R7: at `/` the item is disabled and Super+Up
// leaves the folder shown.
void TestEnclosingFolderIsDisabledAtTheRoot() {
  Rig rig([](Rig &made) { made.folders.Set("/", {Folder("system")}); },
          {{.folder = "/"}});
  rig.Loop().Then([&rig] {
    Focus(rig, 1);
    Expect(TitleOf(rig, 1) == "Computer");
    Expect(!ItemEnabled(rig, "Enclosing Folder"));
    PressKey(rig, 1, kSuperL);
    PressKey(rig, 1, kUp);
    ReleaseKey(rig, 1, kUp);
    ReleaseKey(rig, 1, kSuperL);
  });
  Wait(rig, 1);
  Wait(rig, 100);
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 1) == "Computer"); });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R7: in the Trash the item is disabled.
void TestEnclosingFolderIsDisabledInTheTrash() {
  Rig rig(ArrangeTrash);
  rig.Loop().Then([&rig] { Focus(rig, 1); });
  rig.Loop().Then([&rig] { ClickIn(rig, "Trash"); });
  Wait(rig, 1);
  rig.Loop().Then([&rig] {
    Expect(TitleOf(rig, 1) == "Trash");
    Expect(!ItemEnabled(rig, "Enclosing Folder"));
  });
  rig.RunWithNothingRejected();
}

// How many texts of the window are `text`.
std::size_t CountTexts(const Rig &rig, std::uint32_t window,
                       const std::string &text) {
  std::size_t count = 0;
  const Tree &scene = SceneOf(rig, window);
  for (const NodeId id : scene.Ids()) {
    if (const auto *props =
            std::get_if<solibre::display::TextProps>(&scene.Find(id)->props);
        props != nullptr && props->text == text) {
      ++count;
    }
  }
  return count;
}

// Covers: files-whole-filesystem R8: Add to Sidebar at `/system` pins it and
// the sidebar shows it.
void TestAddToSidebarPinsAFolderOutsideHome() {
  std::size_t before = 0;
  Rig rig([](Rig &made) { made.folders.Set("/system", {}); },
          {{.folder = "/system"}});
  rig.Loop().Then([&rig, &before] {
    Focus(rig, 1);
    // The path bar's last crumb is a `system` text too.
    before = CountTexts(rig, 1, "system");
    Expect(ItemEnabled(rig, "Add to Sidebar"));
    Pick(rig, "Add to Sidebar");
  });
  Wait(rig, 1);
  rig.Loop().Then([&rig, &before] {
    Expect(rig.pins.paths == std::vector<std::string>{"/system"});
    Expect(CountTexts(rig, 1, "system") == before + 1);
  });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R9: a remembered window of `/system` opens
// there.
void TestARememberedWindowOfAFolderOutsideHomeOpensThere() {
  Rig rig([](Rig &made) { made.folders.Set("/system", {}); },
          {{.folder = "/system"}});
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 1) == "system"); });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R9: a remembered window of a folder that
// can't be read opens at Home.
void TestARememberedWindowOfAFolderThatIsGoneOpensAtHome() {
  Rig rig({}, {{.folder = "/system"}});
  rig.Loop().Then([&rig] { Expect(TitleOf(rig, 1) == "Home"); });
  rig.RunWithNothingRejected();
}

// jscpd:ignore-end
}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAddToSidebarPinsAFolderOutsideHome();
  TestARememberedWindowOfAFolderOutsideHomeOpensThere();
  TestARememberedWindowOfAFolderThatIsGoneOpensAtHome();
  TestSuperUpShowsTheEnclosingFolderWithTheFolderItCameFromSelected();
  TestTheEnclosingFolderItemShowsTheEnclosingFolder();
  TestEnclosingFolderIsDisabledAtTheRoot();
  TestEnclosingFolderIsDisabledInTheTrash();
  TestNewFolderIsDisabledInAFolderThatCannotBeRead();
  TestAFolderAboveTheTrashCannotBeRenamedOrTrashed();
  TestAReadOnlyFolderDisablesTheItemsThatChangeIt();
  TestAReadOnlyFolderTakesNoKeyThatChangesIt();
  TestAReadOnlyFolderTakesNoMenuPickThatChangesIt();
  TestAReadOnlyFolderTakesNoSlowClickThatRenames();
  TestBackToAWritableFolderEnablesTheItemsAgain();
  TestFilesOpensAWindowAndHasTheFourMenusOfTheMenusTable();
  TestNewWindowOpensAnotherAndIsNeverDisabled();
  TestAWindowTheDisplayRefusesOpensNothingAndFilesCarriesOn();
  TestCloseWindowClosesTheWindowThatLastHadTheFocus();
  TestAWindowClosedByItsButtonIsForgotten();
  TestReopenAlwaysOpensAWindow();
  TestF2StartsARenameAndEnterRenamesTheEntry();
  TestSuperZInTheRenameFieldUndoesItsTyping();
  TestSuperZInTheRenameFieldBeforeTypingChangesNothing();
  TestABadNameShowsItsMessageAndEscapeClosesTheField();
  TestNewFolderMakesTheFolderAndStartsItsRename();
  TestSuperBackSpaceMovesToTheTrashAndUndoPutsItBack();
  TestAddToSidebarPinsTheSelectedFolderAndRemoveUnpinsIt();
  TestPropertiesShowsOneWindowPerEntryAndEscapeClosesIt();
  TestEmptyTrashAsksAndItsButtonEmptiesTheTrash();
  TestTheEmptyTrashDialogBelongsToItsWindowAndClosesWithIt();
  TestCancelAndEscapeCloseTheEmptyTrashQuestionAndEmptyNothing();
  TestEnterDoesNothingInTheEmptyTrashQuestion();
  TestRememberedWindowsOpenAndTheirChangesAreRecorded();
  TestOpenShowsTheSelectedFolderAndBackReturns();
  TestGoToFolderShowsTheFolderTypedAndRefusesAnotherOne();
  TestAFailedNewFolderStartsNoRename();
  TestAMenuPickClosesTheRenameFieldAndClearsTheMessage();
  TestTabClosesTheRenameAndGoToFieldsWithoutEffect();
  TestWithNoWindowUndoAndEmptyTrashAreDisabled();
  TestAnAboutWindowAloneIsNoWindowForEmptyTrashAndCloseWindow();
  TestAClickElsewhereClosesTheRenameField();
  TestAClickElsewhereClosesTheGoToField();
  TestAChangeOfFolderClosesTheRenameAndGoToFields();
  TestAnotherClientsChangeReachesEveryWindowAndTheMenus();
  TestAChangeAfterFilesIsGoneReachesNothingOfIt();
  TestAReopenAfterFilesIsGoneReachesNothingOfIt();
  TestTheApplicationsStackHoldsNothingOfFilesAfterItIsGone();
  TestRenamingAPinnedFolderMovesItsPinAndTheOtherWindow();
  TestTrashingAPinnedFolderUnpinsItAndSendsTheOtherWindowUp();
  TestNewFolderEmptiesTheFilterAndAnotherWindowShowsTheFolder();
  TestDuplicateEmptiesTheFilterCopiesAndSelectsTheCopy();
  TestPutBackMovesATrashEntryHomeAndDeletesItsRecord();
  TestPutBackRefusesAnEntryInsideATrashedFolder();
  return check_status();
}
