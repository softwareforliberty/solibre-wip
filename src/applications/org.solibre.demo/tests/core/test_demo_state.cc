// Covers: toolkit-demo R58, toolkit-parts R57, R62
//
// What the demo decides, apart from the toolkit: the count its button adds to,
// the text its echo shows, and the digits its digits field keeps.
#include "core/demo_state.h"

#include <optional>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::demo::DemoState;
using solibre::demo::Tick;
using solibre::testing::Expect;

void TestTheCountStartsAtZeroAndEachClickAddsOne() {
  DemoState state;
  Expect(state.Count() == 0);

  state.Click();
  Expect(state.Count() == 1);
  state.Click();
  state.Click();
  Expect(state.Count() == 3);
}

void TestEachStateHasItsOwnCount() {
  DemoState first;
  const DemoState second;

  first.Click();

  Expect(first.Count() == 1);
  Expect(second.Count() == 0);
}

void TestTheEchoIsTheTextAfterItsPrefix() {
  Expect(DemoState::Echo("") == "You typed: ");
  Expect(DemoState::Echo("hello") == "You typed: hello");
  Expect(DemoState::Echo("a b  c") == "You typed: a b  c");
  // Bytes of any script stay as they were.
  Expect(DemoState::Echo("\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D") ==
         "You typed: \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D");
}

void TestDigitsKeepsEachAsciiDigitAndNothingElse() {
  Expect(DemoState::Digits("").empty());
  Expect(DemoState::Digits("0123456789") == "0123456789");
  Expect(DemoState::Digits("12ab3") == "123");
  Expect(DemoState::Digits("abc").empty());
  Expect(DemoState::Digits("1 2-3.4,5") == "12345");
  Expect(DemoState::Digits("007") == "007");
}

void TestDigitsDropsDigitsOfOtherScripts() {
  // Arabic-Indic and full-width digits are not ASCII digits.
  Expect(DemoState::Digits("\xD9\xA1\xD9\xA2\xD9\xA3").empty());
  Expect(DemoState::Digits("\xEF\xBC\x91\xEF\xBC\x92").empty());
  Expect(DemoState::Digits("1\xD9\xA1"
                           "2") == "12");
  // The bytes next to the digits' range are not digits.
  Expect(DemoState::Digits("/:").empty());
}

// Covers: toolkit-parts R57: the count can be set back.
void TestTheCountCanBeSetBack() {
  DemoState state;
  state.Click();
  state.Click();
  state.SetCount(1);
  Expect(state.Count() == 1);
}

// Covers: toolkit-showcase R30: `All fruit` is off, mixed or on by how many of
// the three are ticked.
void TestAllFruitIsMixedWhileSomeButNotAllAreTicked() {
  DemoState state;
  Expect(state.AllFruit() == Tick::kOff);

  state.SetFruit(0, true);
  Expect(state.AllFruit() == Tick::kMixed);
  state.SetFruit(1, true);
  Expect(state.AllFruit() == Tick::kMixed);
  state.SetFruit(2, true);
  Expect(state.AllFruit() == Tick::kOn);
  state.SetFruit(1, false);
  Expect(state.AllFruit() == Tick::kMixed);
  state.SetFruit(0, false);
  state.SetFruit(2, false);
  Expect(state.AllFruit() == Tick::kOff);
}

// Covers: toolkit-showcase R30: the caption names the ticked fruit.
void TestTheFruitCaptionNamesTheTickedFruitInOrder() {
  DemoState state;
  Expect(state.FruitCaption() == "Ticked: none");

  state.SetFruit(2, true);
  Expect(state.FruitCaption() == "Ticked: Plums");
  state.SetFruit(0, true);
  Expect(state.FruitCaption() == "Ticked: Apples, Plums");
  state.SetFruit(1, true);
  Expect(state.FruitCaption() == "Ticked: Apples, Pears, Plums");
}

// Covers: toolkit-showcase R30, Demo window: each widget's output is a caption
// of its label and the value.
void TestACaptionIsItsLabelAColonAndItsValue() {
  Expect(DemoState::Caption("Size", "Medium") == "Size: Medium");
  Expect(DemoState::Caption("Switch", "on") == "Switch: on");
  Expect(DemoState::Caption("Color", "") == "Color: ");
}

// Covers: toolkit-showcase R30, Demo window: an answer that may be none says
// `none`.
void TestAnAnswerCaptionSaysNoneForNoValue() {
  Expect(DemoState::Answered("Answer", "Second") == "Answer: Second");
  Expect(DemoState::Answered("Answer", std::nullopt) == "Answer: none");
  Expect(DemoState::Answered("Opened", "/home/a") == "Opened: /home/a");
}

// Covers: toolkit-showcase R30, Demo window: a save answer is the folder and
// the name.
void TestASavePathJoinsTheFolderAndTheName() {
  Expect(DemoState::SavePath("/home/a", "Untitled.txt") ==
         "/home/a/Untitled.txt");
}

// Covers: toolkit-showcase R30: each fruit is ticked on its own, and one past
// the fruit changes nothing.
void TestEachFruitIsTickedOnItsOwn() {
  DemoState state;
  state.SetFruit(1, true);

  Expect(!state.Fruit(0));
  Expect(state.Fruit(1));
  Expect(!state.Fruit(2));
  state.SetFruit(DemoState::kFruitCount, true);
  Expect(!state.Fruit(DemoState::kFruitCount));
  Expect(state.AllFruit() == Tick::kMixed);
}

}  // namespace

int main() {
  TestEachFruitIsTickedOnItsOwn();
  TestASavePathJoinsTheFolderAndTheName();
  TestAnAnswerCaptionSaysNoneForNoValue();
  TestACaptionIsItsLabelAColonAndItsValue();
  TestTheFruitCaptionNamesTheTickedFruitInOrder();
  TestAllFruitIsMixedWhileSomeButNotAllAreTicked();
  TestTheCountCanBeSetBack();
  TestTheCountStartsAtZeroAndEachClickAddsOne();
  TestEachStateHasItsOwnCount();
  TestTheEchoIsTheTextAfterItsPrefix();
  TestDigitsKeepsEachAsciiDigitAndNothingElse();
  TestDigitsDropsDigitsOfOtherScripts();
  return check_status();
}
