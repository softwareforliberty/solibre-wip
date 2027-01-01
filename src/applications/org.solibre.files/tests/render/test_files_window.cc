// Covers: desktop R52, R53, R54, R55, R56, R69, R73, files-whole-filesystem R1,
// R3, R4, R10, R13
//
// Files' window over the whole scene worker: the toolkit's sends go to a
// `Worker` over the real Unicode edge and the shipped fonts. The sidebar, the
// toolbar, the header row and the list or the message are what the spec says,
// a selection restyles two rows in place, a click of count 2 opens
// a folder, and the home, empty and error cases match their references, each
// drawn after the window has shown another folder and come back.
#include <solibre/file-operations/ports.h>
#include "files_window.h"

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scene_probes.h"
#include "../../../../libraries/org.solibre.file-chooser/tests/support/fakes.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "core/command.h"
#include "core/layout.h"
#include "core/menu_state.h"
#include "core/scene_draw.h"
#include "core/scene_tree.h"
#include "core/system_ports.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "fakes.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/keysyms.h"
#include "window_fakes.h"

// The numbers are ids, sizes, times and the spec's boxes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
using solibre::display::DeviceBounds;
using solibre::display::Layout;
using solibre::display::ListProps;
using solibre::display::NodeId;
using solibre::display::SizeD;
using solibre::display::Tree;
using solibre::display::Variant;
using solibre::display::testing::BoxFileLine;
using solibre::display::testing::FolderToWrite;
using solibre::display::testing::Image;
using solibre::display::testing::MatchesReference;
using solibre::fileoperations::Entry;
using solibre::fileoperations::Kind;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::filechooser::testing::Document;
using solibre::filechooser::testing::FakeFolders;
using solibre::filechooser::testing::Folder;
using solibre::filechooser::testing::kHome;
using solibre::files::Command;
using solibre::files::FilesWindow;
using solibre::files::Selection;
using solibre::files::WindowRecord;
using solibre::files::testing::AddKindIcon;
using solibre::files::testing::FakeClock;
using solibre::files::testing::KeepingOwner;
using solibre::files::testing::kGoToFieldBackspaces;
using solibre::files::testing::WindowKit;
using solibre::testing::ButtonAbove;
using solibre::testing::ButtonHolding;
using solibre::testing::ButtonOf;
using solibre::testing::Expect;
using solibre::testing::InList;
using solibre::testing::ListOf;
using solibre::testing::NameColour;
using solibre::testing::RowButton;
using solibre::testing::RowTexts;
using solibre::testing::TextsOf;
using solibre::toolkit::testing::BoxOf;
// jscpd:ignore-end
using solibre::toolkit::testing::Click;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::StageOptions;

constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kDown = 0xff54;
constexpr std::uint32_t kUp = 0xff52;
constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kBackspace = 0xff08;
constexpr double kWidth = 800;
constexpr double kHeight = 480;
// The status bar's height, which the window's list leaves free.
constexpr double kStatusHeight = 24;
// Files' own bundle folder, whose icons the window shows.
const std::string kBundle = "/system/current/applications/files.app";
const std::array<const char *, 7> kPlaces = {
    "Home", "Desktop", "Documents", "Downloads", "Music", "Pictures", "Videos"};

// What the fake home folder is: listed, empty, or one that can't be read; or
// listed with a `downloads` folder holding `notes.txt`, with `sums.csv` as well
// for the smoke test's boxes (spreadsheet Smoke test).
enum class Home : std::uint8_t {
  kListed,
  kEmpty,
  kUnreadable,
  kDownloads,
  kDownloadsAndSums
};

// Files over a worker: a window on the fake home folder, which holds the six
// places as folders, more folders and some documents.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
  explicit Rig(Home shown = Home::kListed)
      : JoinedRig(StageOptions{.scale = 1,
                               .desktop = false,
                               .bundle = kBundle,
                               .screen_width = 1280,
                               .screen_height = 720}) {
    auto &icons = joined.loop->IconFiles();
    for (const char *icon : {"folder", "document", "text", "audio", "trash"}) {
      AddKindIcon(icons, icon);
    }
    std::vector<Entry> home;
    for (const char *place :
         {"desktop", "documents", "downloads", "music", "pictures", "videos"}) {
      home.push_back(Folder(place));
    }
    home.push_back(Document("notes.txt", 1500));
    home.push_back(
        Document("a-name-long-enough-to-need-an-ellipsis-in-a-row-"
                 "of-this-window-whatever-its-width.txt",
                 999999));
    home.push_back(Document("bad-\xFF-name", 12));
    home.push_back(Document(".hidden", 3));
    folders.Set(kHome, std::move(home));
    if (shown == Home::kEmpty) {
      folders.Set(kHome, {});
    } else if (shown == Home::kUnreadable) {
      folders.Fail(kHome, EACCES);
    }
    folders.Set(kHome + "/desktop", {});
    if (shown == Home::kDownloads) {
      folders.Set(kHome + "/downloads", {Document("notes.txt", 12)});
    } else if (shown == Home::kDownloadsAndSums) {
      folders.Set(kHome + "/downloads",
                  {Document("notes.txt", 12), Document("sums.csv", 19)});
    } else {
      folders.Fail(kHome + "/downloads", EACCES);
    }
    std::vector<Entry> documents;
    documents.reserve(40);
    for (int each = 0; each < 40; ++each) {
      documents.push_back(Document("file" + std::to_string(each) + ".txt",
                                   static_cast<std::uint64_t>(each) * 100));
    }
    folders.Set(kHome + "/documents", std::move(documents));
    folders.Set(kHome + "/music", {Folder("albums"), Document("song.ogg", 5)});
    folders.Set(kHome + "/music/albums", {Document("one.ogg", 7)});
    window =
        std::make_unique<FilesWindow>(joined.application, kit.services, owner,
                                      1, WindowRecord{.folder = kHome});
    joined.loop->WhenIdle([this] { return Worker().Settle(); });
    Expect(window->Open());
  }

  [[nodiscard]] const Tree &Scene() const {
    return Loop().Mirror().Committed(kWindow)->tree;
  }
  [[nodiscard]] Layout LaidOut() {
    return Worker().Laid(Scene(), SizeD{.width = kWidth, .height = kHeight});
  }

  FakeFolders folders;
  FakeClock clock;
  WindowKit kit{folders, clock};
  KeepingOwner owner;
  std::unique_ptr<FilesWindow> window;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// How many nodes the committed scene holds of a kind of properties.
template <typename Props>
std::size_t CountOf(const Tree &scene) {
  std::size_t count = 0;
  for (const NodeId id : scene.Ids()) {
    count += std::holds_alternative<Props>(scene.Find(id)->props) ? 1 : 0;
  }
  return count;
}

// A box of a node at the window's own place, which a row's is not: a row is
// placed from the list's frame.
solibre::display::RectF Placed(const Rig &rig, const Layout &layout,
                               NodeId node) {
  auto box = BoxOf(layout, node);
  if (InList(rig.Scene(), node)) {
    const auto list = BoxOf(layout, ListOf(rig.Scene()));
    box.x += list.x;
    box.y += list.y;
  }
  return box;
}

// A click on a node whose press the input made at `time_ms`.
void ClickNode(Rig &rig, NodeId node, std::uint64_t time_ms = 0) {
  Expect(node != 0);
  Click(rig.Worker(), Placed(rig, rig.LaidOut(), node), kWindow,
        time_ms * 1000);
}

void ClickPlace(Rig &rig, const std::string &place) {
  ClickNode(rig, ButtonHolding(rig.Scene(), place));
}

