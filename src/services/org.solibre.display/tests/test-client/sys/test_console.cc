// Covers: scene-workers R49
//
// The test client's console: a line on standard error and the text of a
// failure.
#include "sys/console.h"

#include <cerrno>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../standard_error.h"

namespace {

using solibre::display::FailureText;
using solibre::display::PrintLine;
using solibre::display::testing::WrittenToStandardError;
using solibre::testing::Expect;

void TestAFailureNamesWhatFailedAndWhy() {
  Expect(FailureText("connect", ENOENT) ==
         "connect: No such file or directory");
}

void TestALineGoesToStandardErrorWithANewline() {
  Expect(WrittenToStandardError([] { PrintLine("test-client: hello"); }) ==
         "test-client: hello\n");
}

}  // namespace

int main() {
  TestAFailureNamesWhatFailedAndWhy();
  TestALineGoesToStandardErrorWithANewline();
  return check_status();
}
