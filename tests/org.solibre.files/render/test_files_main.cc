// Covers: desktop R53
//
// Files as an app over the whole scene worker: its `File` menu, the windows it
// opens at its start, on `New Window` and on `reopen`, up to 8, the window
// `Close Window` closes, and the states of the two items.
#include "files_main.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "../../org.solibre.toolkit/loopback_platform.h"
#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "fakes.h"
#include "protocol/app.h"
#include "protocol/worker.h"

// The numbers are window ids and counts.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
using solibre::files::FilesMain;
using solibre::files::testing::FakeFolders;
using solibre::files::testing::kHome;
using solibre::testing::Expect;
using solibre::toolkit::testing::Joined;
using solibre::toolkit::testing::Loopback;
using solibre::toolkit::testing::Stage;
using solibre::toolkit::testing::StageOptions;

// Files over a worker, started.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig {
  Rig()
      : joined(StageOptions{1, false, "/system/current/applications/files.app",
                            1280, 720}),
        files(joined.application, folders, kHome) {
    folders.Set(kHome, {});
    // jscpd:ignore-start (each case sets itself up, so that it reads alone)
    Expect(files.Start());
  }

  [[nodiscard]] Stage &Worker() { return joined.stage; }
  [[nodiscard]] Loopback &Loop() const { return *joined.loop; }
  [[nodiscard]] int Run() { return joined.Run(); }
  // jscpd:ignore-end

  Joined joined;
  FakeFolders folders;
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

// The `File` menu as the toolkit last sent it.
std::optional<app::SetMenu> FileMenu(const Rig &rig) {
  std::optional<app::SetMenu> last;
  for (const auto &message : rig.Loop().Sent()) {
    if (const auto *set = std::get_if<app::SetMenu>(&message)) {
      last = *set;
    }
  }
  return last;
}

// The id of the item of that title, which is 0 when the menu has none.
std::uint32_t ItemId(const Rig &rig, const std::string &title) {
  for (const auto &item : FileMenu(rig).value_or(app::SetMenu{}).items) {
    if (item.title == title) {
      return item.item;
    }
  }
  return 0;
}

bool ItemEnabled(const Rig &rig, const std::string &title) {
  for (const auto &item : FileMenu(rig).value_or(app::SetMenu{}).items) {
    if (item.title == title) {
      return item.enabled;
    }
  }
  return false;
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

void Reopen(Rig &rig) {
  Expect(rig.Worker().Core().OnCore(worker_if::Reopen{}).has_value());
}

// Covers: desktop R53: Files opens one window at its start, and its `File`
// menu holds `New Window`, with the shortcut Super+N, then `Close Window`.
void TestFilesOpensAWindowAndHasAFileMenuOfTwoItems() {
  Rig rig;
  Expect(rig.Run() == 1);

  Expect(Made(rig) == std::vector<std::uint32_t>{1});
  const auto menu = FileMenu(rig);
  Expect(menu.has_value());
  Expect(menu.has_value() && menu->items.size() == 2);
  if (menu && menu->items.size() == 2) {
    Expect(menu->title == "File");
    Expect(menu->items.at(0).title == "New Window");
    Expect(menu->items.at(0).shortcut == "Super+N");
    Expect(menu->items.at(1).title == "Close Window");
    Expect(menu->items.at(1).shortcut.empty());
  }
  Expect(ItemEnabled(rig, "New Window") && ItemEnabled(rig, "Close Window"));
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
// refuses, here the 195th of 720 by 480 units, past its 64 Mi device pixels,
// opens nothing, and Files carries on: its windows
// are unaffected, a closed one makes room and `reopen` is refused alike.
void TestAWindowTheDisplayRefusesOpensNothingAndFilesCarriesOn() {
  // 64 Mi device pixels hold 194 windows of 720 by 480.
  constexpr int kLimit = 194;
  Rig rig;
  rig.Loop().Then([&rig] {
    for (int each = 1; each < kLimit; ++each) {
      Pick(rig, "New Window");
    }
  });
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
  // jscpd:ignore-start (each case sets itself up, so that it reads alone)
  rig.Loop().Then([&rig] { Pick(rig, "New Window"); });
  rig.Loop().Then([&rig] { Focus(rig, 1); });
  rig.Loop().Then([&rig] { Pick(rig, "Close Window"); });
  rig.Loop().Then([&rig] {
    Expect(Destroyed(rig, 1) == 1 && Destroyed(rig, 2) == 0);
    Expect(ItemEnabled(rig, "Close Window"));
    // jscpd:ignore-end
    Pick(rig, "Close Window");
  });
  rig.Loop().Then([&rig] {
    Expect(Destroyed(rig, 2) == 1);
    Expect(!ItemEnabled(rig, "Close Window"));
    Expect(ItemEnabled(rig, "New Window"));
  });
  Expect(rig.Run() == 1);
  Expect(rig.Loop().Rejected().empty());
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
  rig.Loop().Then([&rig] { Focus(rig, 1); });
  rig.Loop().Then([&rig] { Pick(rig, "Close Window"); });
  rig.Loop().Then([&rig] {
    Expect(Destroyed(rig, 1) == 1 && Destroyed(rig, 2) == 0);
    Focus(rig, 2);
  });
  rig.Loop().Then([&rig] { Pick(rig, "Close Window"); });
  rig.Loop().Then([&rig] {
    Expect(Destroyed(rig, 2) == 1);
    Expect(!ItemEnabled(rig, "Close Window"));
  });
  Expect(rig.Run() == 1);
  Expect(rig.Loop().Rejected().empty());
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

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestFilesOpensAWindowAndHasAFileMenuOfTwoItems();
  TestNewWindowOpensAnotherAndIsNeverDisabled();
  TestAWindowTheDisplayRefusesOpensNothingAndFilesCarriesOn();
  TestCloseWindowClosesTheWindowThatLastHadTheFocus();
  TestAWindowClosedByItsButtonIsForgotten();
  TestReopenAlwaysOpensAWindow();
  return check_status();
}
