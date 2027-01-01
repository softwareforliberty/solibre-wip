// Covers: basic-widgets R2, R4, R20, R21, R22, R24, R25, R26, R27, R29
//
// The stepper through the public API: a field with an up and a down button at
// its end, what the app sets and reads, what the buttons and typed text show,
// what commits and clicks tell the app, the field's names and focus, and the
// stepper disabled as a whole.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../region_click.h"
#include "edit_field.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/modifiers.h"
#include "solibre/toolkit/stepper.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"
// jscpd:ignore-end

// The numbers are ids and sizes: the row is node 1, its field node 2, the
// column node 3, the up button node 4 with its text 5, and the down button
// node 6 with its text 7.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto,misc-non-private-member-variables-in-classes)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Box;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::Stepper;
using solibre::toolkit::testing::ChildrenOf;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::EditField;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::RegionClicked;
using solibre::toolkit::testing::SentOf;
using solibre::toolkit::testing::SubmitField;
// jscpd:ignore-end

constexpr std::uint32_t kRow = 1;
constexpr std::uint32_t kField = 2;
constexpr std::uint32_t kColumn = 3;
constexpr std::uint32_t kUp = 4;
constexpr std::uint32_t kUpText = 5;
constexpr std::uint32_t kDown = 6;
constexpr std::uint32_t kDownText = 7;
constexpr std::uint32_t kUpKey = 0xff52;
constexpr std::uint32_t kDownKey = 0xff54;

void TestAStepperIsAFieldWithAnUpAndADownButtonAtItsEnd() {
  Harness harness;
  (void)ContentOf<Stepper>(harness);

  Expect(harness.Run() == 1);

  Expect(ChildrenOf(harness, kRow) ==
         (std::vector<std::uint32_t>{kField, kColumn}));
  Expect(ChildrenOf(harness, kColumn) ==
         (std::vector<std::uint32_t>{kUp, kDown}));
  const auto row = LastFor<app::SetBox>(harness.Platform(), kRow);
  Expect(row.item.width == 120 && row.item.height == 36);
  Expect(row.direction == app::Direction::kRow && row.gap == "4");
  Expect(LastFor<app::SetField>(harness.Platform(), kField).item.grow == 1);
  Expect(LastFor<app::SetBox>(harness.Platform(), kColumn).direction ==
         app::Direction::kColumn);
  for (const std::uint32_t id : {kUp, kDown}) {
    const auto button = LastFor<app::SetButton>(harness.Platform(), id);
    Expect(button.item.width == 24 && button.item.height == 18);
    Expect(button.container.padding_top == "0" &&
           button.container.padding_left == "0");
  }
  Expect(LastFor<app::SetText>(harness.Platform(), kUpText).text ==
         "\xE2\x96\xB2");
  Expect(LastFor<app::SetText>(harness.Platform(), kDownText).text ==
         "\xE2\x96\xBC");
}

// Covers: basic-widgets R29
void TestTheButtonsAreNamedIncreaseAndDecrease() {
  Harness harness;
  (void)ContentOf<Stepper>(harness);

  Expect(harness.Run() == 1);

  Expect(LastFor<app::SetButton>(harness.Platform(), kUp).item.label ==
         "Increase");
  Expect(LastFor<app::SetButton>(harness.Platform(), kDown).item.label ==
         "Decrease");
}

// Covers: basic-widgets R20, R27
void TestTheAppSetsAndReadsTheValueWhichTheFieldShows() {
  Harness harness;
  Stepper &stepper = ContentOf<Stepper>(harness);
  Expect(stepper.Value() == 0);
  Expect(
      stepper.SetRange({.least = -1, .greatest = 1, .step = 0.05, .places = 2})
          .has_value());
  Expect(stepper.SetValue(0.5).has_value());
  Expect(Is(stepper.SetValue(2), Error::kOutOfRange));
  Expect(Is(stepper.SetRange({.least = 1, .greatest = 0}), Error::kOutOfRange));

  Expect(harness.Run() == 1);

  Expect(stepper.Value() == 0.5);
  Expect(LastFor<app::SetField>(harness.Platform(), kField).text == "0.50");
}

