// Covers: toolkit-showcase R22, R23
//
// The checkbox and the radio group through the public API, against the fake
// worker: their look and roles, each refusal before anything is sent, the
// state `set-choice` carries, the clicks and arrow keys that change it and
// reach the app's handlers, and a radio group's selection read from its
// options.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "../region_click.h"
#include "api/parts.h"
#include "api/testing.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "scene/keysyms.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/checkbox.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/list.h"
#include "solibre/toolkit/radio_group.h"
#include "solibre/toolkit/text_field.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

// The numbers are ids and serials: a checkbox is node 1 and its text node 2; a
// radio group is node 1, then each option and its text in turn.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace keysym = solibre::display::keysym;
using solibre::testing::Expect;
using solibre::toolkit::Application;
using solibre::toolkit::Box;
using solibre::toolkit::Button;
using solibre::toolkit::Checkbox;
using solibre::toolkit::CheckState;
using solibre::toolkit::Column;
using solibre::toolkit::Environment;
using solibre::toolkit::Error;
using solibre::toolkit::Key;
using solibre::toolkit::List;
using solibre::toolkit::RadioGroup;
using solibre::toolkit::TextField;
using solibre::toolkit::Window;
using solibre::toolkit::detail::ClassesIn;
using solibre::toolkit::detail::Parts;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::EnvironmentWithTheme;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::KeyOn;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::RegionClicked;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

constexpr std::uint32_t kBox = 1;
constexpr std::uint32_t kGroup = 1;
constexpr std::uint32_t kFirst = 2;
constexpr std::uint32_t kSecond = 4;
constexpr std::uint32_t kThird = 6;

RadioGroup &PlaceGroup(Harness &harness,
                       const std::vector<std::string> &texts) {
  auto group = RadioGroup::Make(texts);
  Expect(group.has_value());
  auto placed = harness.MakeWindow().SetContent(std::move(*group));
  Expect(placed.has_value());
  return placed->get();
}

void TestACheckboxIsAChoiceNodeOfItsTextWithTheCheckboxRole() {
  Harness harness;
  const Checkbox &box = ContentOf<Checkbox>(harness, std::string("Tick me"));
  Expect(box.State() == CheckState::kOff);
  Expect(ClassesIn(box) == (std::set<std::string>{"Checkbox", "Label"}));

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetChoice>(harness.Platform(), kBox);
  Expect(set.item.role == "checkbox" && set.item.label == "Tick me");
  Expect(set.shape == app::ChoiceShape::kBox);
  Expect(set.state == app::ChoiceState::kOff && set.item.enabled);
  Expect(set.container.padding_left == "24");
  const auto adds = SentOf<app::NodeAdd>(harness.Platform());
  Expect(adds.size() == 2);
  Expect(adds.at(0).kind == app::NodeKind::kChoice);
  Expect(adds.at(1).parent == kBox && adds.at(1).kind == app::NodeKind::kText);
}

void TestTheSettersOfACheckboxSendTheValuesOfTheInterface() {
  Harness harness;
  auto &box = ContentOf<Checkbox>(harness, std::string("Tick me"));
  Expect(box.SetState(CheckState::kMixed).has_value());
  Expect(box.State() == CheckState::kMixed);
  Expect(box.SetEnabled(false).has_value());
  Expect(box.SetText("Tick again").has_value());

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetChoice>(harness.Platform(), kBox);
  Expect(set.state == app::ChoiceState::kMixed && !set.item.enabled);
  Expect(set.item.label == "Tick again");
  Expect(LastFor<app::SetText>(harness.Platform(), 2).text == "Tick again");
}

void TestACheckboxTextOfOver4096BytesIsRefusedAndNothingChanges() {
  Harness harness;
  auto &box = ContentOf<Checkbox>(harness, std::string("Tick me"));

  Expect(Is(box.SetText(std::string(4097, 'a')), Error::kOutOfRange));
  Expect(box.SetText(std::string(4096, 'a')).has_value());

  Expect(harness.Run() == 1);

  Expect(LastFor<app::SetText>(harness.Platform(), 2).text.size() == 4096);
}

// A checkbox in its window's content, and what its handler heard.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Ticked {
  Ticked() : box(ContentOf<Checkbox>(harness, std::string("Tick me"))) {}

  Harness harness;
  Checkbox &box;
  std::vector<CheckState> heard;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Covers: controls-state-in-app-part-1 R6, R9: a click in each of two reads
