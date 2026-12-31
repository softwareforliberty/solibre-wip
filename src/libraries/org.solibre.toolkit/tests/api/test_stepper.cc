// Covers: basic-widgets R2, R4, R20, R24, R26, R27, R29
//
// The stepper through the public API: a field with an up and a down button at
// its end, what the app sets and reads, what the buttons and typed text show,
// the field's names and focus, and the stepper disabled as a whole.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "edit_field.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/stepper.h"
// jscpd:ignore-end

// The numbers are ids and sizes: the row is node 1, its field node 2, the
// column node 3, the up button node 4 with its text 5, and the down button
// node 6 with its text 7.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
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
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

constexpr std::uint32_t kRow = 1;
constexpr std::uint32_t kField = 2;
constexpr std::uint32_t kColumn = 3;
constexpr std::uint32_t kUp = 4;
constexpr std::uint32_t kUpText = 5;
constexpr std::uint32_t kDown = 6;
constexpr std::uint32_t kDownText = 7;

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
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
