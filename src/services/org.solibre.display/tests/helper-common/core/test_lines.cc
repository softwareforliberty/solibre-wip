// Covers: seat-helper-split R2, R8
//
// The lines both helpers print, word for word, under each helper's own
// prefix, which is set in one place.
#include "helper-common/core/lines.h"

#include "../../../../../../tests/support/check.h"

namespace {

using solibre::display::HelperLines;

constexpr HelperLines kDevice{"device-helper"};
constexpr HelperLines kProcess{"process-helper"};

void TestPrefixedGivesTheProgramThenTheText() {
  CHECK(kDevice.Prefixed("x was made after its start") ==
        "device-helper: x was made after its start");
  CHECK(kProcess.Prefixed("run/seat is not ready") ==
        "process-helper: run/seat is not ready");
}

void TestFailureNamesWhatFailedAndWhy() {
  CHECK(kDevice.Failure("listen", "Address already in use") ==
        "device-helper: listen: Address already in use");
  CHECK(kProcess.Failure("PR_CAPBSET_DROP", "Operation not permitted") ==
        "process-helper: PR_CAPBSET_DROP: Operation not permitted");
}

void TestIsAFolderNamesThePath() {
  CHECK(kDevice.IsAFolder("run/org.solibre.display/seat/devices") ==
        "device-helper: run/org.solibre.display/seat/devices is a folder");
  CHECK(kProcess.IsAFolder("run/org.solibre.display/seat/processes") ==
        "process-helper: run/org.solibre.display/seat/processes is a folder");
}

void TestCannotCreateNamesThePathAndTheReason() {
  CHECK(kDevice.CannotCreate("run/x", "Permission denied") ==
        "device-helper: cannot create run/x: Permission denied");
  CHECK(kProcess.CannotCreate("run/y", "No such file or directory") ==
        "process-helper: cannot create run/y: No such file or directory");
}

void TestAnEmptyProgramGivesNoPrefixText() {
  CHECK(HelperLines{""}.Prefixed("a") == ": a");
}

}  // namespace

int main() {
  TestPrefixedGivesTheProgramThenTheText();
  TestFailureNamesWhatFailedAndWhy();
  TestIsAFolderNamesThePath();
  TestCannotCreateNamesThePathAndTheReason();
  TestAnEmptyProgramGivesNoPrefixText();
  return check_status();
}