// runs the handler once for each, with the state `State` then gives.
void TestAClickInEachReadReachesTheHandlerWithTheNewState() {
  Ticked rig;
  rig.box.OnToggled([&rig](CheckState state) {
    rig.heard.push_back(state);
    Expect(rig.box.State() == state);
  });

  Expect(rig.harness.Run({Messages(RegionClicked(1, kBox)),
                          Messages(RegionClicked(1, kBox))}) == 1);

  Expect(rig.heard ==
         (std::vector<CheckState>{CheckState::kOn, CheckState::kOff}));
  Expect(SentOf<app::SetChoice>(rig.harness.Platform()).size() == 3);
}

// Covers: controls-state-in-app-part-1 R10: a handler that sets its own
// checkbox decides what is drawn, and doesn't run again for it.
void TestAHandlerThatSetsItsOwnCheckboxDoesNotRunAgain() {
  Ticked rig;
  rig.box.OnToggled([&rig](CheckState state) {
    rig.heard.push_back(state);
    Expect(rig.box.SetState(CheckState::kMixed).has_value());
  });

  Expect(rig.harness.Run({Messages(RegionClicked(1, kBox))}) == 1);

  Expect(rig.heard == std::vector<CheckState>{CheckState::kOn});
  const auto sets = SentOf<app::SetChoice>(rig.harness.Platform());
  Expect(sets.size() == 2);
  Expect(sets.back().state == app::ChoiceState::kMixed);
}

void TestARadioGroupOfTwoToSixteenOptionsOf1To255BytesIsMade() {
  const std::vector<std::string> one{"Only"};
  Expect(Is(RadioGroup::Make(one), Error::kOutOfRange));
  Expect(Is(RadioGroup::Make({}), Error::kOutOfRange));
  Expect(Is(RadioGroup::Make(std::vector<std::string>(17, "A")),
            Error::kOutOfRange));
  Expect(Is(RadioGroup::Make({"A", ""}), Error::kOutOfRange));
  Expect(
      Is(RadioGroup::Make({"A", std::string(256, 'b')}), Error::kOutOfRange));
  Expect(RadioGroup::Make({"A", std::string(255, 'b')}).has_value());
  Expect(RadioGroup::Make(std::vector<std::string>(16, "A")).has_value());
}

void TestARadioGroupIsAColumnOfOptionsWithTheFirstSelected() {
  Harness harness;
  const RadioGroup &group = PlaceGroup(harness, {"A", "B", "C"});
  Expect(group.Selected() == 0);
  Expect(ClassesIn(group) ==
         (std::set<std::string>{"RadioGroup", "RadioOption", "Label"}));

  Expect(harness.Run() == 1);

  const auto column = LastFor<app::SetBox>(harness.Platform(), kGroup);
  Expect(column.item.role == "radio-group");
  Expect(column.direction == app::Direction::kColumn);
  const auto first = LastFor<app::SetChoice>(harness.Platform(), kFirst);
  Expect(first.item.role == "radio" && first.item.label == "A");
  Expect(first.shape == app::ChoiceShape::kRadio);
  Expect(first.state == app::ChoiceState::kOn);
  Expect(LastFor<app::SetChoice>(harness.Platform(), kSecond).state ==
         app::ChoiceState::kOff);
  Expect(LastFor<app::SetChoice>(harness.Platform(), kThird).state ==
         app::ChoiceState::kOff);
}

void TestSetSelectedMovesTheSelectionAndRefusesAnOptionItLacks() {
  Harness harness;
  RadioGroup &group = PlaceGroup(harness, {"A", "B", "C"});

  Expect(Is(group.SetSelected(3), Error::kOutOfRange));
  Expect(group.Selected() == 0);
  Expect(group.SetSelected(2).has_value());
  Expect(group.Selected() == 2);

  Expect(harness.Run() == 1);

  Expect(LastFor<app::SetChoice>(harness.Platform(), kFirst).state ==
         app::ChoiceState::kOff);
  Expect(LastFor<app::SetChoice>(harness.Platform(), kThird).state ==
         app::ChoiceState::kOn);
}