void ClickRow(Rig &rig, std::uint32_t row, std::uint64_t time_ms = 0) {
  ClickNode(rig, RowButton(rig.Scene(), row), time_ms);
}

void Press(Rig &rig, std::uint32_t keysym) {
  Expect(
      rig.Worker()
          .Core()
          .OnCore(worker_if::Key{
              .window = kWindow, .keysym = keysym, .text = "", .pressed = true})
          .has_value());
}

// The worker tells the window it is closed, as the close button does.
void TheWorkerClosesTheWindow(Rig &rig) {
  Expect(rig.Worker().Core().OnCore(worker_if::Close{kWindow}).has_value());
}

// Expects the owner told once of the close, and no folder read since `reads`.
void ExpectClosedOnceWithNoMoreReads(const Rig &rig, std::size_t reads) {
  Expect(rig.owner.closed == 1);
  Expect(rig.folders.reads.size() == reads);
}

void GiveFocus(Rig &rig) {
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Focus{.window = kWindow, .focused = true})
             .has_value());
}

// Whether the text node is the status bar's, which follows the selection.
bool IsStatusText(const Rig &rig, std::uint32_t text) {
  const auto *props = solibre::testing::TextOf(*rig.Scene().Find(text));
  return props != nullptr && props->text.contains(" item");
}

// The title the window has: the last the toolkit made it or set.
std::string LastTitle(const Rig &rig) {
  std::string title;
  for (const auto &message : rig.Loop().Sent()) {
    if (const auto *made = std::get_if<app::CreateWindow>(&message)) {
      title = made->title;
    } else if (const auto *set = std::get_if<app::SetTitle>(&message)) {
      title = set->title;
    }
  }
  return title;
}

// The shown folder's name: the window's title, and the last crumb of the path
// bar, which is a button outside the list (the sidebar's place of the same
// name is the other, for a place).
bool ToolbarShows(const Rig &rig, const std::string &title,
                  const std::string &crumb = "") {
  std::size_t crumbs = 0;
  for (const NodeId text :
       TextsOf(rig.Scene(), crumb.empty() ? title : crumb)) {
    crumbs += !InList(rig.Scene(), text) && ButtonAbove(rig.Scene(), text) != 0
                  ? 1
                  : 0;
  }
  return LastTitle(rig) == title && crumbs >= 1;
}

// Expects the toolbar to show Music, which was the last folder read.
void ExpectMusicIsOpen(const Rig &rig) {
  Expect(ToolbarShows(rig, "Music"));
  Expect(rig.folders.reads.back() == kHome + "/music");
}

// Covers: desktop R52, Files window: titled with the shown folder's name,
// 800 by 480, minimum 600 by 320, resizable; the title follows the folder.
void TestTheWindowIsTitledAndSizedAsTheSpecSays() {
  Rig rig;
  rig.Loop().Then([&rig] { ClickPlace(rig, "Music"); });
  Expect(rig.Run() == 1);

  std::optional<app::CreateWindow> create;
  for (const auto &message : rig.Loop().Sent()) {
    if (const auto *made = std::get_if<app::CreateWindow>(&message)) {
      create = *made;
    }
  }
  Expect(create.has_value());
  if (create) {
    Expect(create->title == "Home");
    Expect(create->width == 800 && create->height == 480);
    Expect(create->min_width == 600 && create->min_height == 320);
    Expect(create->resizable);
  }
  Expect(LastTitle(rig) == "Music");
  Expect(ToolbarShows(rig, "Music"));
  Expect(rig.Loop().Rejected().empty());
}

// Covers: desktop R55, Files window: the sidebar holds the seven places in
// order, and the shown one's button has the selected fill.
void TestTheSidebarHoldsTheSevenPlacesAndFillsTheShownOne() {
  Rig rig;
  rig.Loop().Then([&rig] { ClickPlace(rig, "Pictures"); });
  Expect(rig.Run() == 1);

  NodeId before = 0;
  for (const char *place : kPlaces) {
    const NodeId button = ButtonHolding(rig.Scene(), place);
    Expect(button != 0 && button > before);
    before = button;
    const bool shown = std::string(place) == "Pictures";
    Expect(ButtonOf(rig.Scene(), button).container.fill ==
           (shown ? "sidebar.item.fill.selected" : "sidebar.item"));
  }
  Expect(rig.folders.reads.back() == kHome + "/pictures");
}

// Covers: desktop R54, R56, Files window: the content is one header row and
// one list, or one message, after every change of folder, never two columns.
void TestEachFolderChangeLeavesOneHeaderRowAndOneListOrMessage() {
  Rig rig;
  const auto check = [&rig](bool list, const std::string &message) {
    const Tree &scene = rig.Scene();
    Expect(TextsOf(scene, "Name \xE2\x86\x91").size() == 1);
    Expect(TextsOf(scene, "Kind").size() == 1);
    Expect(TextsOf(scene, "Size").size() == 1);
    Expect(TextsOf(scene, "Modified").size() == 1);
    Expect(CountOf<ListProps>(scene) == (list ? 1U : 0U));
    Expect(message.empty() || TextsOf(scene, message).size() == 1);
  };
  rig.Loop().Then([&rig, &check] {
    check(true, "");
    ClickPlace(rig, "Desktop");
  });
  rig.Loop().Then([&rig, &check] {
    check(false, "This folder is empty");
    ClickPlace(rig, "Downloads");
  });
  rig.Loop().Then([&rig, &check] {
    check(false, "This folder can't be opened: Permission denied");
    ClickPlace(rig, "Home");
  });
  rig.Loop().Then([&rig, &check] {
    check(true, "");
    ClickPlace(rig, "Documents");
  });
  rig.Loop().Then([&check] { check(true, ""); });
  rig.RunWithNothingRejected();
}

// Covers: desktop R54, Files window: a row holds the icon, the name as it is
// shown, the kind and the size; names starting with a dot are left out.
void TestARowShowsItsNameKindAndSizeAndAHiddenNameIsLeftOut() {
  Rig rig;
  Expect(rig.Run() == 1);

  const Tree &scene = rig.Scene();
  Expect(
      RowTexts(scene, RowButton(scene, 0)) ==
      std::vector<std::string>{"desktop", "Folder", "0 items", "\xE2\x80\x94"});
  Expect(RowTexts(scene, RowButton(scene, 6)) ==
         std::vector<std::string>{"a-name-long-enough-to-need-an-ellipsis-in-"
                                  "a-row-of-this-window-whatever-its-width.txt",
                                  "Text", "1.0 MB", "\xE2\x80\x94"});
  Expect(RowTexts(scene, RowButton(scene, 7)) ==
         std::vector<std::string>{"bad-\xEF\xBF\xBD-name", "Document",
                                  "12 bytes", "\xE2\x80\x94"});
  Expect(
      RowTexts(scene, RowButton(scene, 8)) ==
      std::vector<std::string>{"notes.txt", "Text", "1.5 KB", "\xE2\x80\x94"});
  Expect(TextsOf(scene, ".hidden").empty());
  Expect(TextsOf(scene, "bad-\xFF-name").empty());
}

// The fill of a row's button.
std::string FillOfRow(const Rig &rig, std::uint32_t row) {
  return ButtonOf(rig.Scene(), RowButton(rig.Scene(), row)).container.fill;
}

// Whether `node` is the button or below it.
bool Within(const Tree &scene, NodeId node, NodeId button) {
  for (NodeId at = node; at != 0; at = scene.Find(at)->parent) {
    if (at == button) {
      return true;
    }
  }
  return false;
}

// The nodes added and removed, and the buttons and texts set, since the
// `mark`th message the toolkit sent.
struct Churn {
  std::size_t added = 0;
  std::size_t removed = 0;
  std::vector<std::uint32_t> buttons;
  std::vector<std::uint32_t> texts;
};

