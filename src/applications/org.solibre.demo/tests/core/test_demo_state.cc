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

// Covers: toolkit-parts R62: the status says none until something answers.
void TestTheStatusSaysNoneAndNoSearchAtFirst() {
  const DemoState state;
  Expect(state.Status() == "Answer: none, search: ");
}

// Covers: toolkit-parts R62: an answer is the picked item's title, and nothing
// chosen is none again.
void TestTheStatusHoldsTheLastAnswerAndSearch() {
  DemoState state;
  state.Answer("Second");
  state.Search("abc");
  Expect(state.Status() == "Answer: Second, search: abc");

  state.Answer(std::nullopt);
  Expect(state.Status() == "Answer: none, search: abc");
  state.Answer("Delete");
  state.Search("");
  Expect(state.Status() == "Answer: Delete, search: ");
}

// Covers: toolkit-parts R57: the count can be set back.
void TestTheCountCanBeSetBack() {
  DemoState state;
  state.Click();
  state.Click();
  state.SetCount(1);
  Expect(state.Count() == 1);
}

}  // namespace

int main() {
  TestTheStatusSaysNoneAndNoSearchAtFirst();
  TestTheStatusHoldsTheLastAnswerAndSearch();
  TestTheCountCanBeSetBack();
  TestTheCountStartsAtZeroAndEachClickAddsOne();
  TestEachStateHasItsOwnCount();
  TestTheEchoIsTheTextAfterItsPrefix();
  TestDigitsKeepsEachAsciiDigitAndNothingElse();
  TestDigitsDropsDigitsOfOtherScripts();
  return check_status();
}