void TestAChosenOptionIsSelectedTheOthersGoOffAndTheHandlerHearsItsIndex() {
  Harness harness;
  RadioGroup &group = PlaceGroup(harness, {"A", "B", "C"});
  std::vector<std::size_t> heard;
  group.OnSelected([&heard, &group](std::size_t index) {
    heard.push_back(index);
    Expect(group.Selected() == index);
  });

  Expect(harness.Run({Messages(RegionClicked(1, kThird)),
                      Messages(RegionClicked(1, kSecond))}) == 1);

  Expect(heard == (std::vector<std::size_t>{2, 1}));
  Expect(group.Selected() == 1);
  Expect(SentOf<app::SetChoice>(harness.Platform()).size() == 7);
}

// Covers: toolkit-polish R1, R4: the group's own setting is on its node, and
// each option stays enabled by its own, disabled through the group.
void TestADisabledGroupIsDisabledOnItsNodeAndEachOptionThroughIt() {
  Harness harness;
  RadioGroup &group = PlaceGroup(harness, {"A", "B"});
  Expect(group.SetEnabled(false).has_value());

  Expect(harness.Run() == 1);

  Expect(!LastFor<app::SetBox>(harness.Platform(), kGroup).item.enabled);
  Expect(LastFor<app::SetChoice>(harness.Platform(), kFirst).item.enabled);
  Expect(LastFor<app::SetChoice>(harness.Platform(), kSecond).item.enabled);
}

// Covers: toolkit-polish R55: the setting covers every option, whose nodes
// take the focus, and a checkbox's own node; it is on until turned off.
void TestTheFocusRingSettingIsSentOnEveryOption() {
  Harness harness;
  RadioGroup &group = PlaceGroup(harness, {"A", "B", "C"});
  Expect(group.HasFocusRing());
  Expect(group.SetFocusRing(false).has_value());
  Expect(!group.HasFocusRing());

  Expect(harness.Run() == 1);

  Expect(!LastFor<app::SetChoice>(harness.Platform(), kFirst).item.focus_ring);
  Expect(!LastFor<app::SetChoice>(harness.Platform(), kSecond).item.focus_ring);
  Expect(!LastFor<app::SetChoice>(harness.Platform(), kThird).item.focus_ring);
}

void TestACheckboxTakesTheFocusRingSettingOnItsOwnNode() {
  Harness harness;
  auto &box = ContentOf<Checkbox>(harness, std::string("Tick me"));
  Expect(box.SetFocusRing(false).has_value());

  Expect(harness.Run() == 1);

  Expect(!LastFor<app::SetChoice>(harness.Platform(), kBox).item.focus_ring);
}

// The state a click leaves a checkbox in that was `before`.
CheckState ClickedFrom(CheckState before) {
  Harness harness;
  auto &box = ContentOf<Checkbox>(harness, std::string("Tick me"));
  Expect(box.SetState(before).has_value());

  Expect(harness.Run({Messages(RegionClicked(1, kBox))}) == 1);

  return box.State();
}

// Covers: controls-state-in-app-part-1 R6
void TestAClickTicksAnUntickedOrMixedCheckboxAndUnticksATickedOne() {
  Expect(ClickedFrom(CheckState::kOff) == CheckState::kOn);
  Expect(ClickedFrom(CheckState::kMixed) == CheckState::kOn);
  Expect(ClickedFrom(CheckState::kOn) == CheckState::kOff);
}

// Covers: controls-state-in-app-part-1 R9: the state is right in another
// control's handler between two clicks, and the checkbox's own handler runs
// once, after the last. The checkbox is node 2, and the button node 4.
void TestACheckboxsStateIsRightBetweenItsClicksAndItsHandlerRunsOnce() {
  Harness harness;
  auto &column = ContentOf<Box>(harness);
  auto box = column.Add(std::make_unique<Checkbox>("Tick me"));
  auto button = column.Add(std::make_unique<Button>("Look"));
  Expect(box.has_value() && button.has_value());
  Checkbox &checkbox = box->get();
  std::vector<CheckState> looked;
  std::vector<CheckState> heard;
  button->get().OnClicked(
      [&checkbox, &looked] { looked.push_back(checkbox.State()); });
  checkbox.OnToggled([&heard](CheckState state) { heard.push_back(state); });

  Expect(harness.Run({Messages(RegionClicked(1, 2), RegionClicked(1, 4),
                               RegionClicked(1, 2), RegionClicked(1, 4),
                               RegionClicked(1, 2))}) == 1);

  Expect(looked ==
         (std::vector<CheckState>{CheckState::kOn, CheckState::kOff}));
  Expect(heard == std::vector<CheckState>{CheckState::kOn});
}

