// Covers: basic-widgets R2, R4, R20, R21, R22, R24, R25, R26, R27, R29
//
// The number field through the public API: a field with an up and a down button
// at its end, what the app sets and reads, what the buttons and typed text
// show, what commits and clicks tell the app, the field's names and focus, and
// the number field disabled as a whole.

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
#include "solibre/toolkit/collapsible_section.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/modifiers.h"
#include "solibre/toolkit/number_field.h"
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
using solibre::toolkit::CollapsibleSection;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::NumberField;
using solibre::toolkit::testing::ChildrenOf;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::EditField;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::NodeWithText;
using solibre::toolkit::testing::ParentOf;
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

void TestANumberFieldIsAFieldWithAnUpAndADownButtonAtItsEnd() {
  Harness harness;
  (void)ContentOf<NumberField>(harness);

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
  (void)ContentOf<NumberField>(harness);

  Expect(harness.Run() == 1);

  Expect(LastFor<app::SetButton>(harness.Platform(), kUp).item.label ==
         "Increase");
  Expect(LastFor<app::SetButton>(harness.Platform(), kDown).item.label ==
         "Decrease");
}

// Covers: basic-widgets R20, R27
void TestTheAppSetsAndReadsTheValueWhichTheFieldShows() {
  Harness harness;
  NumberField &number_field = ContentOf<NumberField>(harness);
  Expect(number_field.Value() == 0);
  Expect(number_field
             .SetRange({.least = -1, .greatest = 1, .step = 0.05, .places = 2})
             .has_value());
  Expect(number_field.SetValue(0.5).has_value());
  Expect(Is(number_field.SetValue(2), Error::kOutOfRange));
  Expect(Is(number_field.SetRange({.least = 1, .greatest = 0}),
            Error::kOutOfRange));

  Expect(harness.Run() == 1);

  Expect(number_field.Value() == 0.5);
  Expect(LastFor<app::SetField>(harness.Platform(), kField).text == "0.50");
}

// Covers: basic-widgets R20
void TestANumberFieldShowsZeroWhenMadeAndHoldsAtMost32Characters() {
  Harness harness;
  (void)ContentOf<NumberField>(harness);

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
  NumberField &number_field = ContentOf<NumberField>(harness);
  std::vector<std::vector<bool>> seen;

  InTurns(harness,
          {[] {}, [&] { Expect(number_field.SetValue(100).has_value()); },
           [&] {
             seen.push_back(Enabled(harness));
             Expect(number_field.SetValue(50).has_value());
           },
           [&] {
             seen.push_back(Enabled(harness));
             Expect(number_field.SetRange({.least = 50}).has_value());
           },
           [&] { seen.push_back(Enabled(harness)); }});

  Expect(seen == (std::vector<std::vector<bool>>{
                     {false, true}, {true, true}, {true, false}}));
}

