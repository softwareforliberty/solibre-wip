// Covers: scene-workers R21
//
// The worker's process facts: its id, a line on its standard error and the
// text of a failure.
#include "sys/process.h"

#include <sys/types.h>
#include <unistd.h>

#include <cerrno>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../standard_error.h"

namespace {

using solibre::display::FailureText;
using solibre::display::PrintLine;
using solibre::display::ProcessId;
using solibre::display::testing::WrittenToStandardError;
using solibre::testing::Expect;

void TestTheProcessIdIsTheCallers() { Expect(ProcessId() == ::getpid()); }

void TestAFailureNamesWhatFailedAndWhy() {
  Expect(FailureText("bind", ENOENT) == "bind: No such file or directory");
}

void TestALineGoesToStandardErrorWithANewline() {
  Expect(WrittenToStandardError([] { PrintLine("display-worker: hello"); }) ==
         "display-worker: hello\n");
}

}  // namespace

int main() {
  TestTheProcessIdIsTheCallers();
  TestAFailureNamesWhatFailedAndWhy();
  TestALineGoesToStandardErrorWithANewline();
  return check_status();
}
