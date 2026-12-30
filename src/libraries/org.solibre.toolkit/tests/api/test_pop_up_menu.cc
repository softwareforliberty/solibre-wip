// Covers: toolkit-parts R14, R24, R25, R26
// Covers: toolkit-showcase R17, R25
//
// The pop-up menu through the public API: items of a title, a shortcut text,
// whether they are enabled and the app's value, or a separator; `Show` below a
// widget or at a point of a window that has been shown, sending the items once;
// `OnAnswer` given the picked item's value, or none, once; and R26's refusals,
// each giving `kOutOfRange` with nothing sent.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../menu_lists.h"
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
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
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
using solibre::toolkit::testing::SentRaw;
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

// A tab view of two pages, the first selected, with a button in each.
struct TwoTabs {
  explicit TwoTabs(Harness &harness) {
    auto content = harness.MakeWindow().SetContent(std::make_unique<TabView>());
    Expect(content.has_value());
    view = &content->get();
    auto first = view->AddTab("First", std::make_unique<Column>());
    auto second = view->AddTab("Second", std::make_unique<Column>());
    Expect(first.has_value() && second.has_value());
    auto one = first->get().Add(std::make_unique<Button>("One"));
    auto two = second->get().Add(std::make_unique<Button>("Two"));
    Expect(one.has_value() && two.has_value());
    first_button = &one->get();
    second_button = &two->get();
  }
  TabView *view = nullptr;
  Button *first_button = nullptr;
  Button *second_button = nullptr;
};

void TestShowBelowAWidgetSendsTheItemsOnce() {
  Harness harness;
  Button &anchor = WindowWithButton(harness);
  PopUpMenu<int> menu(harness.App());
  Fill(menu);

  InTurns(harness, {[] {}, [&] { Expect(menu.Show(anchor).has_value()); }});

  // The list comes after its begin, as a batch and its end (R42).
  const auto begun = SentRaw<app::OpenPopUp>(harness.Platform());
  Expect(begun.size() == 1);
  Expect(begun.at(0).count == 3);
  const auto batches = SentOf<app::MenuItems>(harness.Platform());
  Expect(batches.size() == 1 && batches.at(0).kind == 2);
  Expect(batches.at(0).target == 2 && batches.at(0).count == 3);
  Expect(SentOf<app::MenuItemsEnd>(harness.Platform()).size() == 1);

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

  InTurns(harness,
          {[] {},
           [&] {
             Expect(menu.Show(window, Point{.x = 40, .y = 50}).has_value());
           }});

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
          {Messages(), Messages(app::PopUpAnswer{.pop_up = 2, .item = 1}),
           Messages(app::PopUpAnswer{.pop_up = 2, .item = 3}),
           Messages(app::PopUpAnswer{.pop_up = 3, .item = 0}), Messages(),
           Messages(app::PopUpAnswer{.pop_up = 4, .item = 2})});

  // The second answer to the first menu is no answer; the second menu's is
  // none; the third names item 2, a separator's place, which is none too.
  Expect(*answers ==
         (std::vector<std::optional<int>>{10, std::nullopt, std::nullopt}));
}

// The menu of `Fill`, each of `checks` (an index and whether to check it)
// applied in order, shown below a button; what the worker was asked to open.
// An index that is a separator or past the end must be refused: that is the
// refusal of R25, so it is checked here, and the entry is left as it was.
std::vector<solibre::toolkit::testing::Listed<app::OpenPopUp>>
OpensAfterChecking(const std::vector<std::pair<std::size_t, bool>> &checks) {
  Harness harness;
  Button &anchor = WindowWithButton(harness);
  PopUpMenu<int> menu(harness.App());
  Fill(menu);
  for (const auto &[index, checked] : checks) {
    const bool item = index == 0 || index == 2;
    Expect(menu.SetChecked(index, checked).has_value() == item);
  }
  InTurns(harness, {[] {}, [&] { Expect(menu.Show(anchor).has_value()); }});
  return SentOf<app::OpenPopUp>(harness.Platform());
}

// Covers: toolkit-showcase R25
void TestACheckedItemIsSentCheckedAndNoOtherIs() {
  const auto opens = OpensAfterChecking({{0, true}});

  Expect(opens.size() == 1);
  Expect(opens.at(0).items.at(0).checked);
  Expect(!opens.at(0).items.at(1).checked);
  Expect(!opens.at(0).items.at(2).checked);
}

// Covers: toolkit-showcase R25
void TestCheckingASeparatorOrPastTheEndIsRefusedAndUncheckingClears() {
  const auto opens =
      OpensAfterChecking({{1, true}, {3, true}, {0, true}, {0, false}});

  Expect(opens.size() == 1);
  Expect(!opens.at(0).items.at(0).checked);
}

