// Covers: toolkit-polish R43
//
// Text Editor's View menu over a fake platform: its one item shows or hides
// the status bar of every document that follows it, a bar that follows later
// takes the setting at once, and a document that has gone is no longer
// reached by a pick.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstdint>
#include <memory>
#include <optional>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/status_bar.h"
#include "view_menu.h"
// jscpd:ignore-end

namespace {

// jscpd:ignore-start (each test file names the names it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::texteditor::ViewMenu;
using solibre::toolkit::Column;
using solibre::toolkit::StatusBar;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

// The id of the menu's one item: items are numbered from 1.
constexpr std::uint32_t kStatusBarItem = 1;

// A bar added to `column`, which the test follows as it needs.
StatusBar &AddBar(Harness &harness, Column &column) {
  auto added = column.Add(std::make_unique<StatusBar>(harness.App()));
  Expect(added.has_value());
  return added->get();
}

// Whether the `Status Bar` item carries its check mark, as the app last said.
bool StatusBarItemIsChecked(Harness &harness) {
  std::optional<bool> checked;
  for (const auto &menu : SentOf<app::SetMenu>(harness.Platform())) {
    for (const auto &item : menu.items) {
      if (item.title == "Status Bar") {
        checked = item.checked;
      }
    }
  }
  Expect(checked.has_value());
  return checked.value_or(false);
}

// Covers: toolkit-polish R43: picking `Status Bar` hides the bar of each
// document that follows the menu, and unchecks the item.
void TestAPickHidesEveryFollowedBar() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);
  StatusBar &first_bar = AddBar(harness, column);
  StatusBar &second_bar = AddBar(harness, column);
  ViewMenu view(harness.App());
  view.AddMenu();
  const ViewMenu::Follower first = view.Follow(first_bar);
  const ViewMenu::Follower second = view.Follow(second_bar);
  Expect(first_bar.IsShown() && second_bar.IsShown());
  Expect(view.BarsShown());

  Expect(harness.Run({Messages(app::Picked{kStatusBarItem})}) == 1);

  Expect(!first_bar.IsShown() && !second_bar.IsShown());
  Expect(!view.BarsShown());
  Expect(!StatusBarItemIsChecked(harness));
}

// Covers: toolkit-polish R43: a document that has gone, its follower
// destroyed, is not reached by a pick: only the other's bar is set.
void TestAPickAfterADocumentWentSetsOnlyTheOthersBar() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);
  StatusBar &kept_bar = AddBar(harness, column);
  StatusBar &gone_bar = AddBar(harness, column);
  ViewMenu view(harness.App());
  view.AddMenu();
  const ViewMenu::Follower kept = view.Follow(kept_bar);
  { const ViewMenu::Follower gone = view.Follow(gone_bar); }

  Expect(harness.Run({Messages(app::Picked{kStatusBarItem})}) == 1);

  Expect(!kept_bar.IsShown());
  Expect(gone_bar.IsShown());
}

// Covers: toolkit-polish R43: a document opened after the bars were hidden
// has its bar hidden at once.
void TestABarThatFollowsLaterTakesTheSettingAtOnce() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);
  StatusBar &early_bar = AddBar(harness, column);
  StatusBar &late_bar = AddBar(harness, column);
  ViewMenu view(harness.App());
  view.AddMenu();
  const ViewMenu::Follower early = view.Follow(early_bar);
  Expect(harness.Run({Messages(app::Picked{kStatusBarItem})}) == 1);

  const ViewMenu::Follower late = view.Follow(late_bar);

  Expect(!late_bar.IsShown());
}

// Covers: toolkit-polish R43: the menu's destructor clears the item's
// handler, so a pick after it has gone reaches nothing: the item the app
// last sent is still checked.
void TestAPickAfterTheMenuWentChangesNothing() {
  Harness harness;
  std::optional<ViewMenu> view;
  view.emplace(harness.App());
  view->AddMenu();
  view.reset();

  Expect(harness.Run({Messages(app::Picked{kStatusBarItem})}) == 1);

  Expect(StatusBarItemIsChecked(harness));
}

}  // namespace

int main() {
  TestAPickAfterTheMenuWentChangesNothing();
  TestAPickHidesEveryFollowedBar();
  TestAPickAfterADocumentWentSetsOnlyTheOthersBar();
  TestABarThatFollowsLaterTakesTheSettingAtOnce();
  return check_status();
}
