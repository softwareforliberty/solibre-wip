// Covers: desktop R52, R53, R54, R55, R56, R69, R73
//
// Files' window over the whole scene worker: the toolkit's sends go to a
// `Worker` over the real Unicode edge and the shipped fonts. The sidebar, the
// toolbar, the header row and the list or the message are what the spec says,
// a selection restyles two rows in place, a click of count 2 opens
// a folder, and the home, empty and error cases match their references, each
// drawn after the window has shown another folder and come back.
#include "files_window.h"

#include <algorithm>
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

#include "../../org.solibre.display/render/reference.h"
#include "../../org.solibre.toolkit/loopback_platform.h"
#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "browse/core/files_ports.h"
#include "core/layout.h"
#include "core/scene_draw.h"
#include "core/scene_tree.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "fakes.h"
#include "protocol/app.h"
#include "protocol/worker.h"

// The numbers are ids, sizes, times and the spec's boxes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
using solibre::display::ButtonProps;
using solibre::display::DeviceBounds;
using solibre::display::Layout;
using solibre::display::ListProps;
using solibre::display::Node;
using solibre::display::NodeId;
using solibre::display::SizeD;
using solibre::display::TextProps;
using solibre::display::Tree;
using solibre::display::Variant;
using solibre::display::testing::BoxFileLine;
using solibre::display::testing::FolderToWrite;
using solibre::display::testing::Image;
using solibre::display::testing::MatchesReference;
using solibre::files::Entry;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::files::FilesWindow;
using solibre::files::testing::Document;
using solibre::files::testing::FakeFolders;
using solibre::files::testing::Folder;
using solibre::files::testing::kHome;
using solibre::testing::Expect;
using solibre::toolkit::testing::BoxOf;
// jscpd:ignore-end
using solibre::toolkit::testing::Click;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::StageOptions;

constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kDown = 0xff54;
constexpr std::uint32_t kUp = 0xff52;
constexpr std::uint32_t kReturn = 0xff0d;
constexpr double kWidth = 720;
constexpr double kHeight = 480;
// Files' own bundle folder, whose icons the window shows.
const std::string kBundle = "/system/current/applications/files.app";
const std::array<const char *, 7> kPlaces = {
    "Home", "Desktop", "Documents", "Downloads", "Music", "Pictures", "Videos"};

// What the fake home folder is: listed, empty, or one that can't be read.
enum class Home : std::uint8_t { kListed, kEmpty, kUnreadable, kDownloads };

// Files over a worker: a window on the fake home folder, which holds the six
// places as folders, more folders and some documents.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
  explicit Rig(Home shown = Home::kListed)
      : JoinedRig(StageOptions{1, false, kBundle, 1280, 720}) {
    auto &icons = joined.loop->IconFiles();
    icons.AddIcon(kBundle, "folder", 16, 0xFF3B95E6);
    icons.AddIcon(kBundle, "document", 16, 0xFF9AA0A6);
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
    window = std::make_unique<FilesWindow>(
        joined.application, folders, kHome, [this](FilesWindow &) { ++closed; },
        [this](FilesWindow &) { ++focused; });
    joined.loop->WhenIdle([this] { return Worker().Settle(); });
    Expect(window->Open());
  }

  [[nodiscard]] const Tree &Scene() const {
    return Loop().Mirror().Committed(kWindow)->tree;
  }
  [[nodiscard]] Layout LaidOut() {
    return Worker().Laid(Scene(), SizeD{kWidth, kHeight});
  }

  FakeFolders folders;
  std::unique_ptr<FilesWindow> window;
  int closed = 0;
  int focused = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

const TextProps *TextOf(const Node &node) {
  return std::get_if<TextProps>(&node.props);
}

// The nodes of the committed scene that are texts of `text`, ascending.
std::vector<NodeId> TextsOf(const Tree &scene, const std::string &text) {
  std::vector<NodeId> found;
  for (const NodeId id : scene.Ids()) {
    const TextProps *props = TextOf(*scene.Find(id));
    if (props != nullptr && props->text == text) {
      found.push_back(id);
    }
  }
  return found;
}

// How many nodes the committed scene holds of a kind of properties.
template <typename Props>
std::size_t CountOf(const Tree &scene) {
  std::size_t count = 0;
  for (const NodeId id : scene.Ids()) {
    count += std::holds_alternative<Props>(scene.Find(id)->props) ? 1 : 0;
  }
  return count;
}

NodeId ListOf(const Tree &scene) {
  for (const NodeId id : scene.Ids()) {
    if (std::holds_alternative<ListProps>(scene.Find(id)->props)) {
      return id;
    }
  }
  return 0;
}

