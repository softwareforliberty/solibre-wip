// Covers: app-framework R10
//
// The Save and Open windows the app framework makes in one call, over the
// whole worker: the second form over a fake home folder, a Save and an Open
// each answered and escaped through the port's own types, with and without
// the pinned folders; the first form over the system's own folders, shown and
// escaped.
#include <solibre/app-framework/save_and_open.h>

// jscpd:ignore-start (each test names the symbols it uses, and the window's
// helpers and steps read as the file-chooser's own tests do)
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../org.solibre.file-chooser/tests/support/fakes.h"
#include "app_rig.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "loopback_platform.h"

#include <solibre/app-framework/file_chooser.h>

// The numbers are ids and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// The names come from the toolkit's test helpers, and tests name no protocol
// header. NOLINTBEGIN(misc-include-cleaner)
namespace {

using solibre::appframework::ChooserAnswers;
using solibre::appframework::FileChoosers;
using solibre::appframework::MakeFileChoosers;
using solibre::appframework::Pins;
using solibre::appframework::SaveTarget;
using solibre::display::SizeD;
using solibre::filechooser::PinStore;
using solibre::filechooser::testing::AddKindIcon;
using solibre::filechooser::testing::Document;
using solibre::filechooser::testing::FakeFolders;
using solibre::filechooser::testing::FakePins;
using solibre::filechooser::testing::Folder;
using solibre::filechooser::testing::kHome;
using solibre::testing::Expect;
using solibre::toolkit::testing::AppStage;
using solibre::toolkit::testing::ButtonWith;
using solibre::toolkit::testing::Click;
using solibre::toolkit::testing::ClickButton;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::KeepFrames;
using solibre::toolkit::testing::PressKey;
using solibre::toolkit::testing::TextNode;

constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kEscapeKey = 0xff1b;
const std::string kBundle = "/system/current/applications/spreadsheet.app";

// What the port told the layer.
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

// A port over a worker and a fake home folder, made by the call's second form.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
  explicit Rig(bool with_pins = true)
      : JoinedRig(AppStage(kBundle)),
        choosers(MakeFileChoosers(
            joined.application, folders, kHome,
            with_pins ? Pins(std::reference_wrapper<PinStore>(pins))
                      : Pins(std::nullopt))) {
    pins.paths = {kHome + "/projects"};
    auto &icons = joined.loop->IconFiles();
    AddKindIcon(icons, "folder");
    AddKindIcon(icons, "document");
    folders.Set(kHome, {Folder("documents"), Folder("projects")});
    folders.Set(kHome + "/documents",
                {Folder("sub"), Document("notes.csv", 12)});
    folders.Set(kHome + "/documents/sub", {Document("deep.csv", 3)});
    folders.Set(kHome + "/projects", {});
    for (const char *place :
         {"desktop", "downloads", "music", "pictures", "videos"}) {
      folders.Set(kHome + "/" + place, {});
    }
    // The worker settles each turn, as the animations of the list need.
    joined.loop->WhenIdle([this] { return Worker().Settle(); });
    KeepFrames(*this);
  }

