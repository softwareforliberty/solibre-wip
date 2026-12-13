// Covers: seat-helper-split R16
//
// The first problem of a read is the one a client keeps (`Note`): a later one
// never replaces it, so the line that `display.cc` prints names the cause.
#include "sys/pending_change.h"

#include <string>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::display::Note;
using solibre::testing::Expect;

void TestAnEmptyProblemTakesTheText() {
  std::string problem;
  Note(problem, "no reply within 250 ms");
  Expect(problem == "no reply within 250 ms");
}

void TestAProblemThatIsSetKeepsItsOwnText() {
  std::string problem = "the first";
  Note(problem, "the second");
  Expect(problem == "the first");
}

}  // namespace

int main() {
  TestAnEmptyProblemTakesTheText();
  TestAProblemThatIsSetKeepsItsOwnText();
  return check_status();
}