// Whether the node is below the list, which only the rows are.
bool InList(const Tree &scene, NodeId node) {
  for (NodeId at = node; at != 0; at = scene.Find(at)->parent) {
    if (std::holds_alternative<ListProps>(scene.Find(at)->props)) {
      return true;
    }
  }
  return false;
}

// The button above a node, below no list, or 0.
NodeId ButtonAbove(const Tree &scene, NodeId node) {
  for (NodeId at = node; at != 0; at = scene.Find(at)->parent) {
    if (std::holds_alternative<ButtonProps>(scene.Find(at)->props)) {
      return at;
    }
  }
  return 0;
}

// The sidebar's button, or the toolbar's, that holds the text.
NodeId ButtonHolding(const Tree &scene, const std::string &text) {
  for (const NodeId text_node : TextsOf(scene, text)) {
    if (!InList(scene, text_node) && ButtonAbove(scene, text_node) != 0) {
      return ButtonAbove(scene, text_node);
    }
  }
  return 0;
}

// The properties of a button node; an empty set, and a failed check, for a node
// that is not a button.
const ButtonProps &ButtonOf(const Tree &scene, NodeId button) {
  static const ButtonProps kNone;
  const auto *props = std::get_if<ButtonProps>(&scene.Find(button)->props);
  Expect(props != nullptr);
  return props != nullptr ? *props : kNone;
}

// The button of the row `row` of the list, or 0 while it is not built.
NodeId RowButton(const Tree &scene, std::uint32_t row) {
  const NodeId list = ListOf(scene);
  for (const NodeId child : scene.Find(list)->children) {
    if (scene.Find(child)->row == row) {
      const auto &below = scene.Find(child)->children;
      return below.empty() ? 0 : below.front();
    }
  }
  return 0;
}

// The texts of a built row, by its button, in order.
std::vector<std::string> RowTexts(const Tree &scene, NodeId button) {
  std::vector<std::string> texts;
  for (const NodeId id : scene.Subtree(button)) {
    if (const TextProps *props = TextOf(*scene.Find(id))) {
      texts.push_back(props->text);
    }
  }
  return texts;
}

// A box of a node at the window's own place, which a row's is not: a row is
// placed from the list's frame.
solibre::display::RectF Placed(Rig &rig, const Layout &layout, NodeId node) {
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
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Key{kWindow, keysym, "", true})
             .has_value());
}

// The worker tells the window it is closed, as the close button does.
void TheWorkerClosesTheWindow(Rig &rig) {
  Expect(rig.Worker().Core().OnCore(worker_if::Close{kWindow}).has_value());
}

// Expects the owner told once of the close, and no folder read since `reads`.
void ExpectClosedOnceWithNoMoreReads(const Rig &rig, std::size_t reads) {
  Expect(rig.closed == 1);
  Expect(rig.folders.reads.size() == reads);
}

void GiveFocus(Rig &rig) {
  Expect(
      rig.Worker().Core().OnCore(worker_if::Focus{kWindow, true}).has_value());
}

// The text of the toolbar's title: the one text of that name that no button
// holds.
bool ToolbarShows(const Rig &rig, const std::string &title) {
  const std::vector<NodeId> texts = TextsOf(rig.Scene(), title);
  return std::ranges::any_of(texts, [&rig](NodeId text) {
    return ButtonAbove(rig.Scene(), text) == 0;
  });
}

// Expects the toolbar to show Music, which was the last folder read.
void ExpectMusicIsOpen(const Rig &rig) {
  Expect(ToolbarShows(rig, "Music"));
  Expect(rig.folders.reads.back() == kHome + "/music");
}

std::string LastTitle(const Rig &rig) {
  std::string title;
  for (const auto &message : rig.Loop().Sent()) {
    if (const auto *set = std::get_if<app::SetTitle>(&message)) {
      title = set->title;
    }
  }
  return title;
}

// Covers: desktop R52, Files window: titled with the shown folder's name,
// 720 by 480, minimum 480 by 320, resizable; the title follows the folder.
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
    Expect(create->width == 720 && create->height == 480);
    Expect(create->min_width == 480 && create->min_height == 320);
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
    Expect(TextsOf(scene, "Name").size() == 1);
    Expect(TextsOf(scene, "Kind").size() == 1);
    Expect(TextsOf(scene, "Size").size() == 1);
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
  Expect(RowTexts(scene, RowButton(scene, 0)) ==
         std::vector<std::string>{"desktop", "Folder", "\xE2\x80\x94"});
  Expect(RowTexts(scene, RowButton(scene, 6)) ==
         std::vector<std::string>{"a-name-long-enough-to-need-an-ellipsis-in-"
                                  "a-row-of-this-window-whatever-its-width.txt",
                                  "Document", "1.0 MB"});
  Expect(RowTexts(scene, RowButton(scene, 7)) ==
         std::vector<std::string>{"bad-\xEF\xBF\xBD-name", "Document",
                                  "12 bytes"});
  Expect(RowTexts(scene, RowButton(scene, 8)) ==
         std::vector<std::string>{"notes.txt", "Document", "1.5 KB"});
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