// Covers: toolkit-showcase R17
void TestShowBesideSendsTheNodeToSitBesideAndShowSendsNone() {
  Harness harness;
  auto content = harness.MakeWindow().SetContent(std::make_unique<Column>());
  Expect(content.has_value());
  auto first = content->get().Add(std::make_unique<Button>("First"));
  auto second = content->get().Add(std::make_unique<Button>("Second"));
  Expect(first.has_value() && second.has_value());
  PopUpMenu<int> menu(harness.App());
  Fill(menu);

  InTurns(
      harness,
      {[] {},
       [&] {
         Expect(
             menu.Core().ShowBeside(first->get(), second->get()).has_value());
       },
       [] {}, [&] { Expect(menu.Show(first->get()).has_value()); }});

  const auto opens = SentOf<app::OpenPopUp>(harness.Platform());
  Expect(opens.size() == 2);
  // The column is node 1, the first button 2 with its label 3, the second 4.
  Expect(opens.at(0).anchor == 2 && opens.at(0).beside == 4);
  Expect(opens.at(1).anchor == 2 && opens.at(1).beside == -1);
}

// Covers: toolkit-showcase R17
void TestShowBesideIsRefusedAsShowIsAndSendsNothing() {
  Harness harness;
  Button &anchor = WindowWithButton(harness);
  Button loose("Loose");
  PopUpMenu<int> menu(harness.App());

  InTurns(
      harness,
      {[] {},
       [&] {
         // No item yet, then a widget in no window on either side.
         Expect(Is(menu.Core().ShowBeside(anchor, anchor), Error::kOutOfRange));
         Expect(menu.AddItem("Only", "", 1).has_value());
         Expect(Is(menu.Core().ShowBeside(loose, anchor), Error::kOutOfRange));
         Expect(Is(menu.Core().ShowBeside(anchor, loose), Error::kOutOfRange));
       }});

  Expect(SentOf<app::OpenPopUp>(harness.Platform()).empty());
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
          {Messages(), Messages(),
           Messages(app::PopUpAnswer{.pop_up = 2, .item = 1})});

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

  InTurns(harness, {[&] {
                      // A window made in this turn is not shown until it is
                      // over.
                      Window &fresh = harness.MakeWindow();
                      auto held =
                          fresh.SetContent(std::make_unique<Button>("Fresh"));
                      Expect(held.has_value());
                      if (held) {
                        Expect(Is(menu.Show(held->get()), Error::kOutOfRange));
                      }
                      Expect(Is(menu.Show(fresh, Point{.x = 1, .y = 1}),
                                Error::kOutOfRange));
                    },
                    [&] {
                      Expect(Is(empty.Show(anchor), Error::kOutOfRange));
                      Expect(Is(menu.Show(loose), Error::kOutOfRange));
                      Expect(Is(menu.Show(window, Point{.x = -1, .y = 5}),
                                Error::kOutOfRange));
                      Expect(Is(menu.Show(window, Point{.x = 5, .y = -1}),
                                Error::kOutOfRange));
                      Expect(Is(menu.Show(window, Point{.x = 5000, .y = 5}),
                                Error::kOutOfRange));
                      Expect(Is(menu.Show(window, Point{.x = 5, .y = 5000}),
                                Error::kOutOfRange));
                    }});

  Expect(SentOf<app::OpenPopUp>(harness.Platform()).empty());
}

