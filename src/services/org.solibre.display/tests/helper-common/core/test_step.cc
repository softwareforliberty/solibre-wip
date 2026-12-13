// Covers: seat-helper-split Q1
//
// What one request gives, over any interface: nothing to send, no end, no
// fatal error and no line, and the two steps both sessions build.
#include "helper-common/core/step.h"

#include <string>

#include "../../../../../../tests/support/check.h"

namespace {

using solibre::display::Step;

void TestAStepStartsEmpty() {
  const Step<int> step;
  CHECK(step.send.empty());
  CHECK(!step.end);
  CHECK(!step.fatal);
  CHECK(step.lines.empty());
}

void TestAnEndsStepEndsAndSendsNothing() {
  const auto step = Step<std::string>::Ends();
  CHECK(step.end);
  CHECK(!step.fatal);
  CHECK(step.send.empty());
  CHECK(step.lines.empty());
}

void TestASendsStepSendsItsOneMessageAndDoesNotEnd() {
  const auto step = Step<std::string>::Sends("one");
  CHECK(step.send.size() == 1);
  CHECK(step.send[0] == "one");
  CHECK(!step.end);
  CHECK(!step.fatal);
  CHECK(step.lines.empty());
}

}  // namespace

int main() {
  TestAStepStartsEmpty();
  TestAnEndsStepEndsAndSendsNothing();
  TestASendsStepSendsItsOneMessageAndDoesNotEnd();
  return check_status();
}