// Covers: basic-widgets R20
void TestAStepperShowsZeroWhenMadeAndHoldsAtMost32Characters() {
  Harness harness;
  (void)ContentOf<Stepper>(harness);

  Expect(harness.Run() == 1);

  const auto field = LastFor<app::SetField>(harness.Platform(), kField);
  Expect(field.text == "0" && field.max_length == 32);
}

// Whether the app last sent the up and the down button as enabled, in that
// order.
std::vector<bool> Enabled(Harness &harness) {
  return {LastFor<app::SetButton>(harness.Platform(), kUp).item.enabled,
          LastFor<app::SetButton>(harness.Platform(), kDown).item.enabled};
}

// Covers: basic-widgets R24
void TestAButtonIsDisabledWhileTheValueIsItsLimit() {
  Harness harness;
  Stepper &stepper = ContentOf<Stepper>(harness);
  std::vector<std::vector<bool>> seen;

  InTurns(harness, {[] {}, [&] { Expect(stepper.SetValue(100).has_value()); },
                    [&] {
                      seen.push_back(Enabled(harness));
                      Expect(stepper.SetValue(50).has_value());
                    },
                    [&] {
                      seen.push_back(Enabled(harness));
                      Expect(stepper.SetRange({.least = 50}).has_value());
                    },
                    [&] { seen.push_back(Enabled(harness)); }});

  Expect(seen == (std::vector<std::vector<bool>>{
                     {false, true}, {true, true}, {true, false}}));
}

// Covers: basic-widgets R24, R26
void TestTypedTextEnablesTheButtonsAsItIsTypedAndIsWhatTheValueReads() {
  Harness harness;
  Stepper &stepper = ContentOf<Stepper>(harness);
  Expect(stepper.SetValue(100).has_value());
  std::vector<std::vector<bool>> seen;
  std::vector<double> values;

  InTurns(harness, {[] {}, [&] { EditField(harness, 1, kField, "100", "0"); },
                    [&] {
                      seen.push_back(Enabled(harness));
                      values.push_back(stepper.Value());
                      EditField(harness, 1, kField, "0", "5x");
                    },
                    [&] {
                      seen.push_back(Enabled(harness));
                      values.push_back(stepper.Value());
                    }});

  Expect(seen ==
         (std::vector<std::vector<bool>>{{true, false}, {false, true}}));
  Expect(values == (std::vector<double>{0, 100}));
  // The typed text is left as typed.
  Expect(LastFor<app::SetField>(harness.Platform(), kField).text == "100");
}

// Covers: basic-widgets R29
void TestALinkedLabelAndSetLabelNameTheField() {
  Harness harness;
  Box &box = ContentOf<Box>(harness);
  Label &label = box.Add(std::make_unique<Label>(std::string("Width"))).value();
  Stepper &stepper = box.Add(std::make_unique<Stepper>()).value();
  Expect(label.SetFor(stepper).has_value());

  // Nodes: the box 1, the label 2, the stepper's row 3 and its field 4.
  Expect(harness.Run() == 1);
  Expect(LastFor<app::SetText>(harness.Platform(), 2).label_for == 4);
  Expect(LastFor<app::SetField>(harness.Platform(), 4).item.label == "Width");

  Expect(stepper.SetLabel("Height").has_value());
  Expect(harness.Run() == 1);
  Expect(LastFor<app::SetField>(harness.Platform(), 4).item.label == "Height");
  Expect(LastFor<app::SetBox>(harness.Platform(), 3).item.label.empty());
}

// Covers: basic-widgets R4, R24
void TestTheFieldIsTheStepperOnlyTabStop() {
  Harness harness;
  (void)ContentOf<Stepper>(harness);

  Expect(harness.Run() == 1);

  Expect(std::cmp_equal(
      LastFor<app::SetBox>(harness.Platform(), kRow).focus_stop, kField));
}

// Covers: basic-widgets R4, R24: the worker disables all below a disabled box,
// and the buttons keep their own setting for when it is enabled again.
void TestADisabledStepperIsDisabledAsAWholeAndKeepsItsLimits() {
  Harness harness;
  Stepper &stepper = ContentOf<Stepper>(harness);
  Expect(stepper.SetEnabled(false).has_value());
  Expect(stepper.SetValue(0).has_value());

  Expect(harness.Run() == 1);

  Expect(!LastFor<app::SetBox>(harness.Platform(), kRow).item.enabled);
  Expect(LastFor<app::SetButton>(harness.Platform(), kUp).item.enabled);
  Expect(!LastFor<app::SetButton>(harness.Platform(), kDown).item.enabled);
}