Churn ChurnSince(const Rig &rig, std::size_t mark) {
  Churn churn;
  const auto &sent = rig.Loop().Sent();
  for (std::size_t at = mark; at < sent.size(); ++at) {
    if (std::holds_alternative<app::NodeAdd>(sent.at(at))) {
      ++churn.added;
    } else if (std::holds_alternative<app::NodeRemove>(sent.at(at))) {
      ++churn.removed;
    } else if (const auto *button = std::get_if<app::SetButton>(&sent.at(at))) {
      churn.buttons.push_back(button->node);
    } else if (const auto *text = std::get_if<app::SetText>(&sent.at(at))) {
      churn.texts.push_back(text->node);
    }
  }
  return churn;
}

// Covers: desktop R55, Design changes to prove (List::OnRowDropped and Files'
// selection): a click, then Down, keep the same list and restyle exactly the
// old and the new rows, in place.
void TestAClickThenDownRestyleExactlyTheOldAndNewRowsInPlace() {
  Rig rig;
  rig.Loop().Then([&rig] { GiveFocus(rig); });
  rig.Loop().Then([&rig] {
    Expect(FillOfRow(rig, 0) == "list.row.fill");
    Expect(FillOfRow(rig, 1) == "list.row.fill");
    ClickRow(rig, 0);
  });
  std::size_t mark = 0;
  NodeId list = 0;
  NodeId first = 0;
  NodeId second = 0;
  rig.Loop().Then([&] {
    list = ListOf(rig.Scene());
    first = RowButton(rig.Scene(), 0);
    second = RowButton(rig.Scene(), 1);
    Expect(FillOfRow(rig, 0) == "list.row.fill.selected");
    Expect(FillOfRow(rig, 1) == "list.row.fill");
    mark = rig.Loop().Sent().size();
    Press(rig, kDown);
  });
  Expect(rig.Run() == 1);

  Expect(ListOf(rig.Scene()) == list);
  Expect(RowButton(rig.Scene(), 0) == first);
  Expect(RowButton(rig.Scene(), 1) == second);
  Expect(FillOfRow(rig, 0) == "list.row.fill");
  Expect(FillOfRow(rig, 1) == "list.row.fill.selected");
  const Churn churn = ChurnSince(rig, mark);
  Expect(churn.added == 0 && churn.removed == 0);
  Expect(churn.buttons == std::vector<std::uint32_t>{first, second} ||
         churn.buttons == std::vector<std::uint32_t>{second, first});
  for (const std::uint32_t text : churn.texts) {
    Expect(Within(rig.Scene(), text, first) ||
           Within(rig.Scene(), text, second) || IsStatusText(rig, text));
  }
  Expect(NameColour(rig.Scene(), second) == "list.row.text.selected");
  Expect(NameColour(rig.Scene(), first) == "text.body");
  Expect(rig.Loop().Rejected().empty());
}

// Lets 600 ms pass, so a slow click's wait is over.
void LetSlowClickFall(Rig &rig) {
  rig.Worker().Output().Advance(600'000);
  rig.joined.application.Post([] {});
}

// Covers: desktop R55, R73, Design changes to prove: a second click within
// 500 ms (of input time) lands on the same row, which was not rebuilt, and
// opens a folder; one after 500 ms only selects.
void TestASecondClickWithin500msLandsOnTheRowAndOpensItsFolder() {
  Rig rig;
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    ClickRow(rig, 3, 1000);
  });
  NodeId button = 0;
  rig.Loop().Then([&rig, &button] {
    button = RowButton(rig.Scene(), 3);
    ClickRow(rig, 3, 1600);
  });
  rig.Loop().Then([&rig, &button] {
    Expect(RowButton(rig.Scene(), 3) == button);
    Expect(FillOfRow(rig, 3) == "list.row.fill.selected");
    Expect(ToolbarShows(rig, "Home"));
    ClickRow(rig, 3, 1900);
  });
  rig.Loop().Then([&rig] {
    ExpectMusicIsOpen(rig);
    Expect(TextsOf(rig.Scene(), "albums").size() == 1);
    // The double click leaves no slow click to ask for a rename.
    LetSlowClickFall(rig);
  });
  rig.Loop().Then([&rig] { Expect(rig.owner.commands.empty()); });
  rig.RunWithNothingRejected();
}

// Covers: desktop R55, files-app R4, R45: Down with none selected selects the
// first row, Up the last of those that are, and Enter is the owner's rename,
// not an open, while Open opens the selected folder.
void TestTheKeysMoveTheSelectionAndEnterIsARenameNotAnOpen() {
  Rig rig;
  rig.Loop().Then([&rig] { ClickPlace(rig, "Music"); });
  rig.Loop().Then([&rig] { GiveFocus(rig); });
  rig.Loop().Then([&rig] { Press(rig, kDown); });
  rig.Loop().Then([&rig] {
    Expect(FillOfRow(rig, 0) == "list.row.fill.selected");
    Press(rig, kUp);
  });
  rig.Loop().Then([&rig] {
    Expect(FillOfRow(rig, 0) == "list.row.fill.selected");
    Press(rig, kReturn);
  });
  rig.Loop().Then([&rig] {
    Expect(rig.owner.commands == std::vector<Command>{Command::kRename});
    Expect(ToolbarShows(rig, "Music"));
    rig.window->OpenSelected();
  });
  rig.Loop().Then([&rig] {
    Expect(ToolbarShows(rig, "albums"));
    Expect(TextsOf(rig.Scene(), "one.ogg").size() == 1);
  });
  rig.RunWithNothingRejected();
}

// Covers: desktop R55: Back and Forward are disabled at the ends of the
// history, and move through it.
void TestBackAndForwardFollowTheHistoryAndAreDisabledAtItsEnds() {
  Rig rig;
  const auto enabled = [&rig](const char *button) {
    return rig.Scene().Find(ButtonHolding(rig.Scene(), button))->item.enabled;
  };
  rig.Loop().Then([&] {
    Expect(!enabled("\xE2\x80\xB9") && !enabled("\xE2\x80\xBA"));
    ClickPlace(rig, "Music");
  });
  rig.Loop().Then([&] {
    Expect(enabled("\xE2\x80\xB9") && !enabled("\xE2\x80\xBA"));
    ClickNode(rig, ButtonHolding(rig.Scene(), "\xE2\x80\xB9"));
  });
  rig.Loop().Then([&] {
    Expect(ToolbarShows(rig, "Home"));
    Expect(!enabled("\xE2\x80\xB9") && enabled("\xE2\x80\xBA"));
    ClickNode(rig, ButtonHolding(rig.Scene(), "\xE2\x80\xBA"));
  });
  rig.Loop().Then([&] {
    Expect(ToolbarShows(rig, "Music"));
    Expect(enabled("\xE2\x80\xB9") && !enabled("\xE2\x80\xBA"));
  });
  Expect(rig.Run() == 1);
}

// Covers: desktop R55, Design changes to prove, D46: a `rows-wanted` for the
// list of the folder just left, which comes in the turn of the click that
// left it, is built from that list's own listing: row 39 of 40, where the
// folder now shown has 2 rows, so a builder that read the shown folder's rows
// would read past them.
void TestARowsWantedForTheOldListAfterAFolderChangeGivesItsRows() {
  Rig rig;
  rig.Loop().Then([&rig] { ClickPlace(rig, "Documents"); });
  NodeId old_list = 0;
  rig.Loop().Then([&rig, &old_list] {
    old_list = ListOf(rig.Scene());
    Expect(TextsOf(rig.Scene(), "file9.txt").empty());
    ClickPlace(rig, "Music");
    Expect(rig.Worker().Output().ToApp(app::RowsWanted{
        .window = kWindow, .node = old_list, .first = 36, .last = 39}));
  });
  Expect(rig.Run() == 1);

  Expect(!TextsOf(rig.Scene(), "song.ogg").empty());
  Expect(TextsOf(rig.Scene(), "file9.txt").empty());
  Expect(ListOf(rig.Scene()) != old_list);
  Expect(rig.Loop().Rejected().empty());
}