// Covers: basic-widgets R24, R26
void TestTypedTextEnablesTheButtonsAsItIsTypedAndIsWhatTheValueReads() {
  Harness harness;
  NumberField &number_field = ContentOf<NumberField>(harness);
  Expect(number_field.SetValue(100).has_value());
  std::vector<std::vector<bool>> seen;
  std::vector<double> values;

  InTurns(harness, {[] {}, [&] { EditField(harness, 1, kField, "100", "0"); },
                    [&] {
                      seen.push_back(Enabled(harness));
                      values.push_back(number_field.Value());
                      EditField(harness, 1, kField, "0", "5x");
                    },
                    [&] {
                      seen.push_back(Enabled(harness));
                      values.push_back(number_field.Value());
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
  auto added = box.Add(std::make_unique<Label>(std::string("Width")));
  auto field = box.Add(std::make_unique<NumberField>());
  Expect(added.has_value() && field.has_value());
  Label &label = added->get();
  NumberField &number_field = field->get();
  Expect(label.SetFor(number_field).has_value());

  // Nodes: the box 1, the label 2, the number field's row 3 and its field 4.
  Expect(harness.Run() == 1);
  Expect(LastFor<app::SetText>(harness.Platform(), 2).label_for == 4);
  Expect(LastFor<app::SetField>(harness.Platform(), 4).item.label == "Width");

  Expect(number_field.SetLabel("Height").has_value());
  Expect(harness.Run() == 1);
  Expect(LastFor<app::SetField>(harness.Platform(), 4).item.label == "Height");
  Expect(LastFor<app::SetBox>(harness.Platform(), 3).item.label.empty());
}

// Covers: basic-widgets R4, R24
void TestTheFieldIsTheNumberFieldOnlyTabStop() {
  Harness harness;
  (void)ContentOf<NumberField>(harness);

  Expect(harness.Run() == 1);

  Expect(std::cmp_equal(
      LastFor<app::SetBox>(harness.Platform(), kRow).focus_stop, kField));
}

// jscpd:ignore-start (each field widget's own ring test, on its own parts)
// Covers: basic-widgets R4: the ring setting is the text field's, which takes
// the focus; the row keeps its own.
void TestTheFocusRingSettingIsSentOnTheField() {
  Harness harness;
  NumberField &number_field = ContentOf<NumberField>(harness);
  Expect(number_field.SetFocusRing(false).has_value());

  Expect(harness.Run() == 1);

  Expect(!LastFor<app::SetField>(harness.Platform(), kField).item.focus_ring);
  Expect(LastFor<app::SetBox>(harness.Platform(), kRow).item.focus_ring);
}
// jscpd:ignore-end

// Covers: basic-widgets R4, R24: the worker disables all below a disabled box,
// and the buttons keep their own setting for when it is enabled again.
void TestADisabledNumberFieldIsDisabledAsAWholeAndKeepsItsLimits() {
  Harness harness;
  NumberField &number_field = ContentOf<NumberField>(harness);
  Expect(number_field.SetEnabled(false).has_value());
  Expect(number_field.SetValue(0).has_value());

  Expect(harness.Run() == 1);

  Expect(!LastFor<app::SetBox>(harness.Platform(), kRow).item.enabled);
  Expect(LastFor<app::SetButton>(harness.Platform(), kUp).item.enabled);
  Expect(!LastFor<app::SetButton>(harness.Platform(), kDown).item.enabled);
}

// Covers: basic-widgets R29
void TestFocusAsksForTheFieldsFocus() {
  Harness harness;
  NumberField &number_field = ContentOf<NumberField>(harness);

  InTurns(harness, {[] {}, [&] { number_field.Focus(); }, [] {}});

  const auto focus = SentOf<app::FocusField>(harness.Platform());
  Expect(focus.size() == 1 && focus.at(0).node == kField);
}

// Covers: basic-widgets R29
void TestTheFieldTakesTheFirstFocusUnlessTheAppSaysNot() {
  Harness harness;
  (void)ContentOf<NumberField>(harness);
  Expect(harness.Run() == 1);
  Expect(LastFor<app::SetField>(harness.Platform(), kField).first_focus);

  Harness second;
  ContentOf<NumberField>(second).SetFirstFocus(false);
  Expect(second.Run() == 1);
  Expect(!LastFor<app::SetField>(second.Platform(), kField).first_focus);
}

// Keeps every value the `number_field` tells its handler of in `heard`.
void Listen(NumberField &number_field, std::vector<double> &heard) {
  number_field.OnChanged([&heard](double value) { heard.push_back(value); });
}

// Covers: basic-widgets R21, R25
void TestEnterCommitsTheTypedTextAndTellsTheHandlerOnce() {
  Harness harness;
  NumberField &number_field = ContentOf<NumberField>(harness);
  std::vector<double> heard;
  Listen(number_field, heard);
  Expect(number_field.SetValue(10).has_value());

  InTurns(harness, {[] {}, [&] { EditField(harness, 1, kField, "10", "250"); },
                    [&] { SubmitField(harness, 1, kField); },
                    [&] { SubmitField(harness, 1, kField); }, [] {}});

  Expect(heard == std::vector<double>{100});
  Expect(LastFor<app::SetField>(harness.Platform(), kField).text == "100");
  Expect(number_field.Value() == 100);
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
    NumberField &number_field = ContentOf<NumberField>(harness);
    std::vector<double> heard;
    Listen(number_field, heard);

    InTurns(harness,
            {[] {}, [&] { EditField(harness, 1, kField, "0", "7"); },
             [&] { Expect(number_field.SetEnabled(!disabled).has_value()); },
             [] {}},
            {Messages(), FieldFocus(true), Messages(), FieldFocus(false)});

    Expect(heard == std::vector<double>{7});
    Expect(number_field.Value() == 7);
  }
}

// Covers: basic-widgets R22, R24, R25
void TestAClickCommitsThenStepsAndTellsTheHandlerOnceWithTheFinalValue() {
  Harness harness;
  NumberField &number_field = ContentOf<NumberField>(harness);
  std::vector<double> heard;
  Listen(number_field, heard);
  Expect(number_field.SetValue(100).has_value());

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
  NumberField &number_field = ContentOf<NumberField>(harness);
  std::vector<double> heard;
  Listen(number_field, heard);
  Expect(number_field.SetValue(100).has_value());

  // At the limit, and then typing 99 and stepping back up to it.
  InTurns(harness,
          {[] {}, [] {}, [&] { EditField(harness, 1, kField, "100", "99"); },
           [] {}},
          {Messages(), Messages(RegionClicked(1, kUp)), Messages(),
           Messages(RegionClicked(1, kUp))});

  Expect(heard.empty());
  Expect(number_field.Value() == 100);
  Expect(LastFor<app::SetField>(harness.Platform(), kField).text == "100");
}

// Covers: basic-widgets R4: a click sent before the app disabled the number
// field still arrives, and does nothing.
void TestAClickOnADisabledNumberFieldDoesNothing() {
  Harness harness;
  NumberField &number_field = ContentOf<NumberField>(harness);
  std::vector<double> heard;
  Listen(number_field, heard);
  Expect(number_field.SetValue(5).has_value());
  Expect(number_field.SetEnabled(false).has_value());

  Expect(harness.Run({Messages(RegionClicked(1, kUp)),
                      Messages(RegionClicked(1, kDown))}) == 1);

  Expect(heard.empty());
  Expect(number_field.Value() == 5);
}

// Covers: basic-widgets R16: the click on the up button was made while it
// still showed, and comes once its section has hidden it.
void TestAClickThatComesOnceTheNumberFieldIsHiddenDoesNothing() {
  // In a section, 1, whose header is 2, the up button's id.
  constexpr std::uint32_t kHiddenUp = 10;
  Harness harness;
  auto made = CollapsibleSection::Make(harness.App(), "Sound");
  Expect(made.has_value());
  auto section = harness.MakeWindow().SetContent(std::move(*made));
  Expect(section.has_value());
  auto placed = section->get().SetContent(std::make_unique<NumberField>());
  Expect(placed.has_value());
  std::vector<double> heard;
  Listen(placed->get(), heard);

  Expect(harness.Run({Messages(RegionClicked(1, 2),
                               RegionClicked(1, kHiddenUp))}) == 1);

  Expect(ParentOf(harness, NodeWithText(harness, "\xE2\x96\xB2")) == kHiddenUp);
  Expect(!section->get().IsExpanded());
  Expect(heard.empty() && placed->get().Value() == 0);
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

// A number field as its window's content, with the values its handler heard and
// the keys the window's key handler heard.
struct Keyed {
  Keyed() {
    auto content = window.SetContent(std::make_unique<NumberField>());
    Expect(content.has_value());
    number_field = &content->get();
    Listen(*number_field, values);
    window.OnKey([this](const solibre::toolkit::Key &key) {
      keys.push_back(key.keysym);
    });
  }

  Harness harness;
  solibre::toolkit::Window &window = harness.MakeWindow();
  NumberField *number_field = nullptr;
  std::vector<double> values;
  std::vector<std::uint32_t> keys;
};

// Covers: basic-widgets R23, R25
void TestUpAndDownStepOnAPressAndEachRepeat() {
  Keyed rig;
  Expect(rig.number_field->SetValue(50).has_value());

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
  Expect(rig.number_field->SetValue(50).has_value());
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
// destroy the number field.
void TestTheHandlerMaySetTheValueOrDestroyTheNumberField() {
  Harness harness;
  NumberField &number_field = ContentOf<NumberField>(harness);
  number_field.OnChanged([&number_field](double) {
    Expect(number_field.SetValue(3).has_value());
  });
  Expect(harness.Run({Messages(RegionClicked(1, kUp))}) == 1);
  Expect(LastFor<app::SetField>(harness.Platform(), kField).text == "3");

  // Each way the handler is reached, with the number field gone after it.
  for (const bool by_click : {true, false}) {
    Harness other;
    solibre::toolkit::Window &window = other.MakeWindow();
    auto content = window.SetContent(std::make_unique<NumberField>());
    Expect(content.has_value());
    NumberField &doomed = content->get();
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
  TestANumberFieldIsAFieldWithAnUpAndADownButtonAtItsEnd();
  TestTheButtonsAreNamedIncreaseAndDecrease();
  TestTheAppSetsAndReadsTheValueWhichTheFieldShows();
  TestANumberFieldShowsZeroWhenMadeAndHoldsAtMost32Characters();
  TestAButtonIsDisabledWhileTheValueIsItsLimit();
  TestTypedTextEnablesTheButtonsAsItIsTypedAndIsWhatTheValueReads();
  TestALinkedLabelAndSetLabelNameTheField();
  TestTheFieldIsTheNumberFieldOnlyTabStop();
  TestTheFocusRingSettingIsSentOnTheField();
  TestADisabledNumberFieldIsDisabledAsAWholeAndKeepsItsLimits();
  TestFocusAsksForTheFieldsFocus();
  TestTheFieldTakesTheFirstFocusUnlessTheAppSaysNot();
  TestEnterCommitsTheTypedTextAndTellsTheHandlerOnce();
  TestLosingTheFocusCommitsTheTypedText();
  TestAClickCommitsThenStepsAndTellsTheHandlerOnceWithTheFinalValue();
  TestAClickThatLeavesTheValueAsItWasCallsNothing();
  TestAClickOnADisabledNumberFieldDoesNothing();
  TestAClickThatComesOnceTheNumberFieldIsHiddenDoesNothing();
  TestTheHandlerMaySetTheValueOrDestroyTheNumberField();
  TestUpAndDownStepOnAPressAndEachRepeat();
  TestAKeyCommitsEvenWhenItsButtonIsDisabled();
  TestAKeyWithAModifierIsNotTaken();
  TestTheReleaseOfATakenKeyIsTakenWhateverIsHeldByThen();
  TestANewPressThatGoesOnKeepsItsRelease();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto,misc-non-private-member-variables-in-classes)