// The point is within the owner's window: its top left corner and its last
// point are in, and a point on the right or the bottom edge is out.
void TestAPointOnTheWindowsEdgesIsInAndJustPastThemOut() {
  const auto shown = [](Point at) {
    Harness harness;
    Window &window = harness.MakeWindow();
    PopUpMenu<int> menu(harness.App());
    Fill(menu);
    bool accepted = false;
    InTurns(harness,
            {[] {}, [&] { accepted = menu.Show(window, at).has_value(); }});
    return accepted;
  };

  Expect(shown(Point{.x = 0, .y = 0}));
  Expect(shown(Point{.x = 559, .y = 639}));
  Expect(!shown(Point{.x = 560, .y = 0}));
  Expect(!shown(Point{.x = 0, .y = 640}));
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
  TwoTabs tabs(harness);
  PopUpMenu<int> menu(harness.App());
  Fill(menu);

  InTurns(harness,
          {[] {},
           [&] {
             Expect(Is(menu.Show(*tabs.second_button), Error::kOutOfRange));
           }});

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

// R14, R26: a show whose owner closes, or whose anchor is removed or hidden,
// in the same turn is answered with none and never sent, since the worker,
// which checks both against its committed tree, would end the app for it.
void ExpectTurnAnswersNoneAndSendsNothing(
    Harness &harness, PopUpMenu<int> &menu,
    const std::function<void()> &breaks_it) {
  std::vector<std::optional<int>> answers;
  menu.OnAnswer(
      [&answers](std::optional<int> value) { answers.push_back(value); });

  InTurns(harness, {[] {}, breaks_it, [] {}});

  Expect(SentOf<app::OpenPopUp>(harness.Platform()).empty());
  Expect(answers == (std::vector<std::optional<int>>{std::nullopt}));
}

// A window whose content is a column that holds a button, and a menu of Fill.
struct Shown {
  explicit Shown(Harness &harness)
      : window(harness.MakeWindow()), menu(harness.App()) {
    auto content = window.SetContent(std::make_unique<Column>());
    Expect(content.has_value());
    column = &content->get();
    auto added = column->Add(std::make_unique<Button>("Anchor"));
    Expect(added.has_value());
    anchor = &added->get();
    Fill(menu);
  }
  Window &window;
  Column *column = nullptr;
  Button *anchor = nullptr;
  PopUpMenu<int> menu;
};

void TestAShowThenCloseOfTheOwnerInOneTurnIsAnsweredNone() {
  Harness harness;
  Shown shown(harness);

  ExpectTurnAnswersNoneAndSendsNothing(harness, shown.menu, [&] {
    Expect(shown.menu.Show(*shown.anchor).has_value());
    shown.window.Close();
  });
}

void TestAShowAtAPointThenCloseOfTheOwnerInOneTurnIsAnsweredNone() {
  Harness harness;
  Shown shown(harness);

  ExpectTurnAnswersNoneAndSendsNothing(harness, shown.menu, [&] {
    Expect(shown.menu.Show(shown.window, Point{.x = 1, .y = 1}).has_value());
    shown.window.Close();
  });
}

void TestAShowOfAnOwnerThatIsClosingIsRefused() {
  Harness harness;
  Shown shown(harness);

  InTurns(harness,
          {[] {},
           [&] {
             shown.window.Close();
             Expect(Is(shown.menu.Show(*shown.anchor), Error::kOutOfRange));
             Expect(Is(shown.menu.Show(shown.window, Point{.x = 1, .y = 1}),
                       Error::kOutOfRange));
           }});

  Expect(SentOf<app::OpenPopUp>(harness.Platform()).empty());
}

void TestAShowThenRemovalOfTheAnchorInOneTurnIsAnsweredNone() {
  Harness harness;
  Shown shown(harness);

  ExpectTurnAnswersNoneAndSendsNothing(harness, shown.menu, [&] {
    Expect(shown.menu.Show(*shown.anchor).has_value());
    Expect(shown.column->Remove(*shown.anchor).has_value());
  });
}

void TestAShowThenAnotherTabInOneTurnIsAnsweredNone() {
  Harness harness;
  TwoTabs tabs(harness);
  PopUpMenu<int> menu(harness.App());
  Fill(menu);

  ExpectTurnAnswersNoneAndSendsNothing(harness, menu, [&] {
    Expect(menu.Show(*tabs.first_button).has_value());
    Expect(tabs.view->SetSelected(1).has_value());
  });
}

}  // namespace
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestShowBelowAWidgetSendsTheItemsOnce();
  TestShowAtAPointSendsItsPlaceInTheOwnersContent();
  TestTheAnswerIsTheValueOfThePickedItemOnce();
  TestACheckedItemIsSentCheckedAndNoOtherIs();
  TestCheckingASeparatorOrPastTheEndIsRefusedAndUncheckingClears();
  TestShowBesideSendsTheNodeToSitBesideAndShowSendsNone();
  TestShowBesideIsRefusedAsShowIsAndSendsNothing();
  TestAMenuThatIsGoneHearsNoAnswer();
  TestARefusalGivesOutOfRangeAndSendsNothing();
  TestAPointOnTheWindowsEdgesIsInAndJustPastThemOut();
  TestTheItemsRangesAreChecked();
  TestTheDesktopsConnectionMakesNoPopUpMenu();
  TestAnAnchorInAnUnselectedTabPageIsRefused();
  TestAnAnchorMadeInTheTurnOfTheShowIsCommittedFirst();
  TestAShowThenCloseOfTheOwnerInOneTurnIsAnsweredNone();
  TestAShowAtAPointThenCloseOfTheOwnerInOneTurnIsAnsweredNone();
  TestAShowOfAnOwnerThatIsClosingIsRefused();
  TestAShowThenRemovalOfTheAnchorInOneTurnIsAnsweredNone();
  TestAShowThenAnotherTabInOneTurnIsAnsweredNone();
  return check_status();
}
