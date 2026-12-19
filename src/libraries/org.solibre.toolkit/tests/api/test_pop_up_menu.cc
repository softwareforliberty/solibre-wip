// Covers: toolkit-parts R14, R24, R25, R26
//
// The pop-up menu through the public API: items of a title, a shortcut text,
// whether they are enabled and the app's value, or a separator; `Show` below a
// widget or at a point of a window that has been shown, sending the items once;
// `OnAnswer` given the picked item's value, or none, once; and R26's refusals,
// each giving `kOutOfRange` with nothing sent.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/pop_up_menu.h"
#include "solibre/toolkit/tab_view.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"
// jscpd:ignore-end

// The numbers are ids and the ranges of R26: the window is 1, its button is
// node 1 and a pop-up menu is the window made next, 2.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Button;
using solibre::toolkit::Column;
using solibre::toolkit::Error;
using solibre::toolkit::Point;
using solibre::toolkit::PopUpMenu;
using solibre::toolkit::TabView;
using solibre::toolkit::Window;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

// A menu of First (10), a separator and a disabled Third (30).
void Fill(PopUpMenu<int> &menu) {
  Expect(menu.AddItem("First", "Super+F", 10).has_value());
  Expect(menu.AddSeparator().has_value());
  Expect(menu.AddItem("Third", "", 30).has_value());
  Expect(menu.SetEnabled(2, false).has_value());
}

// What the menu's answers are, in order, kept for as long as the pointer is.
std::shared_ptr<std::vector<std::optional<int>>> Collect(PopUpMenu<int> &menu) {
  auto answers = std::make_shared<std::vector<std::optional<int>>>();
  menu.OnAnswer(
      [answers](std::optional<int> value) { answers->push_back(value); });
  return answers;
}

// A normal window with a button as its content, node 1.
Button &WindowWithButton(Harness &harness) {
  auto content =
      harness.MakeWindow().SetContent(std::make_unique<Button>("Anchor"));
  Expect(content.has_value());
  return content->get();
}

void TestShowBelowAWidgetSendsTheItemsOnce() {
  Harness harness;
  Button &anchor = WindowWithButton(harness);
  PopUpMenu<int> menu(harness.App());
  Fill(menu);

  InTurns(harness, {[] {}, [&] { Expect(menu.Show(anchor).has_value()); }});

  const auto opens = SentOf<app::OpenPopUp>(harness.Platform());
  Expect(opens.size() == 1);
  Expect(opens.at(0).pop_up == 2 && opens.at(0).owner == 1);
  Expect(opens.at(0).anchor == 1);
  Expect(opens.at(0).items.size() == 3);
  Expect(opens.at(0).items.at(0).item == 1);
  Expect(opens.at(0).items.at(0).title == "First");
  Expect(opens.at(0).items.at(0).shortcut == "Super+F");
  Expect(opens.at(0).items.at(1).item == 0);
  Expect(opens.at(0).items.at(2).item == 3 && !opens.at(0).items.at(2).enabled);
}

void TestShowAtAPointSendsItsPlaceInTheOwnersContent() {
  Harness harness;
  Window &window = harness.MakeWindow();
  PopUpMenu<int> menu(harness.App());
  Fill(menu);

  InTurns(
      harness,
      {[] {}, [&] { Expect(menu.Show(window, Point{40, 50}).has_value()); }});

  const auto opens = SentOf<app::OpenPopUp>(harness.Platform());
  Expect(opens.size() == 1);
  Expect(opens.at(0).owner == 1 && opens.at(0).anchor == -1);
  Expect(opens.at(0).x == 40 && opens.at(0).y == 50);
}

void TestTheAnswerIsTheValueOfThePickedItemOnce() {
  Harness harness;
  Button &anchor = WindowWithButton(harness);
  PopUpMenu<int> menu(harness.App());
  Fill(menu);
  const auto answers = Collect(menu);

  InTurns(harness,
          {[] {}, [&] { Expect(menu.Show(anchor).has_value()); }, [] {},
           [&] { Expect(menu.Show(anchor).has_value()); }, [] {},
           [&] { Expect(menu.Show(anchor).has_value()); }, [] {}},
          {Messages(), Messages(app::PopUpAnswer{2, 1}),
           Messages(app::PopUpAnswer{2, 3}), Messages(app::PopUpAnswer{3, 0}),
           Messages(), Messages(app::PopUpAnswer{4, 2})});

  // The second answer to the first menu is no answer; the second menu's is
  // none; the third names item 2, a separator's place, which is none too.
  Expect(*answers ==
         (std::vector<std::optional<int>>{10, std::nullopt, std::nullopt}));
}

void TestAMenuThatIsGoneHearsNoAnswer() {
  Harness harness;
  Button &anchor = WindowWithButton(harness);
  auto menu = std::make_unique<PopUpMenu<int>>(harness.App());
  Fill(*menu);
  int heard = 0;
  menu->OnAnswer([&heard](std::optional<int>) { ++heard; });

  InTurns(harness,
          {[] {}, [&] { Expect(menu->Show(anchor).has_value()); },
           [&] { menu.reset(); }, [] {}},
          {Messages(), Messages(), Messages(app::PopUpAnswer{2, 1})});

  Expect(heard == 0);
}