// Covers: controls-state-in-app-part-1 R10: the state the app sets is the one
// it knows, so a click back from it runs the handler.
void TestAClickAfterTheAppTicksACheckboxRunsItsHandler() {
  Harness harness;
  auto &box = ContentOf<Checkbox>(harness, std::string("Tick me"));
  std::vector<CheckState> heard;
  box.OnToggled([&heard](CheckState state) { heard.push_back(state); });
  Expect(box.SetState(CheckState::kOn).has_value());

  Expect(harness.Run({Messages(RegionClicked(1, kBox))}) == 1);

  Expect(heard == std::vector<CheckState>{CheckState::kOff});
}

// Covers: controls-state-in-app-part-1 R10
void TestASetOfTheStateACheckboxHasSendsNothing() {
  Harness harness;
  auto &box = ContentOf<Checkbox>(harness, std::string("Tick me"));

  InTurns(
      harness,
      {[] {}, [&box] { Expect(box.SetState(CheckState::kOff).has_value()); }});

  Expect(SentOf<app::SetChoice>(harness.Platform()).size() == 1);
}

// The last option a group of four has, whose node is 8.
constexpr std::uint32_t kFourth = 8;

// A group of four options, the first selected, and what its handler heard.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Group {
  Group() : group(PlaceGroup(harness, {"A", "B", "C", "D"})) {
    group.OnSelected([this](std::size_t index) { heard.push_back(index); });
  }

  Harness harness;
  RadioGroup &group;
  std::vector<std::size_t> heard;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Covers: controls-state-in-app-part-1 R10: an option the handler selects is
// the one drawn, and the handler doesn't run again for it.
void TestAnAppSetSelectedInTheHandlerDecidesWhichOptionIsOn() {
  Group rig;
  rig.group.OnSelected([&rig](std::size_t index) {
    rig.heard.push_back(index);
    Expect(rig.group.SetSelected(0).has_value());
  });

  Expect(rig.harness.Run({Messages(RegionClicked(1, kSecond))}) == 1);

  Expect(rig.heard == std::vector<std::size_t>{1});
  // The third and fourth options never change, so they are not sent again.
  Expect(SentOf<app::SetChoice>(rig.harness.Platform()).size() == 6);
  Expect(LastFor<app::SetChoice>(rig.harness.Platform(), kFirst).state ==
         app::ChoiceState::kOn);
  Expect(LastFor<app::SetChoice>(rig.harness.Platform(), kSecond).state ==
         app::ChoiceState::kOff);
}

// Covers: controls-state-in-app-part-1 R9: the acceptance's clicks on B, C
// and D of a group at A.
void TestWaitingClicksOnOptionsRunTheHandlerOnceWithTheLast() {
  Group rig;

  Expect(rig.harness.Run(
             {Messages(RegionClicked(1, kSecond), RegionClicked(1, kThird),
                       RegionClicked(1, kFourth))}) == 1);

  Expect(rig.heard == std::vector<std::size_t>{3});
  Expect(rig.group.Selected() == 3);
  for (const std::uint32_t option : {kFirst, kSecond, kThird}) {
    Expect(LastFor<app::SetChoice>(rig.harness.Platform(), option).state ==
           app::ChoiceState::kOff);
  }
  Expect(LastFor<app::SetChoice>(rig.harness.Platform(), kFourth).state ==
         app::ChoiceState::kOn);
}

// Covers: controls-state-in-app-part-1 R6
void TestAClickOnTheSelectedOptionChangesNothing() {
  Group rig;

  Expect(rig.harness.Run({Messages(RegionClicked(1, kFirst))}) == 1);

  Expect(rig.group.Selected() == 0);
  Expect(rig.heard.empty());
  Expect(SentOf<app::SetChoice>(rig.harness.Platform()).size() == 4);
}

// Covers: controls-state-in-app-part-1 R7
void TestAClickOnAnOptionOfADisabledGroupChangesNothing() {
  Group rig;
  Expect(rig.group.SetEnabled(false).has_value());

  Expect(rig.harness.Run({Messages(RegionClicked(1, kSecond))}) == 1);

  Expect(rig.group.Selected() == 0);
  Expect(rig.heard.empty());
}

