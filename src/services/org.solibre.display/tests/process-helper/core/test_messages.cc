// Covers: seat-helper-split R8, R13
//
// The process helper's lines, word for word, under its prefix.
#include "core/messages.h"

#include "../../../../../../tests/support/check.h"

namespace {

using solibre::display::kLines;
using solibre::display::NotReadyMessage;
using solibre::display::ProcessesRemainMessage;

void TestTheProgramIsTheProcessHelper() {
  CHECK(kLines.program == "process-helper");
}

void TestNotReadyNamesThePathOfSeat() {
  CHECK(NotReadyMessage("run/org.solibre.display/seat") ==
        "process-helper: run/org.solibre.display/seat is not ready");
}

void TestTheRemainMessageNamesTheFiveSeconds() {
  CHECK(ProcessesRemainMessage() ==
        "process-helper: display processes remain after 5 seconds");
}

}  // namespace

int main() {
  TestTheProgramIsTheProcessHelper();
  TestNotReadyNamesThePathOfSeat();
  TestTheRemainMessageNamesTheFiveSeconds();
  return check_status();
}