  FakeFolders folders;
  FakePins pins;
  Answers answers;
  std::unique_ptr<FileChoosers> choosers;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

const solibre::display::Tree &Scene(const Rig &rig) {
  // A window that is closed has no scene, which reads as an empty one.
  static const solibre::display::Tree kNone(0, 0);
  const auto *window = rig.Loop().Mirror().Committed(kWindow);
  return window == nullptr ? kNone : window->tree;
}

// A click on the node holding `text`, which the window's layout places.
void ClickOn(Rig &rig, const std::string &text) {
  const auto layout =
      rig.Worker().Laid(Scene(rig), SizeD{.width = 600, .height = 440});
  const std::uint32_t node = TextNode(rig.Loop(), text);
  Expect(node != 0);
  auto box = solibre::toolkit::testing::BoxOf(layout, node);
  const auto &scene = Scene(rig);
  for (auto at = node; at != 0; at = scene.Find(at)->parent) {
    if (std::holds_alternative<solibre::display::ListProps>(
            scene.Find(at)->props)) {
      const auto list = solibre::toolkit::testing::BoxOf(layout, at);
      box.x += list.x;
      box.y += list.y;
      break;
    }
  }
  solibre::toolkit::testing::FocusWindow(rig, kWindow);
  Click(rig.Worker(), box, kWindow, 0);
}

// Covers: app-framework R10: a Save answers the folder and the name, in the
// port's own type, once.
void TestASaveAnswersTheFolderAndTheName() {
  Rig rig;
  Expect(rig.choosers != nullptr);
  if (!rig.choosers) {
    return;
  }
  const auto chooser = rig.choosers->Make(rig.answers);
  Expect(chooser->ShowSave("sums.csv", kHome + "/documents/sub", ""));
  rig.Loop().Then([&rig] {
    ClickButton(rig, kWindow, SizeD{.width = 600, .height = 440}, "Save");
  });

  rig.RunWithNothingRejected();

  Expect(rig.answers.saves.size() == 1);
  const std::optional<SaveTarget> target =
      rig.answers.saves.empty() ? std::nullopt : rig.answers.saves.front();
  Expect(target.has_value());
  if (target) {
    Expect(target->folder == kHome + "/documents/sub");
    Expect(target->name == "sums.csv");
  }
  Expect(rig.answers.opens.empty());
}

// Covers: app-framework R10: Escape in a Save answers none, once.
void TestASaveEscapedAnswersNone() {
  Rig rig;
  Expect(rig.choosers != nullptr);
  if (!rig.choosers) {
    return;
  }
  const auto chooser = rig.choosers->Make(rig.answers);
  Expect(chooser->ShowSave("sums.csv", "", ""));
  rig.Loop().Then([&rig] { PressKey(rig, kWindow, kEscapeKey); });

  rig.RunWithNothingRejected();

  Expect(rig.answers.saves.size() == 1);
  Expect(!rig.answers.saves.empty() && !rig.answers.saves.front().has_value());
}

// Covers: app-framework R10: an Open answers the path of the document
// pressed Open on, once.
void TestAnOpenAnswersThePath() {
  Rig rig;
  Expect(rig.choosers != nullptr);
  if (!rig.choosers) {
    return;
  }
  const auto chooser = rig.choosers->Make(rig.answers);
  Expect(chooser->ShowOpen("", ""));
  rig.Loop().Then([&rig] { ClickOn(rig, "notes.csv"); });
  rig.Loop().Then([&rig] { ClickOn(rig, "Open"); });

  rig.RunWithNothingRejected();

  Expect(rig.answers.opens == std::vector<std::optional<std::string>>{
                                  kHome + "/documents/notes.csv"});
  Expect(rig.answers.saves.empty());
}

// Covers: app-framework R10: Escape in an Open answers none, once.
void TestAnOpenEscapedAnswersNone() {
  Rig rig;
  Expect(rig.choosers != nullptr);
  if (!rig.choosers) {
    return;
  }
  const auto chooser = rig.choosers->Make(rig.answers);
  Expect(chooser->ShowOpen("", ""));
  rig.Loop().Then([&rig] { PressKey(rig, kWindow, kEscapeKey); });

  rig.RunWithNothingRejected();

  Expect(rig.answers.opens.size() == 1);
  Expect(!rig.answers.opens.empty() && !rig.answers.opens.front().has_value());
}

// Covers: app-framework R10: the windows show the pinned folders they are
// given, and none when given none.
void TestThePinsAreShownWhenGivenAndNotOtherwise() {
  for (const bool with_pins : {true, false}) {
    Rig rig(with_pins);
    Expect(rig.choosers != nullptr);
    if (!rig.choosers) {
      return;
    }
    const auto chooser = rig.choosers->Make(rig.answers);
    Expect(chooser->ShowOpen("", ""));
    rig.RunWithNothingRejected();
    Expect(ButtonWith(rig.Loop(), "Videos") != 0);
    Expect((ButtonWith(rig.Loop(), "projects") != 0) == with_pins);
  }
}

// The call's first form, which the apps' `main.cc` make: it owns the system's
// folders and reads the home folder itself.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct FirstFormRig : JoinedRig {
  FirstFormRig()
      : JoinedRig(AppStage(kBundle)),
        choosers(MakeFileChoosers(joined.application)) {
    auto &icons = joined.loop->IconFiles();
    AddKindIcon(icons, "folder");
    AddKindIcon(icons, "document");
    joined.loop->WhenIdle([this] { return Worker().Settle(); });
    KeepFrames(*this);
  }

  Answers answers;
  std::unique_ptr<FileChoosers> choosers;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// Covers: app-framework R10, R16: the first form shows the window over the
// system's own folders, which it keeps for as long as the choosers live, and
// answers none once on Escape; the choosers go with the window shown.
void TestTheFirstFormShowsAWindowOverItsOwnFoldersAndAnswersOnEscape() {
  FirstFormRig rig;
  Expect(rig.choosers != nullptr);
  if (!rig.choosers) {
    return;
  }
  const auto chooser = rig.choosers->Make(rig.answers);
  Expect(chooser->ShowOpen("", ""));
  rig.RunWithNothingRejected();
  Expect(ButtonWith(rig.Loop(), "Videos") != 0);
  rig.Loop().Then([&rig] { PressKey(rig, kWindow, kEscapeKey); });

  rig.RunWithNothingRejected();

  Expect(rig.answers.opens.size() == 1);
  Expect(!rig.answers.opens.empty() && !rig.answers.opens.front().has_value());
}
// jscpd:ignore-end

}  // namespace
// NOLINTEND(misc-include-cleaner)
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestASaveAnswersTheFolderAndTheName();
  TestASaveEscapedAnswersNone();
  TestAnOpenAnswersThePath();
  TestAnOpenEscapedAnswersNone();
  TestThePinsAreShownWhenGivenAndNotOtherwise();
  TestTheFirstFormShowsAWindowOverItsOwnFoldersAndAnswersOnEscape();
  return check_status();
}
