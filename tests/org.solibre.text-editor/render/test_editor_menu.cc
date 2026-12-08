// Covers: text-editor R21, File menu
//
// Text Editor's File menu over the whole worker: its items in order with their
// shortcuts and a separator, the three that act on a document window disabled
// until the state enables them, and what picking each does.
#include "editor_menu.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../org.solibre.toolkit/loopback_platform.h"
#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "core/editor_state.h"
#include "protocol/app.h"
#include "protocol/worker.h"

namespace {

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
using solibre::testing::Expect;
using solibre::texteditor::EditorMenu;
using solibre::texteditor::MenuState;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::StageOptions;

const std::string kBundle = "/system/current/applications/text-editor.app";
constexpr std::size_t kItems = 6;
const std::string kEllipsis = "\xE2\x80\xA6";

// A menu over a worker, and the items picked.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
  Rig() : JoinedRig(StageOptions{1, false, kBundle, 1280, 720}) {
    EditorMenu::Handlers handlers;
    handlers.on_new = [this] { picked.emplace_back("New"); };
    handlers.on_open = [this] { picked.emplace_back("Open"); };
    handlers.on_close_window = [this] { picked.emplace_back("Close"); };
    handlers.on_save = [this] { picked.emplace_back("Save"); };
    handlers.on_save_as = [this] { picked.emplace_back("Save As"); };
    menu =
        std::make_unique<EditorMenu>(joined.application, std::move(handlers));
    Expect(menu->Build());
  }

  std::unique_ptr<EditorMenu> menu;
  std::vector<std::string> picked;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// The File menu as the toolkit last sent it.
app::SetMenu FileMenu(const Rig &rig) {
  app::SetMenu last;
  for (const auto &message : rig.Loop().Sent()) {
    if (const auto *set = std::get_if<app::SetMenu>(&message)) {
      last = *set;
    }
  }
  return last;
}

std::optional<app::MenuItem> Item(const Rig &rig, const std::string &title) {
  for (const auto &item : FileMenu(rig).items) {
    if (item.title == title) {
      return item;
    }
  }
  return std::nullopt;
}

bool Enabled(const Rig &rig, const std::string &title) {
  const auto item = Item(rig, title);
  Expect(item.has_value());
  return item.has_value() && item->enabled;
}

// Gives the menu the state, in a turn that sends the change.
void Update(Rig &rig, const MenuState &state) {
  rig.menu->Update(state);
  rig.joined.application.Post([] {});
}

void Pick(Rig &rig, const std::string &title) {
  const auto item = Item(rig, title);
  Expect(item.has_value());
  if (item) {
    Expect(
        rig.Worker().Core().OnCore(worker_if::Picked{item->item}).has_value());
  }
}

// Covers: text-editor R21, File menu: New, Open…, a separator, Close Window,
// Save and Save As…, with the shortcuts the spec gives.
void TestTheMenuHoldsTheSpecsItemsInOrderWithTheirShortcuts() {
  Rig rig;

  rig.RunWithNothingRejected();

  const app::SetMenu menu = FileMenu(rig);
  Expect(menu.title == "File");
  Expect(menu.items.size() == kItems);
  if (menu.items.size() != kItems) {
    return;
  }
  const std::vector<std::string> titles = {"New",  "Open" + kEllipsis,
                                           "",     "Close Window",
                                           "Save", "Save As" + kEllipsis};
  const std::vector<std::string> shortcuts = {"Super+N", "Super+O",      "", "",
                                              "Super+S", "Super+Shift+S"};
  for (std::size_t at = 0; at < kItems; ++at) {
    Expect(menu.items.at(at).title == titles.at(at));
    Expect(menu.items.at(at).shortcut == shortcuts.at(at));
  }
}

// Covers: text-editor R21: with no document window that has had the focus,
// Close Window, Save and Save As… are disabled, and New and Open… are not.
void TestItemsThatActOnAWindowStartDisabled() {
  Rig rig;

  rig.RunWithNothingRejected();

  Expect(Enabled(rig, "New"));
  Expect(Enabled(rig, "Open" + kEllipsis));
  Expect(!Enabled(rig, "Close Window"));
  Expect(!Enabled(rig, "Save"));
  Expect(!Enabled(rig, "Save As" + kEllipsis));
}

// Covers: text-editor R21: the state's menu enables and disables the three.
void TestTheStatesMenuEnablesAndDisablesTheItemsThatActOnAWindow() {
  Rig rig;
  rig.Loop().Then([&rig] { Update(rig, MenuState{true, true, true}); });
  rig.Loop().Then([&rig] {
    Expect(Enabled(rig, "Close Window"));
    Expect(Enabled(rig, "Save"));
    Expect(Enabled(rig, "Save As" + kEllipsis));
    Update(rig, MenuState{false, true, false});
  });
  rig.Loop().Then([&rig] {
    Expect(!Enabled(rig, "Close Window"));
    Expect(Enabled(rig, "Save"));
    Expect(!Enabled(rig, "Save As" + kEllipsis));
  });

  rig.RunWithNothingRejected();
}

// Covers: text-editor R21: each item runs its own handler.
void TestPickingAnItemRunsItsHandler() {
  Rig rig;
  rig.Loop().Then([&rig] { Update(rig, MenuState{true, true, true}); });
  const std::vector<std::string> titles = {
      "New", "Open" + kEllipsis, "Close Window", "Save", "Save As" + kEllipsis};
  for (const std::string &title : titles) {
    rig.Loop().Then([&rig, title] { Pick(rig, title); });
  }

  rig.RunWithNothingRejected();

  Expect(rig.picked ==
         (std::vector<std::string>{"New", "Open", "Close", "Save", "Save As"}));
}

}  // namespace

int main() {
  TestTheMenuHoldsTheSpecsItemsInOrderWithTheirShortcuts();
  TestItemsThatActOnAWindowStartDisabled();
  TestTheStatesMenuEnablesAndDisablesTheItemsThatActOnAWindow();
  TestPickingAnItemRunsItsHandler();
  return check_status();
}
