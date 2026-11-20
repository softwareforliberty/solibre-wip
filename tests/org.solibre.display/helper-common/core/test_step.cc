// Covers: seat-helper-split R2, R4, R35
//
// What one request gives, over any interface: nothing to send, no end, no
// fatal error and no line, until it is set.
#include "helper-common/core/step.h"

#include <string>
#include <utility>

#include "../../../support/check.h"

namespace {

using solibre::display::Step;

void TestAStepStartsEmpty() {
  const Step<int> step;
  CHECK(step.send.empty());
  CHECK(!step.end);
  CHECK(!step.fatal);
  CHECK(step.lines.empty());
}

void TestAStepHoldsItsMessagesInOrderAndItsLines() {
  Step<std::string> step;
  step.send.emplace_back("one");
  step.send.emplace_back("two");
  step.lines.emplace_back("a line");
  step.fatal = true;
  step.end = true;
  CHECK(step.send.size() == 2);
  CHECK(step.send[0] == "one");
  CHECK(step.send[1] == "two");
  CHECK(step.lines.size() == 1);
  CHECK(step.fatal);
  CHECK(step.end);
}

void TestAStepMoves() {
  Step<std::string> step;
  step.send.emplace_back("kept");
  const Step<std::string> moved = std::move(step);
  CHECK(moved.send.size() == 1);
  CHECK(moved.send[0] == "kept");
}

}  // namespace

int main() {
  TestAStepStartsEmpty();
  TestAStepHoldsItsMessagesInOrderAndItsLines();
  TestAStepMoves();
  return check_status();
}