// Covers: basic-widgets R29
void TestFocusAsksForTheFieldsFocus() {
  Harness harness;
  Stepper &stepper = ContentOf<Stepper>(harness);

  InTurns(harness, {[] {}, [&] { stepper.Focus(); }, [] {}});

  const auto focus = SentOf<app::FocusField>(harness.Platform());
  Expect(focus.size() == 1 && focus.at(0).node == kField);
}

// Covers: basic-widgets R29
void TestTheFieldTakesTheFirstFocusUnlessTheAppSaysNot() {
  Harness harness;
  (void)ContentOf<Stepper>(harness);
  Expect(harness.Run() == 1);
  Expect(LastFor<app::SetField>(harness.Platform(), kField).first_focus);

  Harness second;
  ContentOf<Stepper>(second).SetFirstFocus(false);
  Expect(second.Run() == 1);
  Expect(!LastFor<app::SetField>(second.Platform(), kField).first_focus);
}

// Keeps every value `stepper` tells its handler of in `heard`.
void Listen(Stepper &stepper, std::vector<double> &heard) {
  stepper.OnChanged([&heard](double value) { heard.push_back(value); });
}

// Covers: basic-widgets R21, R25
void TestEnterCommitsTheTypedTextAndTellsTheHandlerOnce() {
  Harness harness;
  Stepper &stepper = ContentOf<Stepper>(harness);
  std::vector<double> heard;
  Listen(stepper, heard);
  Expect(stepper.SetValue(10).has_value());

  InTurns(harness, {[] {}, [&] { EditField(harness, 1, kField, "10", "250"); },
                    [&] { SubmitField(harness, 1, kField); },
                    [&] { SubmitField(harness, 1, kField); }, [] {}});

  Expect(heard == std::vector<double>{100});
  Expect(LastFor<app::SetField>(harness.Platform(), kField).text == "100");
  Expect(stepper.Value() == 100);
}

// The field given the focus, and losing it.
solibre::toolkit::testing::Batch FieldFocus(bool focused) {
  return Messages(
      app::FieldFocus{.window = 1, .node = kField, .focused = focused});
}

// Covers: basic-widgets R21, R25
void TestLosingTheFocusCommitsTheTypedText() {
  for (const bool disabled : {false, true}) {
    Harness harness;
    Stepper &stepper = ContentOf<Stepper>(harness);
    std::vector<double> heard;
    Listen(stepper, heard);

    InTurns(harness,
            {[] {}, [&] { EditField(harness, 1, kField, "0", "7"); },
             [&] { Expect(stepper.SetEnabled(!disabled).has_value()); }, [] {}},
            {Messages(), FieldFocus(true), Messages(), FieldFocus(false)});

    Expect(heard == std::vector<double>{7});
    Expect(stepper.Value() == 7);
  }
}

// Covers: basic-widgets R22, R24, R25
void TestAClickCommitsThenStepsAndTellsTheHandlerOnceWithTheFinalValue() {
  Harness harness;
  Stepper &stepper = ContentOf<Stepper>(harness);
  std::vector<double> heard;
  Listen(stepper, heard);
  Expect(stepper.SetValue(100).has_value());

  InTurns(harness,
          {[] {}, [&] { EditField(harness, 1, kField, "100", "50"); }, [] {},
           [] {}},
          {Messages(), Messages(), Messages(RegionClicked(1, kUp))});

  Expect(heard == std::vector<double>{51});
  Expect(LastFor<app::SetField>(harness.Platform(), kField).text == "51");
  Expect(LastFor<app::SetButton>(harness.Platform(), kUp).item.enabled);
}

// Covers: basic-widgets R24, R25
void TestAClickThatLeavesTheValueAsItWasCallsNothing() {
  Harness harness;
  Stepper &stepper = ContentOf<Stepper>(harness);
  std::vector<double> heard;
  Listen(stepper, heard);
  Expect(stepper.SetValue(100).has_value());

  // At the limit, and then typing 99 and stepping back up to it.
  InTurns(harness,
          {[] {}, [] {}, [&] { EditField(harness, 1, kField, "100", "99"); },
           [] {}},
          {Messages(), Messages(RegionClicked(1, kUp)), Messages(),
           Messages(RegionClicked(1, kUp))});

  Expect(heard.empty());
  Expect(stepper.Value() == 100);
  Expect(LastFor<app::SetField>(harness.Platform(), kField).text == "100");
}