// The window as first shown on a home folder of the kind, drawn whole.
Image DrawnFirst(Home shown) {
  Rig rig(shown);
  Expect(rig.Run() == 1);
  return rig.Worker().Drawn(
      rig.Scene(), SizeD{.width = kWidth, .height = kHeight}, Variant::kLight);
}

// The same, after the window has shown another kind of folder and come back
// by Back, so the header row and the list or message are each there once.
Image DrawnAfterAnother(Home shown, const std::string &other) {
  Rig rig(shown);
  rig.Loop().Then([&rig, &other] { ClickPlace(rig, other); });
  rig.Loop().Then(
      [&rig] { ClickNode(rig, ButtonHolding(rig.Scene(), "\xE2\x80\xB9")); });
  Expect(rig.Run() == 1);
  Expect(ToolbarShows(rig, "Home"));
  return rig.Worker().Drawn(
      rig.Scene(), SizeD{.width = kWidth, .height = kHeight}, Variant::kLight);
}

// Whether the images are the same, pixel for pixel, below the toolbar's 40
// units, whose Back and Forward buttons say where the window has been.
bool SameBelowTheToolbar(const Image &a, const Image &b) {
  if (a.width != b.width || a.height != b.height) {
    return false;
  }
  for (int y = 40; y < a.height; ++y) {
    for (int x = 0; x < a.width; ++x) {
      if (a.At(x, y) != b.At(x, y)) {
        return false;
      }
    }
  }
  return true;
}

// Covers: desktop R54, R56, R69, Reference cases: the home folder, the empty
// folder and the folder that can't be read, each drawn twice: as first shown,
// which is the reference, and after the window has shown another of the three
// and come back, which is the same below the toolbar.
void TestHomeEmptyAndErrorMatchTheirReferences() {
  struct Case {
    Home shown;
    const char *other;
    const char *reference;
  };
  const std::array<Case, 3> cases = {{{.shown = Home::kListed,
                                       .other = "Downloads",
                                       .reference = "files-home"},
                                      {.shown = Home::kEmpty,
                                       .other = "Documents",
                                       .reference = "files-empty"},
                                      {.shown = Home::kUnreadable,
                                       .other = "Documents",
                                       .reference = "files-error"}}};
  for (const auto &each : cases) {
    const Image first = DrawnFirst(each.shown);
    Expect(first.width == 800 && first.height == 480);
    Expect(MatchesReference(each.reference, first));
    const Image back = DrawnAfterAnother(each.shown, each.other);
    Expect(SameBelowTheToolbar(first, back));
  }
}

// One line of the boxes file: `<name> <x> <y> <width> <height>`, in the pixels
// of the window's content box at scale 2.
std::string BoxLine(const std::string &name,
                    const solibre::display::RectF &box) {
  const auto placed = DeviceBounds(box, 2);
  Expect(placed.width > 0 && placed.height > 0);
  return BoxFileLine(name, placed.x, placed.y, placed.width, placed.height);
}

// Covers: desktop R54, R55, text-editor R40, spreadsheet R31, Reference cases,
// Smoke test (files-boxes.txt): the `documents` row, the Back button and the
// sidebar's `Documents`, `Downloads` and `Trash`, and `notes.txt`'s and
// `sums.csv`'s rows in `downloads`, which `files browse`, `files trash`,
// `editor open` and `sheet open` click, are written by name in screen pixels at
// scale 2, and each is a box that has a size.
void TestTheSmokeTestsFilesBoxesAreThoseItClicks() {
  Rig rig;
  Expect(rig.Run() == 1);
  const Layout layout = rig.LaidOut();
  const Tree &scene = rig.Scene();
  // Folders come first, so `documents` is the second row of the home folder.
  std::string wanted;
  wanted += BoxLine("row-documents", Placed(rig, layout, RowButton(scene, 1)));
  wanted += BoxLine("back",
                    Placed(rig, layout, ButtonHolding(scene, "\xE2\x80\xB9")));
  wanted += BoxLine("sidebar-documents",
                    Placed(rig, layout, ButtonHolding(scene, "Documents")));
  wanted += BoxLine("sidebar-downloads",
                    Placed(rig, layout, ButtonHolding(scene, "Downloads")));
  wanted += BoxLine("sidebar-trash",
                    Placed(rig, layout, ButtonHolding(scene, "Trash")));
  // The Modified column, from its header down to the status bar: the dates
  // it shows change from one boot to the next, so the smoke test leaves it out
  // of every comparison.
  auto modified = Placed(rig, layout, ButtonHolding(scene, "Modified"));
  modified.height = kHeight - kStatusHeight - modified.y;
  wanted += BoxLine("modified", modified);
  Rig downloads(Home::kDownloadsAndSums);
  downloads.Loop().Then([&downloads] { ClickPlace(downloads, "Downloads"); });
  Expect(downloads.Run() == 1);
  wanted += BoxLine("row-notes", Placed(downloads, downloads.LaidOut(),
                                        RowButton(downloads.Scene(), 0)));
  wanted += BoxLine("row-sums", Placed(downloads, downloads.LaidOut(),
                                       RowButton(downloads.Scene(), 1)));
  if (const std::optional<std::string> folder = FolderToWrite()) {
    std::ofstream(*folder + "/files-boxes.txt") << wanted;
    return;
  }
  std::ifstream file("tests/smoke/references/files-boxes.txt");
  const std::string held((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
  Expect(held == wanted);
}

// Covers: text-editor R40, Reference cases (`files downloads`): Files' window
// on a `downloads` folder holding `notes.txt`.
void TestFilesDownloadsMatchesItsReference() {
  Rig rig(Home::kDownloads);
  rig.Loop().Then([&rig] { ClickPlace(rig, "Downloads"); });
  Expect(rig.Run() == 1);
  Expect(ToolbarShows(rig, "Downloads", "downloads"));
  Expect(MatchesReference(
      "files-downloads",
      rig.Worker().Drawn(rig.Scene(), SizeD{.width = kWidth, .height = kHeight},
                         Variant::kLight)));
}

// Covers: desktop R52: the window tells its owner when it has the focus and
// after it is closed, and a closed window is gone.
void TestTheWindowTellsItsOwnerOfItsFocusAndItsClosing() {
  Rig rig;
  rig.Loop().Then([&rig] { GiveFocus(rig); });
  rig.Loop().Then([&rig] {
    Expect(rig.owner.focused == 1 && rig.owner.closed == 0);
    rig.window->Close();
  });
  rig.Loop().Then([&rig] { Expect(rig.owner.closed == 1); });
  rig.RunWithNothingRejected();
}

// Covers: desktop R52: a window that has begun to close tells its owner once,
// however it was closed, and acts on nothing that reaches it after.
void TestAWindowClosedTwiceTellsItsOwnerOnce() {
  Rig rig;
  rig.Loop().Then([&rig] {
    rig.window->Close();
    TheWorkerClosesTheWindow(rig);
  });
  rig.Loop().Then([&rig] { Expect(rig.owner.closed == 1); });
  rig.RunWithNothingRejected();
}

// Covers: desktop R52, R55: a key or a click that reaches a window after its
// close does nothing, so it asks for no refresh of a window about to go.
void TestAKeyAfterTheCloseOpensNothing() {
  Rig rig;
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    ClickRow(rig, 3);
  });
  std::size_t reads = 0;
  rig.Loop().Then([&rig, &reads] {
    reads = rig.folders.reads.size();
    TheWorkerClosesTheWindow(rig);
    Press(rig, kReturn);
  });
  rig.Loop().Then(
      [&rig, &reads] { ExpectClosedOnceWithNoMoreReads(rig, reads); });
  rig.RunWithNothingRejected();
}