// The colour of the name in the row whose button it is: its first text.
std::string NameColour(const Tree &scene, NodeId button) {
  for (const NodeId id : scene.Subtree(button)) {
    if (const TextProps *props = TextOf(*scene.Find(id))) {
      return props->colour;
    }
  }
  return {};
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
           Within(rig.Scene(), text, second));
  }
  Expect(NameColour(rig.Scene(), second) == "list.row.text.selected");
  Expect(NameColour(rig.Scene(), first) == "text.body");
  Expect(rig.Loop().Rejected().empty());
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
  });
  rig.RunWithNothingRejected();
}

// Covers: desktop R55: Down with none selected selects the first row, Up the
// last of those that are, and Enter opens the selected folder.
void TestTheKeysMoveTheSelectionAndEnterOpensTheFolder() {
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
    return ButtonOf(rig.Scene(), ButtonHolding(rig.Scene(), button)).enabled;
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
    Expect(rig.Worker().Output().ToApp(
        app::RowsWanted{kWindow, old_list, 36, 39}));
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
  return rig.Worker().Drawn(rig.Scene(), SizeD{kWidth, kHeight},
                            Variant::kLight);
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
  return rig.Worker().Drawn(rig.Scene(), SizeD{kWidth, kHeight},
                            Variant::kLight);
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
  const std::array<Case, 3> cases = {
      {{Home::kListed, "Downloads", "files-home"},
       {Home::kEmpty, "Documents", "files-empty"},
       {Home::kUnreadable, "Documents", "files-error"}}};
  for (const auto &each : cases) {
    const Image first = DrawnFirst(each.shown);
    Expect(first.width == 720 && first.height == 480);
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

// Covers: desktop R54, R55, text-editor R40, Reference cases, Smoke test
// (files-boxes.txt): the `documents` row, the Back button and the sidebar's
// `Documents` and `Downloads`, and `notes.txt`'s row in `downloads`, which
// `files browse` and `editor open` click, are written by name in screen pixels
// at scale 2, and each is a box that has a size.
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
  Rig downloads(Home::kDownloads);
  downloads.Loop().Then([&downloads] { ClickPlace(downloads, "Downloads"); });
  Expect(downloads.Run() == 1);
  wanted += BoxLine("row-notes", Placed(downloads, downloads.LaidOut(),
                                        RowButton(downloads.Scene(), 0)));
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
  Expect(ToolbarShows(rig, "Downloads"));
  Expect(MatchesReference(
      "files-downloads", rig.Worker().Drawn(rig.Scene(), SizeD{kWidth, kHeight},
                                            Variant::kLight)));
}

// Covers: desktop R52: the window tells its owner when it has the focus and
// after it is closed, and a closed window is gone.
void TestTheWindowTellsItsOwnerOfItsFocusAndItsClosing() {
  Rig rig;
  rig.Loop().Then([&rig] { GiveFocus(rig); });
  rig.Loop().Then([&rig] {
    Expect(rig.focused == 1 && rig.closed == 0);
    rig.window->Close();
  });
  rig.Loop().Then([&rig] { Expect(rig.closed == 1); });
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
  rig.Loop().Then([&rig] { Expect(rig.closed == 1); });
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

// Covers: text-editor R17: Enter on a selected document sends its path.
void TestEnterOnADocumentSendsItsPath() {
  Rig rig;
  rig.Loop().Then([&rig] {
    GiveFocus(rig);
    ClickRow(rig, kNotesRow, 1000);
  });
  rig.Loop().Then([&rig] { Press(rig, kReturn); });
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

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestADoubleClickOnADocumentSendsItsPath();
  TestEnterOnADocumentSendsItsPath();
  TestABadNameAndAFolderSendNothing();
  TestTheWindowIsTitledAndSizedAsTheSpecSays();
  TestTheSidebarHoldsTheSevenPlacesAndFillsTheShownOne();
  TestEachFolderChangeLeavesOneHeaderRowAndOneListOrMessage();
  TestARowShowsItsNameKindAndSizeAndAHiddenNameIsLeftOut();
  TestAClickThenDownRestyleExactlyTheOldAndNewRowsInPlace();
  TestASecondClickWithin500msLandsOnTheRowAndOpensItsFolder();
  TestTheKeysMoveTheSelectionAndEnterOpensTheFolder();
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
  return check_status();
}