// Covers: controls-state-in-app-part-1 R10: the option the app selects is the
// one it knows, so a click back from it runs the handler.
void TestAClickAfterTheAppsSetSelectedRunsTheHandler() {
  Group rig;
  Expect(rig.group.SetSelected(1).has_value());

  Expect(rig.harness.Run({Messages(RegionClicked(1, kFirst))}) == 1);

  Expect(rig.heard == std::vector<std::size_t>{0});
}

// Covers: controls-state-in-app-part-1 R10: a set that is refused changes no
// option, and the known state stays, so a later input runs no handler. The
// turn has room for one of the two changes the set would make.
void TestASetSelectedRefusedForRoomChangesNothing() {
  Group rig;
  Expect(rig.group.SetSelected(2).has_value());
  Application &app = rig.harness.App();
  const auto open = [&app] {
    return app.OpenDocument("/home/user/a.txt").has_value();
  };
  std::size_t room = 0;

  InTurns(rig.harness,
          {[] {},
           [&open, &room] {
             while (open()) {
               ++room;
             }
           },
           [&open, &room, &rig] {
             for (std::size_t at = 1; at < room; ++at) {
               Expect(open());
             }
             Expect(Is(rig.group.SetSelected(0), Error::kTooManyChanges));
             Expect(rig.group.Selected() == 2);
           }},
          {Messages(), Messages(), Messages(RegionClicked(1, kThird))});

  Expect(rig.group.Selected() == 2);
  Expect(rig.heard.empty());
}

// Covers: controls-state-in-app-part-1 R10: two options that already wait to
// be sent need no more room, so their set goes through in a full turn.
void TestASetSelectedOfWaitingOptionsGoesThroughInAFullTurn() {
  Group rig;
  Application &app = rig.harness.App();

  InTurns(rig.harness, {[] {},
                        [&app, &rig] {
                          Expect(rig.group.SetSelected(1).has_value());
                          while (app.OpenDocument("/home/user/a.txt")) {
                          }
                          Expect(rig.group.SetSelected(0).has_value());
                          Expect(rig.group.Selected() == 0);
                        }});
}

// Covers: controls-state-in-app-part-1 R10: nor do options the window has not
// announced yet, so a group just added takes its set in a full turn.
void TestASetSelectedOfAGroupJustAddedGoesThroughInAFullTurn() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);
  Application &app = harness.App();

  InTurns(harness, {[] {},
                    [&app, &column] {
                      auto made = RadioGroup::Make({"A", "B"});
                      Expect(made.has_value());
                      RadioGroup &group = column.Add(std::move(*made))->get();
                      while (app.OpenDocument("/home/user/a.txt")) {
                      }
                      Expect(group.SetSelected(1).has_value());
                      Expect(group.Selected() == 1);
                    }});
}

// Covers: controls-state-in-app-part-1 R9: a handler may destroy its group,
// and keeps what it captured while it runs. The column is node 1, the group 2
// and its second option 5.
void TestAHandlerMayDestroyItsGroup() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);
  auto made = RadioGroup::Make({"A", "B"});
  Expect(made.has_value());
  RadioGroup &group = column.Add(std::move(*made))->get();
  auto held = std::make_shared<int>(0);
  bool kept = false;
  group.OnSelected(
      [&column, &group, &kept, held = std::move(held)](std::size_t) {
        // Taken first: the captures of a destroyed handler can't be read.
        const std::weak_ptr<int> capture = held;
        bool &kept_after = kept;
        Expect(column.Remove(group).has_value());
        kept_after = !capture.expired();
      });

  Expect(harness.Run({Messages(RegionClicked(1, 5))}) == 1);

  Expect(kept);
}

// Has the app fill the turn that handles the environment, to the last change
// it takes.
void FillTheTurnOfTheEnvironment(Harness &harness) {
  harness.App().OnEnvironment([&harness](const Environment &) {
    while (harness.App().OpenDocument("/home/user/a.txt")) {
    }
  });
}

