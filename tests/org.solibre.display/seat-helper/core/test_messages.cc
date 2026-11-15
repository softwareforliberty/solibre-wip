// Covers: display-core R2, R7; scene-workers R13
//
// The helper's folder messages, its take-back line and its line for display
// processes that remain, word for word.
#include "core/messages.h"

#include "../../../support/check.h"

namespace {

using solibre::display::CannotCreateMessage;
using solibre::display::CannotTakeBackMessage;
using solibre::display::FailureMessage;
using solibre::display::IsAFolderMessage;
using solibre::display::NotAFolderMessage;
using solibre::display::ProcessesRemainMessage;

void TestTheFolderMessages() {
  CHECK(NotAFolderMessage("run/org.solibre.display") ==
        "seat-helper: run/org.solibre.display is not a folder");
  CHECK(IsAFolderMessage("run/org.solibre.display/seat/socket") ==
        "seat-helper: run/org.solibre.display/seat/socket is a folder");
}

void TestTheCreateMessageGivesTheReason() {
  CHECK(CannotCreateMessage("run/x", "Permission denied") ==
        "seat-helper: cannot create run/x: Permission denied");
}

void TestTheTakeBackMessageGivesTheReason() {
  CHECK(CannotTakeBackMessage("dev/dri/card0", "Operation not permitted") ==
        "seat-helper: cannot take back dev/dri/card0: Operation not permitted");
}

void TestTheFailureMessageGivesWhatFailedAndWhy() {
  CHECK(FailureMessage("listen", "Address already in use") ==
        "seat-helper: listen: Address already in use");
  CHECK(FailureMessage("PR_CAPBSET_DROP", "Operation not permitted") ==
        "seat-helper: PR_CAPBSET_DROP: Operation not permitted");
}

void TestTheProcessesRemainMessageIsFixed() {
  CHECK(ProcessesRemainMessage() ==
        "seat-helper: display processes remain after 5 seconds");
}

}  // namespace

int main() {
  TestTheFolderMessages();
  TestTheCreateMessageGivesTheReason();
  TestTheTakeBackMessageGivesTheReason();
  TestTheFailureMessageGivesWhatFailedAndWhy();
  TestTheProcessesRemainMessageIsFixed();
  return check_status();
}