void TestARefusalGivesOutOfRangeAndSendsNothing() {
  Harness harness;
  Window &window = harness.MakeWindow();
  Button &anchor = WindowWithButton(harness);
  Button loose("Loose");
  PopUpMenu<int> empty(harness.App());
  PopUpMenu<int> menu(harness.App());
  Fill(menu);

  InTurns(harness,
          {[&] {
             // A window made in this turn is not shown until it is over.
             Window &fresh = harness.MakeWindow();
             auto held = fresh.SetContent(std::make_unique<Button>("Fresh"));
             Expect(held.has_value());
             if (held) {
               Expect(Is(menu.Show(held->get()), Error::kOutOfRange));
             }
             Expect(Is(menu.Show(fresh, Point{1, 1}), Error::kOutOfRange));
           },
           [&] {
             Expect(Is(empty.Show(anchor), Error::kOutOfRange));
             Expect(Is(menu.Show(loose), Error::kOutOfRange));
             Expect(Is(menu.Show(window, Point{-1, 5}), Error::kOutOfRange));
             Expect(Is(menu.Show(window, Point{5, -1}), Error::kOutOfRange));
             Expect(Is(menu.Show(window, Point{5000, 5}), Error::kOutOfRange));
             Expect(Is(menu.Show(window, Point{5, 5000}), Error::kOutOfRange));
           }});

  Expect(SentOf<app::OpenPopUp>(harness.Platform()).empty());
}

void TestTheItemsRangesAreChecked() {
  Harness harness;
  PopUpMenu<int> menu(harness.App());
  Expect(Is(menu.AddItem("", "", 1), Error::kOutOfRange));
  Expect(Is(menu.AddItem(std::string(65, 'a'), "", 1), Error::kOutOfRange));
  Expect(
      Is(menu.AddItem("Title", std::string(17, 'a'), 1), Error::kOutOfRange));
  Expect(Is(menu.SetEnabled(0, false), Error::kOutOfRange));
}

void TestTheDesktopsConnectionMakesNoPopUpMenu() {
  Harness harness(true);
  Button &anchor = WindowWithButton(harness);
  PopUpMenu<int> menu(harness.App());
  Fill(menu);

  InTurns(harness,
          {[] {}, [&] { Expect(Is(menu.Show(anchor), Error::kOutOfRange)); }});

  Expect(SentOf<app::OpenPopUp>(harness.Platform()).empty());
}

// R26: a widget in a page of a tab view that is not selected is in a hidden
// box, which has none to anchor a menu at, so the show is refused and the
// worker, which would end the app for it, is sent nothing.
void TestAnAnchorInAnUnselectedTabPageIsRefused() {
  Harness harness;
  auto tabs = harness.MakeWindow().SetContent(std::make_unique<TabView>());
  Expect(tabs.has_value());
  auto first = tabs->get().AddTab("First", std::make_unique<Column>());
  auto second = tabs->get().AddTab("Second", std::make_unique<Column>());
  Expect(first.has_value() && second.has_value());
  auto hidden = second->get().Add(std::make_unique<Button>("Hidden"));
  Expect(hidden.has_value());
  PopUpMenu<int> menu(harness.App());
  Fill(menu);

  InTurns(harness,
          {[] {},
           [&] { Expect(Is(menu.Show(hidden->get()), Error::kOutOfRange)); }});

  Expect(SentOf<app::OpenPopUp>(harness.Platform()).empty());
}

// R14, R26: the worker checks the anchor against the transaction it has
// committed, so a button added in the turn of the show is sent, and
// committed, before the request that names it.
void TestAnAnchorMadeInTheTurnOfTheShowIsCommittedFirst() {
  Harness harness;
  auto column = harness.MakeWindow().SetContent(std::make_unique<Column>());
  Expect(column.has_value());
  PopUpMenu<int> menu(harness.App());
  Fill(menu);

  InTurns(harness, {[] {},
                    [&] {
                      auto added =
                          column->get().Add(std::make_unique<Button>("New"));
                      Expect(added.has_value());
                      Expect(menu.Show(added->get()).has_value());
                    }});

  const auto &sent = harness.Platform().Sent();
  std::size_t at = 0;
  while (at < sent.size() &&
         !std::holds_alternative<app::OpenPopUp>(sent[at])) {
    ++at;
  }
  Expect(at > 0 && at < sent.size());
  Expect(at > 0 && std::holds_alternative<app::Commit>(sent[at - 1]));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestShowBelowAWidgetSendsTheItemsOnce();
  TestShowAtAPointSendsItsPlaceInTheOwnersContent();
  TestTheAnswerIsTheValueOfThePickedItemOnce();
  TestAMenuThatIsGoneHearsNoAnswer();
  TestARefusalGivesOutOfRangeAndSendsNothing();
  TestTheItemsRangesAreChecked();
  TestTheDesktopsConnectionMakesNoPopUpMenu();
  TestAnAnchorInAnUnselectedTabPageIsRefused();
  TestAnAnchorMadeInTheTurnOfTheShowIsCommittedFirst();
  return check_status();
}