// Covers: controls-state-in-app-part-1 R10: a click and an arrow key select
// in a full turn too, both options changing and the handler running once.
void TestAClickAndAnArrowStillSelectInAFullTurn() {
  for (const bool arrow : {false, true}) {
    Group rig;
    FillTheTurnOfTheEnvironment(rig.harness);

    Expect(rig.harness.Run({arrow ? Messages(EnvironmentWithTheme(),
                                             KeyOn(kFirst, keysym::kDown, ""))
                                  : Messages(EnvironmentWithTheme(),
                                             RegionClicked(1, kSecond))}) == 1);

    Expect(rig.heard == std::vector<std::size_t>{1});
    Expect(LastFor<app::SetChoice>(rig.harness.Platform(), kFirst).state ==
           app::ChoiceState::kOff);
    Expect(LastFor<app::SetChoice>(rig.harness.Platform(), kSecond).state ==
           app::ChoiceState::kOn);
  }
}

// Covers: controls-state-in-app-part-1 R10: a checkbox's handler sets it back
// in a full turn.
void TestAHandlerSetsItsCheckboxBackInAFullTurn() {
  Harness harness;
  auto &box = ContentOf<Checkbox>(harness, std::string("Tick me"));
  std::vector<CheckState> heard;
  box.OnToggled([&box, &heard](CheckState state) {
    heard.push_back(state);
    Expect(box.SetState(CheckState::kOff).has_value());
  });
  FillTheTurnOfTheEnvironment(harness);

  Expect(harness.Run(
             {Messages(EnvironmentWithTheme(), RegionClicked(1, kBox))}) == 1);

  Expect(heard == std::vector<CheckState>{CheckState::kOn});
  Expect(box.State() == CheckState::kOff);
  Expect(LastFor<app::SetChoice>(harness.Platform(), kBox).state ==
         app::ChoiceState::kOff);
}

// Covers: controls-state-in-app-part-1 R11: the acceptance, Down pressed
// twice with A selected and focused.
void TestTwoWaitingDownKeysSelectTheOptionTwoOn() {
  Group rig;

  Expect(rig.harness.Run({Messages(KeyOn(kFirst, keysym::kDown, ""),
                                   KeyOn(kFirst, keysym::kDown, ""))}) == 1);

  Expect(rig.group.Selected() == 2);
  Expect(rig.heard == std::vector<std::size_t>{2});
}

// Covers: controls-state-in-app-part-1 R11: each repeat of a held key steps,
// with or without modifiers.
void TestEachRepeatOfAHeldArrowStepsWithModifiersToo() {
  Group rig;
  app::Key press = KeyOn(kFirst, keysym::kRight, "");
  press.modifiers = 2;
  app::Key repeat = KeyOn(kFirst, keysym::kRight, "");
  repeat.repeat = true;
  app::Key again = repeat;

  Expect(rig.harness.Run({Messages(std::move(press), std::move(repeat),
                                   std::move(again))}) == 1);

  Expect(rig.group.Selected() == 3);
}

// A radio group of the enabled options told, above a list that takes the
// keys, in a window that records the list's selections and the keys that
// reach it. The group is node 2 and its first option node 3.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct GroupAboveAList {
  explicit GroupAboveAList(const std::vector<std::string> &texts)
      : window(harness.MakeWindow()),
        column(window.SetContent(std::make_unique<Column>())->get()) {
    auto made = RadioGroup::Make(texts);
    Expect(made.has_value());
    auto added = column.Add(std::move(*made));
    Expect(added.has_value());
    group = &added->get();
    auto list_added = column.Add(std::make_unique<List>());
    Expect(list_added.has_value());
    List &list = list_added->get();
    Expect(list.SetRowCount(10).has_value());
    Expect(list.SetKeysEnabled(true).has_value());
    list.OnSelected([this](std::uint32_t row) {
      reached.push_back("row " + std::to_string(row));
    });
    window.OnKey([this](const Key &key) {
      const std::string press = key.repeat ? "repeat" : "press";
      reached.push_back(key.pressed ? press : "release");
    });
  }

  // Presses Down, repeats it and releases it, while the first option has the
  // focus.
  void HoldDown() {
    app::Key repeat = KeyOn(3, keysym::kDown, "");
    repeat.repeat = true;
    app::Key release = KeyOn(3, keysym::kDown, "");
    release.pressed = false;
    Expect(harness.Run({Messages(KeyOn(3, keysym::kDown, ""), std::move(repeat),
                                 std::move(release))}) == 1);
  }

  Harness harness;
  Window &window;
  Column &column;
  RadioGroup *group = nullptr;
  std::vector<std::string> reached;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Covers: controls-state-in-app-part-1 R11