// Covers: desktop R55, R73: two clicks on a folder's row that reach Files in
// one turn, before the first's restyle is committed, open the folder.
void TestTwoClicksInOneTurnOpenTheFolder() {
  Rig rig;
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    ClickRow(rig, 3, 1000);
    ClickRow(rig, 3, 1017);
  });
  rig.Loop().Then([&rig] { ExpectMusicIsOpen(rig); });
  rig.RunWithNothingRejected();
}

// Covers: desktop R55, R73: a second click whose press came 17 ms after the
// first's is a double click and opens the folder, though Files handles it a
// turn later, as it does when it is busy with the first's restyle.
void TestASecondClickHandledLateButPressedInTimeOpensTheFolder() {
  Rig rig;
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    ClickRow(rig, 3, 1000);
  });
  rig.Loop().Then([&rig] {
    Expect(ToolbarShows(rig, "Home"));
    ClickRow(rig, 3, 1017);
  });
  rig.Loop().Then([&rig] { ExpectMusicIsOpen(rig); });
  rig.RunWithNothingRejected();
}

// Covers: desktop R52, R55: a click that reaches a window after its close
// does nothing: no folder is read and the owner hears of the close once.
void TestAClickAfterTheCloseOpensNothing() {
  Rig rig;
  rig.Loop().Then([&rig] { GiveFocus(rig); });
  std::size_t reads = 0;
  rig.Loop().Then([&rig, &reads] {
    reads = rig.folders.reads.size();
    TheWorkerClosesTheWindow(rig);
    ClickRow(rig, 3, 1000);
    ClickRow(rig, 3, 1017);
  });
  rig.Loop().Then(
      [&rig, &reads] { ExpectClosedOnceWithNoMoreReads(rig, reads); });
  rig.RunWithNothingRejected();
}

// Covers: desktop R55, R73: a third click on the old list, in the turn of the
// double click that opened the folder, reads nothing more and leaves the new
// folder shown.
void TestAThirdClickOnTheOldListInTheDoubleClicksTurnChangesNothing() {
  Rig rig;
  std::size_t reads = 0;
  rig.Loop().Then([&rig, &reads] {
    GiveFocus(rig);
    reads = rig.folders.reads.size();
    ClickRow(rig, 3, 1000);
    ClickRow(rig, 3, 1017);
    ClickRow(rig, 1, 1034);
  });
  rig.Loop().Then([&rig, &reads] {
    Expect(ToolbarShows(rig, "Music"));
    Expect(rig.folders.reads.size() == reads + 1);
    Expect(FillOfRow(rig, 0) == "list.row.fill");
    Expect(FillOfRow(rig, 1) == "list.row.fill");
  });
  rig.RunWithNothingRejected();
}

// The paths the app has asked the core to open, in order.
std::vector<std::string> Opened(const Rig &rig) {
  std::vector<std::string> paths;
  for (const auto &message : rig.Loop().Sent()) {
    if (const auto *open = std::get_if<app::OpenDocument>(&message)) {
      paths.push_back(open->path);
    }
  }
  return paths;
}

constexpr std::uint32_t kBadNameRow = 7;
constexpr std::uint32_t kNotesRow = 8;

// Selects the notes row, and clicks it again a second later.
void ClickTheNotesRowTwiceSlowly(Rig &rig) {
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    ClickRow(rig, kNotesRow, 1000);
  });
  rig.Loop().Then([&rig] { ClickRow(rig, kNotesRow, 2000); });
}

// Covers: text-editor R17: a second click, of count 2, on a document row sends
// `open-document` with its path and leaves the folder shown.
void TestADoubleClickOnADocumentSendsItsPath() {
  Rig rig;
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    ClickRow(rig, kNotesRow, 1000);
  });
  rig.Loop().Then([&rig] {
    Expect(Opened(rig).empty());
    ClickRow(rig, kNotesRow, 1017);
  });
  rig.Loop().Then([&rig] {
    Expect(Opened(rig) == std::vector<std::string>{kHome + "/notes.txt"});
    Expect(ToolbarShows(rig, "Home"));
  });
  rig.RunWithNothingRejected();
}

// Covers: text-editor R17, files-app R45: Open on a selected document sends
// its path.
void TestOpenOnADocumentSendsItsPath() {
  Rig rig;
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    ClickRow(rig, kNotesRow, 1000);
  });
  rig.Loop().Then([&rig] {
    rig.joined.application.Post([&rig] { rig.window->OpenSelected(); });
  });
  rig.Loop().Then([&rig] {
    Expect(Opened(rig) == std::vector<std::string>{kHome + "/notes.txt"});
  });
  rig.RunWithNothingRejected();
}

// Covers: text-editor R17: a name that isn't valid UTF-8 and a folder send
// nothing.
void TestABadNameAndAFolderSendNothing() {
  Rig rig;
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    ClickRow(rig, kBadNameRow, 1000);
    ClickRow(rig, kBadNameRow, 1017);
  });
  rig.Loop().Then([&rig] {
    Press(rig, kReturn);
    ClickRow(rig, 3, 5000);
    ClickRow(rig, 3, 5017);
  });
  rig.Loop().Then([&rig] {
    Expect(Opened(rig).empty());
    ExpectMusicIsOpen(rig);
  });
  rig.RunWithNothingRejected();
}

constexpr std::uint32_t kEscape = 0xff1b;

void PressText(Rig &rig, const std::string &text) {
  for (const char letter : text) {
    Expect(
        rig.Worker()
            .Core()
            .OnCore(worker_if::Key{.window = kWindow,
                                   .keysym = static_cast<std::uint32_t>(letter),
                                   .text = std::string(1, letter),
                                   .pressed = true})
            .has_value());
  }
}

// The fields of the committed scene, in the order they were made.
std::vector<solibre::display::FieldProps> FieldsOf(const Rig &rig) {
  std::vector<solibre::display::FieldProps> fields;
  for (const NodeId id : rig.Scene().Ids()) {
    if (const auto *field = std::get_if<solibre::display::FieldProps>(
            &rig.Scene().Find(id)->props)) {
      fields.push_back(*field);
    }
  }
  return fields;
}

// Covers: files-app R14, R26, R30, Window: the toolbar's path bar shows the
// shown folder, the filter field is there, placeholder `Filter`, out of the
// window's first focus, and the status bar counts the shown rows and their
// documents' bytes.
void TestTheToolbarHasAFilterOutOfFirstFocusAndTheStatusBarCounts() {
  Rig rig;
  Expect(rig.Run() == 1);

  const auto fields = FieldsOf(rig);
  Expect(fields.size() == 1);
  Expect(fields.at(0).placeholder == "Filter");
  Expect(!fields.at(0).first_focus);
  Expect(ToolbarShows(rig, "Home"));
  Expect(TextsOf(rig.Scene(), "9 items, 1.0 MB").size() == 1);
}

