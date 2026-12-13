// Covers: seat-helper-split R2, R3, R35
//
// The device helper's lines, word for word, under its prefix.
#include "core/messages.h"

#include "../../../../../../tests/support/check.h"

namespace {

using solibre::display::CannotTakeBackMessage;
using solibre::display::kLines;
using solibre::display::MadeAfterStartMessage;
using solibre::display::NotAFolderMessage;

void TestTheProgramIsTheDeviceHelper() {
  CHECK(kLines.program == "device-helper");
}

void TestNotAFolderNamesThePath() {
  CHECK(NotAFolderMessage("run/org.solibre.display") ==
        "device-helper: run/org.solibre.display is not a folder");
}

void TestTheTakeBackMessageGivesTheReason() {
  CHECK(CannotTakeBackMessage("dev/dri/card0", "Operation not permitted") ==
        "device-helper: cannot take back dev/dri/card0: Operation not "
        "permitted");
}

void TestTheMadeAfterStartMessageNamesTheFolder() {
  CHECK(MadeAfterStartMessage("/virtual/devices/input") ==
        "device-helper: /virtual/devices/input was made after its start");
}

}  // namespace

int main() {
  TestTheProgramIsTheDeviceHelper();
  TestNotAFolderNamesThePath();
  TestTheTakeBackMessageGivesTheReason();
  TestTheMadeAfterStartMessageNamesTheFolder();
  return check_status();
}