// Covers: basic-widgets R4: a click sent before the app disabled the stepper
// still arrives, and does nothing.
void TestAClickOnADisabledStepperDoesNothing() {
  Harness harness;
  Stepper &stepper = ContentOf<Stepper>(harness);
  std::vector<double> heard;
  Listen(stepper, heard);
  Expect(stepper.SetValue(5).has_value());
  Expect(stepper.SetEnabled(false).has_value());

  Expect(harness.Run({Messages(RegionClicked(1, kUp)),
                      Messages(RegionClicked(1, kDown))}) == 1);

  Expect(heard.empty());
  Expect(stepper.Value() == 5);
}

// A key sent while the worker's focus is the field.
app::Key KeyOnField(std::uint32_t keysym, bool pressed, bool repeat = false,
                    std::uint8_t modifiers = 0) {
  return app::Key{.window = 1,
                  .keysym = keysym,
                  .text = "",
                  .pressed = pressed,
                  .repeat = repeat,
                  .modifiers = modifiers,
                  .focus = kField};
}

// A stepper as its window's content, with the values its handler heard and the
// keys the window's key handler heard.
struct Keyed {
  Keyed() {
    auto content = window.SetContent(std::make_unique<Stepper>());
    Expect(content.has_value());
    stepper = &content->get();
    Listen(*stepper, values);
    window.OnKey([this](const solibre::toolkit::Key &key) {
      keys.push_back(key.keysym);
    });
  }

  Harness harness;
  solibre::toolkit::Window &window = harness.MakeWindow();
  Stepper *stepper = nullptr;
  std::vector<double> values;
  std::vector<std::uint32_t> keys;
};

// Covers: basic-widgets R23, R25
void TestUpAndDownStepOnAPressAndEachRepeat() {
  Keyed rig;
  Expect(rig.stepper->SetValue(50).has_value());

  Expect(rig.harness.Run({Messages(KeyOnField(kUpKey, true)),
                          Messages(KeyOnField(kUpKey, true, true)),
                          Messages(KeyOnField(kUpKey, false)),
                          Messages(KeyOnField(kDownKey, true)),
                          Messages(KeyOnField(kDownKey, false))}) == 1);

  Expect(rig.values == (std::vector<double>{51, 52, 51}));
  Expect(rig.keys.empty());
}

// Covers: basic-widgets R23: typed text takes the value to the top, which
// disables the up button, and the key still commits it.
void TestAKeyCommitsEvenWhenItsButtonIsDisabled() {
  Keyed rig;

  InTurns(rig.harness,
          {[] {}, [&] { EditField(rig.harness, 1, kField, "0", "100"); }, [] {},
           [] {}},
          {Messages(), Messages(), Messages(KeyOnField(kUpKey, true))});

  Expect(rig.values == std::vector<double>{100});
  Expect(LastFor<app::SetField>(rig.harness.Platform(), kField).text == "100");
}

// Covers: basic-widgets R23: the field takes Super+Up for itself, and the
// window hears the others.
void TestAKeyWithAModifierIsNotTaken() {
  Keyed rig;
  Expect(rig.stepper->SetValue(50).has_value());
  std::vector<solibre::toolkit::Modifiers> heard;
  rig.window.OnKey([&heard](const solibre::toolkit::Key &key) {
    heard.push_back(key.modifiers);
  });

  // Super is bit 1, Shift 2, Alt 4 and Ctrl 8.
  std::vector<solibre::toolkit::testing::Batch> pressed;
  for (const std::uint8_t held :
       std::initializer_list<std::uint8_t>{1, 2, 4, 8}) {
    pressed.emplace_back(Messages(KeyOnField(kUpKey, true, false, held)));
    pressed.emplace_back(Messages(KeyOnField(kUpKey, false, false, held)));
  }
  Expect(rig.harness.Run(pressed) == 1);

  Expect(rig.values.empty());
  const auto held = [](std::uint8_t bits) {
    return solibre::toolkit::Modifiers::FromBits(bits);
  };
  Expect(heard == (std::vector<solibre::toolkit::Modifiers>{
                      held(2), held(2), held(4), held(4), held(8), held(8)}));
}