// Covers: toolkit-polish R34: the status bar's text is one `Label` that grows
// and is centered, in a small full-width bar.
void TestTheStatusTextIsAGrowingCenteredLabelInASmallBar() {
  Rig rig;
  Expect(rig.Run() == 1);

  const auto texts = TextsOf(rig.Scene(), "9 items, 1.0 MB");
  Expect(texts.size() == 1);
  if (texts.size() != 1) {
    return;
  }
  const auto *label = rig.Scene().Find(texts.at(0));
  Expect(solibre::testing::TextOf(*label)->align ==
         solibre::display::protocol::app::TextAlign::kCentre);
  Expect(label->item.grow == 1);
  constexpr int kSmallBar = 22;
  constexpr int kDepth = 4;
  bool in_small_bar = false;
  NodeId above = texts.at(0);
  for (int step = 0; step < kDepth && above != 0; ++step) {
    in_small_bar =
        in_small_bar || rig.Scene().Find(above)->item.height == kSmallBar;
    above = rig.Scene().Find(above)->parent;
  }
  Expect(in_small_bar);
}

// Lets `milliseconds` pass for the window's timers, and the worker draw.
void LetTimePass(Rig &rig, std::int64_t milliseconds) {
  rig.Loop().Then([&rig, milliseconds] {
    rig.Worker().Output().Advance(milliseconds * 1000);
    for (int turn = 0; turn < 3 && rig.Worker().Settle(); ++turn) {
    }
    rig.joined.application.Post([] {});
  });
}

// Gives the window the focus, then the filter field its focus.
void FocusTheFilter(Rig &rig) {
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    rig.joined.application.Post([&rig] { rig.window->FocusFilter(); });
  });
}

// Gives the window the focus, opens Go to Folder's field and waits for it.
void OpenTheGoToField(Rig &rig) {
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    rig.joined.application.Post([&rig] { rig.window->OpenGoTo(); });
  });
  LetTimePass(rig, 100);
}

// Presses Enter, and waits for the turn the field's handler is left to.
void PressEnterAndWait(Rig &rig) {
  LetTimePass(rig, 10);
  rig.Loop().Then([&rig] { Press(rig, kReturn); });
  LetTimePass(rig, 100);
}

// Covers: files-app R30, R43, R44: the filter field takes its focus by Filter,
// narrows the rows to the names that contain its text, and Escape empties it.
void TestTheFilterNarrowsTheRowsAndEscapeEmptiesIt() {
  Rig rig;
  FocusTheFilter(rig);
  rig.Loop().Then([&rig] { PressText(rig, "NOTES"); });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    Expect(TextsOf(rig.Scene(), "1 item, 1.5 KB").size() == 1);
    Expect(TextsOf(rig.Scene(), "notes.txt").size() == 1);
    Press(rig, kEscape);
  });
  rig.Loop().Then([&rig] {
    Expect(TextsOf(rig.Scene(), "9 items, 1.0 MB").size() == 1);
    Expect(FieldsOf(rig).at(0).text.empty());
  });
  rig.RunWithNothingRejected();
}

// How many regions the committed scene holds: the filter's clear button is
// one while the field holds text.
std::size_t RegionCount(const Rig &rig) {
  std::size_t count = 0;
  for (const NodeId id : rig.Scene().Ids()) {
    if (std::holds_alternative<solibre::display::RegionProps>(
            rig.Scene().Find(id)->props)) {
      ++count;
    }
  }
  return count;
}

// Covers: toolkit-parts R23, R22: the filter shows a clear button while it
// holds text, and none once it is emptied.
void TestTheFilterShowsAClearButtonWhileItHoldsText() {
  Rig rig;
  FocusTheFilter(rig);
  std::size_t without = 0;
  rig.Loop().Then([&rig, &without] {
    without = RegionCount(rig);
    PressText(rig, "NOTES");
  });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig, &without] {
    Expect(RegionCount(rig) == without + 1);
    Press(rig, kEscape);
  });
  rig.Loop().Then([&rig, &without] { Expect(RegionCount(rig) == without); });
  rig.RunWithNothingRejected();
}

