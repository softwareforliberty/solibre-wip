// Covers: spreadsheet R32, R53
//
// Spreadsheet's Save and Open windows over the whole worker, on a fake home
// folder: their size and parts, the folder the list begins in, Save enabled by
// the name and Open by a selected document, Enter in the name field, a click
// of count 2 on a document, Cancel, Escape and the close button, the answer
// to a close, and a display that refuses the window.
#include "file_chooser.h"

// jscpd:ignore-start (each test names the symbols it uses)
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
#include "app_rig.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "fakes.h"
#include "loopback_platform.h"

#include <solibre/toolkit/file_chooser.h>
// jscpd:ignore-end

// jscpd:ignore-start (a port of Text Editor's Save and Open window tests, until
// the shared-file-parts adoption run) The numbers are ids, sizes and keysyms.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// The names come from the toolkit's test helpers, and tests name no protocol
// header. NOLINTBEGIN(misc-include-cleaner)
namespace {

using solibre::display::ButtonProps;
using solibre::display::SizeD;
using solibre::files::testing::Document;
using solibre::files::testing::FakeClock;
using solibre::files::testing::FakeFolders;
using solibre::files::testing::Folder;
using solibre::files::testing::kHome;
using solibre::spreadsheet::SheetFileChooser;
using solibre::testing::Expect;
using solibre::toolkit::ChooserAnswers;
using solibre::toolkit::SaveTarget;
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

constexpr std::uint32_t kWindow = 1;
constexpr std::uint64_t kSecondClick = 100000;
const std::string kBundle = "/system/current/applications/spreadsheet.app";
const std::string kIcons = "/system/current/applications/files.app";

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
  Rig()
      : JoinedRig(AppStage(kBundle)),
        choosers(joined.application, folders, clock, kHome, kIcons) {
    auto &icons = joined.loop->IconFiles();
    icons.AddIcon(kIcons, "folder", 16, 0xFF3B95E6);
    icons.AddIcon(kIcons, "document", 16, 0xFF9AA0A6);
    folders.Set(kHome, {Folder("documents"), Folder("downloads")});
    folders.Set(kHome + "/documents", {Folder("sub"), Document("notes.csv", 12),
                                       Document("todo.csv", 40)});
    folders.Set(kHome + "/documents/sub", {Document("deep.csv", 3)});
    folders.Set(kHome + "/downloads", {Document("fetched.csv", 9)});
    for (const char *place : {"desktop", "music", "pictures", "videos"}) {
      folders.Set(kHome + "/" + place, {});
    }
    chooser = choosers.Make(answers);
    KeepFrames(*this);
  }

  FakeFolders folders;
  FakeClock clock;
  Answers answers;
  SheetFileChooser choosers;
  std::unique_ptr<solibre::toolkit::FileChooser> chooser;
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
  const auto layout = rig.Worker().Laid(Scene(rig), SizeD{600, 440});
  const std::uint32_t node = TextNode(rig.Loop(), text);
  Expect(node != 0);
  solibre::toolkit::testing::FocusWindow(rig, kWindow);
  Click(rig.Worker(), Placed(rig, layout, node), kWindow, 0);
  if (count == 2) {
    Click(rig.Worker(), Placed(rig, layout, node), kWindow, kSecondClick);
  }
}

// The folder the list last read, which is the folder it begins in once the
// chooser is shown.
std::string LastRead(const Rig &rig) {
  return rig.folders.reads.empty() ? std::string() : rig.folders.reads.back();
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
      {kHome + "/downloads", kHome + "/documents/notes.csv",
       kHome + "/downloads"},
      {"", kHome + "/documents/sub/deep.csv", kHome + "/documents/sub"},
      {"", kHome + "/notes.csv", kHome + "/documents"},
      {"", "/elsewhere/notes.csv", kHome + "/documents"},
      {"", "", kHome + "/documents"},
      {"/elsewhere", "", kHome + "/documents"}};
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
  rig.Loop().Then(
      [&rig] { ClickButton(rig, kWindow, SizeD{600, 440}, "Save"); });

  rig.RunWithNothingRejected();

  Expect(rig.answers.saves.size() == 1);
  const std::optional<SaveTarget> target =
      rig.answers.saves.empty() ? std::nullopt : rig.answers.saves.front();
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

}  // namespace
// NOLINTEND(misc-include-cleaner)
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// jscpd:ignore-end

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
  return check_status();
}