void TestAGroupsArrowsReachNoListAndNoKeyHandler() {
  GroupAboveAList rig({"A", "B", "C"});

  rig.HoldDown();

  Expect(rig.group->Selected() == 2);
  Expect(rig.reached.empty());
}

// Covers: controls-state-in-app-part-1 R11: even with no other option to
// select.
void TestArrowsWithNoOtherEnabledOptionStillStopAtTheGroup() {
  GroupAboveAList rig({"A", "B"});
  Expect(Parts::Node(*rig.group)
             .State()
             .Children()
             .at(1)
             ->Edit([](auto &record) { record.item.enabled = false; })
             .has_value());

  rig.HoldDown();

  Expect(rig.group->Selected() == 0);
  Expect(rig.reached.empty());
}

// What a held Down that no group takes gives: the whole of it, in order, at
// the window's key handler.
const std::vector<std::string> kHeldDownGoesOn{"press", "repeat", "release"};

// Covers: controls-state-in-app-part-1 R7
void TestArrowsOfADisabledGroupReachTheListOrTheKeyHandler() {
  GroupAboveAList rig({"A", "B"});
  Expect(rig.group->SetEnabled(false).has_value());

  rig.HoldDown();

  Expect(rig.group->Selected() == 0);
  Expect(rig.reached == kHeldDownGoesOn);
}

// Covers: controls-state-in-app-part-1 R7
void TestArrowsOfAHiddenGroupReachTheListOrTheKeyHandler() {
  GroupAboveAList rig({"A", "B"});
  Expect(Parts::Hide(*rig.group, true).has_value());

  rig.HoldDown();

  Expect(rig.group->Selected() == 0);
  Expect(rig.reached == kHeldDownGoesOn);
}

// Each focus move the group asked for, as the node moved to, the group and
// whether it scrolls.
using Move = std::tuple<std::uint32_t, std::int32_t, bool>;

std::vector<Move> MovesOf(Harness &harness) {
  std::vector<Move> moves;
  for (const auto &each : SentOf<app::FocusField>(harness.Platform())) {
    moves.emplace_back(each.node, each.within, each.reveal);
  }
  return moves;
}

// The one move a group, node 1, sends to `option`.
std::vector<Move> OneMove(std::uint32_t option, bool reveal) {
  return {{option, static_cast<std::int32_t>(kGroup), reveal}};
}

// Covers: controls-state-in-app-part-1 R12
void TestClicksOnOptionsMoveTheFocusToTheLastWithoutScrolling() {
  Group rig;

  Expect(rig.harness.Run({Messages(RegionClicked(1, kSecond),
                                   RegionClicked(1, kThird))}) == 1);

  Expect(MovesOf(rig.harness) == OneMove(kThird, false));
}

// Covers: controls-state-in-app-part-1 R12
void TestAnArrowKeyMovesTheFocusAndScrollsToIt() {
  Group rig;

  Expect(rig.harness.Run({Messages(KeyOn(kFirst, keysym::kDown, ""))}) == 1);

  Expect(MovesOf(rig.harness) == OneMove(kSecond, true));
}

// Covers: controls-state-in-app-part-1 R12: only the turn's last change says
// whether the move scrolls.
void TestAClickAfterAnArrowKeyInATurnDoesNotScroll() {
  Group rig;

  Expect(rig.harness.Run({Messages(KeyOn(kFirst, keysym::kDown, ""),
                                   RegionClicked(1, kThird))}) == 1);

  Expect(MovesOf(rig.harness) == OneMove(kThird, false));
}

// Covers: controls-state-in-app-part-1 R12
void TestSetSelectedMovesTheFocusOnlyWhenTheSelectionChanges() {
  Group rig;
  Expect(rig.group.SetSelected(0).has_value());
  Expect(rig.harness.Run() == 1);
  Expect(MovesOf(rig.harness).empty());

  Group moved;
  Expect(moved.group.SetSelected(2).has_value());
  Expect(moved.harness.Run() == 1);
  Expect(MovesOf(moved.harness) == OneMove(kThird, false));
}