// Covers: files-app R4: a click on the row selected before it, with no other
// click or key for 500 ms, asks the owner to rename.
void TestASlowClickOnTheSelectedRowAsksForARename() {
  Rig rig;
  ClickTheNotesRowTwiceSlowly(rig);
  rig.Loop().Then([&rig] {
    Expect(rig.owner.commands.empty());
    LetSlowClickFall(rig);
  });
  rig.Loop().Then([&rig] {
    Expect(rig.owner.commands == std::vector<Command>{Command::kRename});
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R4: a key within the 500 ms cancels the slow click's
// rename.
void TestAKeyWithin500msCancelsTheSlowClick() {
  Rig rig;
  ClickTheNotesRowTwiceSlowly(rig);
  rig.Loop().Then([&rig] { Press(rig, kDown); });
  rig.Loop().Then([&rig] { LetSlowClickFall(rig); });
  rig.Loop().Then([&rig] { Expect(rig.owner.commands.empty()); });
  rig.RunWithNothingRejected();
}

// Covers: files-app R16: a press with text selects the first row whose name
// starts with it, without regard to case.
void TestTypingSelectsTheFirstRowThatStartsWithIt() {
  Rig rig;
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    PressText(rig, "N");
  });
  rig.Loop().Then([&rig] {
    Expect(FillOfRow(rig, kNotesRow) == "list.row.fill.selected");
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R12, Window: what is selected is a folder, a document or
// nothing, and Raise asks the core to raise the window.
void TestTheSelectionKindIsNoneFolderOrDocumentAndTheWindowRaises() {
  Rig rig;
  rig.Loop().Then([&rig] {
    Expect(rig.window->SelectionKind() == Selection::kNone);
    ClickRow(rig, 0);
  });
  rig.Loop().Then([&rig] {
    Expect(rig.window->SelectionKind() == Selection::kFolder);
    ClickRow(rig, kNotesRow);
  });
  rig.Loop().Then([&rig] {
    Expect(rig.window->SelectionKind() == Selection::kDocument);
    Expect(rig.window->SelectedName() ==
           std::optional<std::string>("notes.txt"));
    rig.joined.application.Post([&rig] { rig.window->Raise(); });
  });
  rig.Loop().Then([&rig] {
    Expect(!solibre::toolkit::testing::Sent<app::RaiseWindow>(rig).empty());
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R30, R44: a click on a row takes the focus off the filter
// field, so the keys act on the list.
void TestARowClickTakesTheFocusOffTheFilter() {
  Rig rig;
  FocusTheFilter(rig);
  rig.Loop().Then([&rig] { ClickRow(rig, 0); });
  rig.Loop().Then([&rig] { PressText(rig, "N"); });
  rig.Loop().Then([&rig] {
    Expect(FillOfRow(rig, kNotesRow) == "list.row.fill.selected");
    Expect(FieldsOf(rig).at(0).text.empty());
  });
  rig.RunWithNothingRejected();
}

// jscpd:ignore-start (a case's keys, as its neighbors')
// Covers: files-app R30: Escape in the filter empties it and takes its focus,
// so the next typing is the list's own and not the filter's.
void TestEscapeTakesTheFocusOffTheFilter() {
  Rig rig;
  FocusTheFilter(rig);
  rig.Loop().Then([&rig] { PressText(rig, "NOTES"); });
  rig.Loop().Then([&rig] { Press(rig, kEscape); });
  rig.Loop().Then([&rig] { PressText(rig, "m"); });
  rig.Loop().Then([&rig] { Expect(FieldsOf(rig).at(0).text.empty()); });
  rig.RunWithNothingRejected();
}

// Covers: files-app R30: clearing the filter, as a command that changes the
// folder does, empties it, lists every row again and takes its focus.
void TestClearingTheFilterEmptiesItAndTakesItsFocus() {
  Rig rig;
  FocusTheFilter(rig);
  rig.Loop().Then([&rig] { PressText(rig, "NOTES"); });
  rig.Loop().Then([&rig] {
    Expect(TextsOf(rig.Scene(), "1 item, 1.5 KB").size() == 1);
    rig.joined.application.Post([&rig] { rig.window->ClearFilter(); });
  });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    Expect(TextsOf(rig.Scene(), "9 items, 1.0 MB").size() == 1);
    PressText(rig, "m");
  });
  rig.Loop().Then([&rig] { Expect(FieldsOf(rig).at(0).text.empty()); });
  rig.RunWithNothingRejected();
}

// Covers: desktop R52: a window is its dialogs' owner once it is open.
void TestAnOpenWindowIsItsDialogsOwner() {
  Rig rig;
  rig.Loop().Then([&rig] { Expect(rig.window->AsOwner().has_value()); });
  rig.RunWithNothingRejected();
}

// jscpd:ignore-end
// Covers: files-app R30: a change of folder empties the filter field.
void TestAChangeOfFolderEmptiesTheFilterField() {
  Rig rig;
  FocusTheFilter(rig);
  rig.Loop().Then([&rig] { PressText(rig, "m"); });
  rig.Loop().Then([&rig] {
    Expect(FieldsOf(rig).at(0).text == "m");
    ClickPlace(rig, "Music");
  });
  rig.Loop().Then([&rig] {
    ExpectMusicIsOpen(rig);
    Expect(FieldsOf(rig).at(0).text.empty());
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R6, R5: F2's rename field opens on the selected row once
// it is built, a name with a slash is told, and Enter hands the new name to the
// owner and ends the field.
void TestTheRenameFieldOpensIsCheckedAndCommitted() {
  Rig rig;
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    ClickRow(rig, kNotesRow);
  });
  rig.Loop().Then([&rig] {
    rig.joined.application.Post([&rig] { rig.window->StartRename(); });
  });
  LetTimePass(rig, 100);
  rig.Loop().Then([&rig] {
    Expect(rig.window->FieldOpen());
    Expect(rig.window->GetBrowser().Message().empty());
    PressText(rig, "/");
  });
  LetTimePass(rig, 10);
  rig.Loop().Then([&rig] {
    Expect(TextsOf(rig.Scene(), "A name can't contain /").size() == 1);
    Press(rig, kBackspace);
  });
  LetTimePass(rig, 10);
  rig.Loop().Then([&rig] {
    Expect(TextsOf(rig.Scene(), "A name can't contain /").empty());
    PressText(rig, "x");
  });
  PressEnterAndWait(rig);
  rig.Loop().Then([&rig] {
    Expect(!rig.window->FieldOpen());
    Expect(rig.owner.renames.size() == 1);
    Expect(rig.owner.renames.at(0).old_name == "notes.txt");
    Expect(rig.owner.renames.at(0).new_name == "notes.txtx");
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R15: Go to Folder's field takes the path bar's place, and
// closing the field gives the path bar back.
void TestGoToFolderTakesThePathBarsPlaceAndGivesItBack() {
  Rig rig;
  OpenTheGoToField(rig);
  rig.Loop().Then([&rig] {
    Expect(rig.window->FieldOpen());
    rig.joined.application.Post([&rig] { rig.window->CloseFields(); });
  });
  LetTimePass(rig, 10);
  rig.Loop().Then([&rig] {
    Expect(!rig.window->FieldOpen());
    Expect(ToolbarShows(rig, "Home"));
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R17: a page is the rows the list shows, after the window is
// resized: its height less the toolbar, the header row and the status bar.
void TestAPageIsTheRowsTheResizedListShows() {
  constexpr std::uint32_t kPageDown = 0xff56;
  Rig rig;
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    // Room for three rows below the toolbar, the header and the status bar.
    Expect(rig.Worker()
               .Core()
               .OnCore(worker_if::Resize{.window = kWindow,
                                         .width = 800,
                                         .height = 40 + 28 + 28 * 3 + 24})
               .has_value());
  });
  rig.Loop().Then([&rig] { ClickRow(rig, 0); });
  rig.Loop().Then([&rig] { Press(rig, kPageDown); });
  rig.Loop().Then([&rig] {
    Expect(rig.window->SelectedName() == std::optional<std::string>("music"));
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R16, R17, R41; toolkit-parts R9: End is the list's key, so
// it selects the last row and, as any key of the window, ends the status
// bar's message.
void TestTheListsEndKeySelectsTheLastRowAndEndsTheMessage() {
  constexpr std::uint32_t kEnd = 0xff57;
  Rig rig;
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    rig.window->SetMessage("A message");
  });
  rig.Loop().Then([&rig] {
    Expect(solibre::testing::TextsOf(rig.Scene(), "A message").size() == 1);
    Press(rig, kEnd);
  });
  rig.Loop().Then([&rig] {
    const solibre::filechooser::Browser &browser = rig.window->GetBrowser();
    Expect(browser.SelectedRow() ==
           std::optional<std::size_t>(browser.Shown()->Count() - 1));
    Expect(solibre::testing::TextsOf(rig.Scene(), "A message").empty());
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R15: Enter in Go to Folder's field shows the folder it
// names and ends the field.
void TestGoToFolderShowsTheFolderItNames() {
  Rig rig;
  OpenTheGoToField(rig);
  rig.Loop().Then([&rig] { PressText(rig, "/music"); });
  PressEnterAndWait(rig);
  rig.Loop().Then([&rig] {
    Expect(!rig.window->FieldOpen());
    ExpectMusicIsOpen(rig);
  });
  rig.RunWithNothingRejected();
}

// Goes to the absolute `path` by Go to Folder, whose field opens holding the
// shown folder: the field is emptied first.
void GoToPath(Rig &rig, const std::string &path) {
  OpenTheGoToField(rig);
  rig.Loop().Then([&rig, path] {
    for (int press = 0; press < kGoToFieldBackspaces; ++press) {
      Press(rig, kBackspace);
    }
    PressText(rig, path);
  });
  PressEnterAndWait(rig);
}

// Covers: files-whole-filesystem R1, R4: the Computer place shows `/`, titled
// Computer, and its button has the selected fill.
void TestTheComputerPlaceShowsTheRootAndFillsItsButton() {
  Rig rig;
  rig.folders.Set("/", {Folder("system"), Folder("users")});
  rig.Loop().Then([&rig] { ClickPlace(rig, "Computer"); });
  Expect(rig.Run() == 1);

  const NodeId button = ButtonHolding(rig.Scene(), "Computer");
  Expect(button != 0);
  Expect(ButtonOf(rig.Scene(), button).container.fill ==
         "sidebar.item.fill.selected");
  Expect(LastTitle(rig) == "Computer");
  Expect(rig.folders.reads.back() == "/");
}

// Covers: files-whole-filesystem R1: Go to Folder shows a folder outside the
// home folder, titled by its name.
void TestGoToFolderShowsAFolderOutsideHome() {
  Rig rig;
  rig.folders.Set("/system/current", {Folder("bin")});
  GoToPath(rig, "/system/current");
  rig.Loop().Then([&rig] {
    Expect(ToolbarShows(rig, "current"));
    Expect(rig.folders.reads.back() == "/system/current");
  });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R3, R4: the home folder is titled Home after
// a folder outside it, and its path bar starts at Home, so the only Computer
// is the sidebar's.
void TestTheHomeFolderIsTitledHomeWithAPathBarFromHome() {
  Rig rig;
  rig.folders.Set("/system/current", {});
  GoToPath(rig, "/system/current");
  GoToPath(rig, kHome);
  rig.Loop().Then([&rig] {
    Expect(ToolbarShows(rig, "Home"));
    Expect(TextsOf(rig.Scene(), "Computer").size() == 1);
  });
  rig.RunWithNothingRejected();
}

// The widths of Back, Forward and the filter field, laid out at the window's
// least width.
std::array<double, 3> ToolbarControlWidths(Rig &rig) {
  constexpr double kLeastWidth = 600;
  const Layout layout = rig.Worker().Laid(
      rig.Scene(), SizeD{.width = kLeastWidth, .height = kHeight});
  NodeId field = 0;
  for (const NodeId id : rig.Scene().Ids()) {
    if (std::holds_alternative<solibre::display::FieldProps>(
            rig.Scene().Find(id)->props)) {
      field = id;
    }
  }
  Expect(field != 0);
  return {BoxOf(layout, ButtonHolding(rig.Scene(), "\xE2\x80\xB9")).width,
          BoxOf(layout, ButtonHolding(rig.Scene(), "\xE2\x80\xBA")).width,
          BoxOf(layout, field).width};
}

// Covers: files-app R14: a path bar too long for the toolbar takes the whole
// shortfall, so Back, Forward and the filter field keep their widths.
void TestALongPathBarLeavesBackForwardAndTheFilterTheirWidths() {
  Rig rig;
  const std::string deep =
      "/a-folder-with-a-long-name/another-folder-with-a-long-name/"
      "yet-another-folder-with-a-long-name/the-last-folder-with-a-long-name";
  rig.folders.Set(deep, {});
  std::array<double, 3> at_home{};
  rig.Loop().Then([&rig, &at_home] { at_home = ToolbarControlWidths(rig); });
  GoToPath(rig, deep);
  rig.Loop().Then([&rig, &at_home] {
    Expect(ToolbarShows(rig, "the-last-folder-with-a-long-name"));
    const auto deep_widths = ToolbarControlWidths(rig);
    Expect(at_home.at(0) > 0);
    Expect(deep_widths.at(0) == at_home.at(0));
    Expect(deep_widths.at(1) == at_home.at(1));
    Expect(deep_widths.at(2) == at_home.at(2));
  });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R10: a folder that can't be read shows why.
void TestAnUnreadableFolderShowsWhyItCannotBeOpened() {
  Rig rig;
  rig.folders.Fail("/virtual/processes/1/fd", EACCES);
  GoToPath(rig, "/virtual/processes/1/fd");
  rig.Loop().Then([&rig] {
    Expect(
        TextsOf(rig.Scene(), "This folder can't be opened: Permission denied")
            .size() == 1);
  });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R13: a click of count 2 on a device row
// sends no `open-document`, and leaves the folder shown.
void TestADoubleClickOnADeviceSendsNothing() {
  Rig rig;
  rig.folders.Set("/virtual/devices",
                  {Entry{.name = "zero", .kind = Kind::kOther}});
  GoToPath(rig, "/virtual/devices");
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    ClickRow(rig, 0, 1000);
    ClickRow(rig, 0, 1017);
  });
  rig.Loop().Then([&rig] {
    Expect(Opened(rig).empty());
    Expect(ToolbarShows(rig, "devices"));
  });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R7: Super+Up is the owner's Enclosing Folder.
void TestSuperUpIsTheOwnersEnclosingFolder() {
  Rig rig;
  rig.Loop().Then([&rig] { GiveFocus(rig); });
  rig.Loop().Then([&rig] {
    Press(rig, solibre::display::keysym::kSuperLeft);
    Press(rig, kUp);
  });
  rig.Loop().Then([&rig] {
    Expect(rig.owner.commands ==
           std::vector<Command>{Command::kEnclosingFolder});
  });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R7: GoEnclosing shows the parent of the
// shown folder, and Back returns to the folder.
void TestGoEnclosingShowsTheParentAndBackReturns() {
  Rig rig;
  rig.folders.Set("/system", {Folder("current")});
  rig.folders.Set("/system/current", {});
  GoToPath(rig, "/system/current");
  rig.Loop().Then([&rig] { rig.window->GoEnclosing(); });
  rig.Loop().Then([&rig] {
    Expect(ToolbarShows(rig, "system"));
    rig.window->GoBack();
  });
  rig.Loop().Then([&rig] { Expect(ToolbarShows(rig, "current")); });
  rig.RunWithNothingRejected();
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestSuperUpIsTheOwnersEnclosingFolder();
  TestGoEnclosingShowsTheParentAndBackReturns();
  TestTheComputerPlaceShowsTheRootAndFillsItsButton();
  TestGoToFolderShowsAFolderOutsideHome();
  TestALongPathBarLeavesBackForwardAndTheFilterTheirWidths();
  TestTheHomeFolderIsTitledHomeWithAPathBarFromHome();
  TestAnUnreadableFolderShowsWhyItCannotBeOpened();
  TestADoubleClickOnADeviceSendsNothing();
  TestADoubleClickOnADocumentSendsItsPath();
  TestOpenOnADocumentSendsItsPath();
  TestABadNameAndAFolderSendNothing();
  TestTheWindowIsTitledAndSizedAsTheSpecSays();
  TestTheSidebarHoldsTheSevenPlacesAndFillsTheShownOne();
  TestEachFolderChangeLeavesOneHeaderRowAndOneListOrMessage();
  TestARowShowsItsNameKindAndSizeAndAHiddenNameIsLeftOut();
  TestAClickThenDownRestyleExactlyTheOldAndNewRowsInPlace();
  TestASecondClickWithin500msLandsOnTheRowAndOpensItsFolder();
  TestTheKeysMoveTheSelectionAndEnterIsARenameNotAnOpen();
  TestBackAndForwardFollowTheHistoryAndAreDisabledAtItsEnds();
  TestARowsWantedForTheOldListAfterAFolderChangeGivesItsRows();
  TestHomeEmptyAndErrorMatchTheirReferences();
  TestTheSmokeTestsFilesBoxesAreThoseItClicks();
  TestFilesDownloadsMatchesItsReference();
  TestTheWindowTellsItsOwnerOfItsFocusAndItsClosing();
  TestAWindowClosedTwiceTellsItsOwnerOnce();
  TestAKeyAfterTheCloseOpensNothing();
  TestTwoClicksInOneTurnOpenTheFolder();
  TestASecondClickHandledLateButPressedInTimeOpensTheFolder();
  TestAClickAfterTheCloseOpensNothing();
  TestAThirdClickOnTheOldListInTheDoubleClicksTurnChangesNothing();
  TestTheToolbarHasAFilterOutOfFirstFocusAndTheStatusBarCounts();
  TestTheStatusTextIsAGrowingCenteredLabelInASmallBar();
  TestTheFilterNarrowsTheRowsAndEscapeEmptiesIt();
  TestTheFilterShowsAClearButtonWhileItHoldsText();
  TestASlowClickOnTheSelectedRowAsksForARename();
  TestAKeyWithin500msCancelsTheSlowClick();
  TestTypingSelectsTheFirstRowThatStartsWithIt();
  TestTheSelectionKindIsNoneFolderOrDocumentAndTheWindowRaises();
  TestARowClickTakesTheFocusOffTheFilter();
  TestEscapeTakesTheFocusOffTheFilter();
  TestClearingTheFilterEmptiesItAndTakesItsFocus();
  TestAnOpenWindowIsItsDialogsOwner();
  TestAChangeOfFolderEmptiesTheFilterField();
  TestTheRenameFieldOpensIsCheckedAndCommitted();
  TestGoToFolderTakesThePathBarsPlaceAndGivesItBack();
  TestAPageIsTheRowsTheResizedListShows();
  TestTheListsEndKeySelectsTheLastRowAndEndsTheMessage();
  TestGoToFolderShowsTheFolderItNames();
  return check_status();
}