// Covers: basic-widgets R23
void TestTheReleaseOfATakenKeyIsTakenWhateverIsHeldByThen() {
  Keyed rig;

  Expect(rig.harness.Run({Messages(KeyOnField(kUpKey, true)),
                          Messages(KeyOnField(kUpKey, false, false, 2))}) == 1);

  Expect(rig.keys.empty());
}

// Covers: basic-widgets R23: a release that never came must not claim the
// release of a later press that went on.
void TestANewPressThatGoesOnKeepsItsRelease() {
  Keyed rig;

  Expect(rig.harness.Run({Messages(KeyOnField(kUpKey, true)),
                          Messages(KeyOnField(kUpKey, true, false, 2)),
                          Messages(KeyOnField(kUpKey, false, false, 2))}) == 1);

  Expect(rig.keys.size() == 2);
}

// Covers: basic-widgets R25: the handler runs last, so it may set the value or
// destroy the stepper.
void TestTheHandlerMaySetTheValueOrDestroyTheStepper() {
  Harness harness;
  Stepper &stepper = ContentOf<Stepper>(harness);
  stepper.OnChanged(
      [&stepper](double) { Expect(stepper.SetValue(3).has_value()); });
  Expect(harness.Run({Messages(RegionClicked(1, kUp))}) == 1);
  Expect(LastFor<app::SetField>(harness.Platform(), kField).text == "3");

  // Each way the handler is reached, with the stepper gone after it.
  for (const bool by_click : {true, false}) {
    Harness other;
    solibre::toolkit::Window &window = other.MakeWindow();
    auto content = window.SetContent(std::make_unique<Stepper>());
    Expect(content.has_value());
    Stepper &doomed = content->get();
    int heard = 0;
    doomed.OnChanged([&window, &heard](double) {
      ++heard;
      Expect(window.SetContent(std::make_unique<Box>()).has_value());
    });
    if (by_click) {
      Expect(other.Run({Messages(RegionClicked(1, kUp))}) == 1);
    } else {
      InTurns(other,
              {[] {}, [&] { EditField(other, 1, kField, "0", "7"); }, [] {}},
              {Messages(), FieldFocus(true), FieldFocus(false)});
    }
    Expect(heard == 1);
  }
}

}  // namespace

int main() {
  TestAStepperIsAFieldWithAnUpAndADownButtonAtItsEnd();
  TestTheButtonsAreNamedIncreaseAndDecrease();
  TestTheAppSetsAndReadsTheValueWhichTheFieldShows();
  TestAStepperShowsZeroWhenMadeAndHoldsAtMost32Characters();
  TestAButtonIsDisabledWhileTheValueIsItsLimit();
  TestTypedTextEnablesTheButtonsAsItIsTypedAndIsWhatTheValueReads();
  TestALinkedLabelAndSetLabelNameTheField();
  TestTheFieldIsTheStepperOnlyTabStop();
  TestADisabledStepperIsDisabledAsAWholeAndKeepsItsLimits();
  TestFocusAsksForTheFieldsFocus();
  TestTheFieldTakesTheFirstFocusUnlessTheAppSaysNot();
  TestEnterCommitsTheTypedTextAndTellsTheHandlerOnce();
  TestLosingTheFocusCommitsTheTypedText();
  TestAClickCommitsThenStepsAndTellsTheHandlerOnceWithTheFinalValue();
  TestAClickThatLeavesTheValueAsItWasCallsNothing();
  TestAClickOnADisabledStepperDoesNothing();
  TestTheHandlerMaySetTheValueOrDestroyTheStepper();
  TestUpAndDownStepOnAPressAndEachRepeat();
  TestAKeyCommitsEvenWhenItsButtonIsDisabled();
  TestAKeyWithAModifierIsNotTaken();
  TestTheReleaseOfATakenKeyIsTakenWhateverIsHeldByThen();
  TestANewPressThatGoesOnKeepsItsRelease();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto,misc-non-private-member-variables-in-classes)