// The moves a group of three, above a field its handler focuses, sends for
// `input`. The group is node 2, its options 3, 5 and 7, the field 9.
std::vector<Move> MovesBesideAFocusedField(
    solibre::toolkit::testing::Batch input) {
  Harness harness;
  auto &column =
      harness.MakeWindow().SetContent(std::make_unique<Column>())->get();
  auto group = RadioGroup::Make({"A", "B", "C"});
  Expect(group.has_value());
  RadioGroup &added = column.Add(std::move(*group))->get();
  TextField &field = column.Add(std::make_unique<TextField>())->get();
  added.OnSelected([&field](std::size_t) { field.Focus(); });

  Expect(harness.Run({std::move(input)}) == 1);

  return MovesOf(harness);
}

// Covers: controls-state-in-app-part-1 R12: the acceptance's field, focused
// after a click on C and after an arrow key to it.
void TestAnAppsFocusInTheHandlerDecidesOverTheGroupsMove() {
  const std::vector<Move> field{{9, -1, true}};
  Expect(MovesBesideAFocusedField(Messages(RegionClicked(1, 7))) == field);
  Expect(MovesBesideAFocusedField(Messages(KeyOn(3, keysym::kUp, ""))) ==
         field);
}

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
}  // namespace

int main() {
  TestAnAppsFocusInTheHandlerDecidesOverTheGroupsMove();
  TestSetSelectedMovesTheFocusOnlyWhenTheSelectionChanges();
  TestAnArrowKeyMovesTheFocusAndScrollsToIt();
  TestAClickAfterAnArrowKeyInATurnDoesNotScroll();
  TestClicksOnOptionsMoveTheFocusToTheLastWithoutScrolling();
  TestEachRepeatOfAHeldArrowStepsWithModifiersToo();
  TestAGroupsArrowsReachNoListAndNoKeyHandler();
  TestArrowsWithNoOtherEnabledOptionStillStopAtTheGroup();
  TestArrowsOfADisabledGroupReachTheListOrTheKeyHandler();
  TestArrowsOfAHiddenGroupReachTheListOrTheKeyHandler();
  TestTwoWaitingDownKeysSelectTheOptionTwoOn();
  TestASetSelectedRefusedForRoomChangesNothing();
  TestASetSelectedOfWaitingOptionsGoesThroughInAFullTurn();
  TestASetSelectedOfAGroupJustAddedGoesThroughInAFullTurn();
  TestAHandlerMayDestroyItsGroup();
  TestAClickAndAnArrowStillSelectInAFullTurn();
  TestAHandlerSetsItsCheckboxBackInAFullTurn();
  TestAClickOnTheSelectedOptionChangesNothing();
  TestAClickOnAnOptionOfADisabledGroupChangesNothing();
  TestAClickAfterTheAppsSetSelectedRunsTheHandler();
  TestWaitingClicksOnOptionsRunTheHandlerOnceWithTheLast();
  TestASetOfTheStateACheckboxHasSendsNothing();
  TestAClickAfterTheAppTicksACheckboxRunsItsHandler();
  TestACheckboxsStateIsRightBetweenItsClicksAndItsHandlerRunsOnce();
  TestAClickTicksAnUntickedOrMixedCheckboxAndUnticksATickedOne();
  TestTheFocusRingSettingIsSentOnEveryOption();
  TestACheckboxTakesTheFocusRingSettingOnItsOwnNode();
  TestACheckboxIsAChoiceNodeOfItsTextWithTheCheckboxRole();
  TestTheSettersOfACheckboxSendTheValuesOfTheInterface();
  TestACheckboxTextOfOver4096BytesIsRefusedAndNothingChanges();
  TestAClickInEachReadReachesTheHandlerWithTheNewState();
  TestAHandlerThatSetsItsOwnCheckboxDoesNotRunAgain();
  TestARadioGroupOfTwoToSixteenOptionsOf1To255BytesIsMade();
  TestARadioGroupIsAColumnOfOptionsWithTheFirstSelected();
  TestSetSelectedMovesTheSelectionAndRefusesAnOptionItLacks();
  TestAChosenOptionIsSelectedTheOthersGoOffAndTheHandlerHearsItsIndex();
  TestAnAppSetSelectedInTheHandlerDecidesWhichOptionIsOn();
  TestADisabledGroupIsDisabledOnItsNodeAndEachOptionThroughIt();
  return check_status();
}
