// Covers: display-core R9, R10, R11, R14, R17, R20
//
// The core's texts of the spec's Messages table, word for word.
#include "core/messages.h"

#include "../../../support/check.h"

namespace {

using solibre::display::CannotReachHelperMessage;
using solibre::display::CannotSetModeMessage;
using solibre::display::CannotStartWorkerMessage;
using solibre::display::FatalMessage;
using solibre::display::FileProblemMessage;
using solibre::display::FontMessage;
using solibre::display::KeymapFallbackMessage;
using solibre::display::LostHelperMessage;
using solibre::display::NoScreenMessage;
using solibre::display::WorkerProblemMessage;

void TestTheMessagesWithNoReason() {
  CHECK(LostHelperMessage() == "display-core: lost the seat helper");
  CHECK(NoScreenMessage() == "display-core: no screen found");
  CHECK(KeymapFallbackMessage() ==
        "display-core: cannot compile the keymap; using the default");
}

void TestTheMessagesThatGiveAReason() {
  CHECK(CannotReachHelperMessage("No such file or directory") ==
        "display-core: cannot reach the seat helper: No such file or "
        "directory");
  CHECK(CannotSetModeMessage("Invalid argument") ==
        "display-core: cannot set the mode: Invalid argument");
  CHECK(FatalMessage("epoll_wait", "Bad file descriptor") ==
        "display-core: epoll_wait: Bad file descriptor");
}

void TestTheWorkerMessages() {
  CHECK(WorkerProblemMessage(321, "no common version") ==
        "display-core: worker 321: no common version");
  CHECK(CannotStartWorkerMessage("Cannot allocate memory") ==
        "display-core: cannot start a worker: Cannot allocate memory");
}

void TestTheFileAndFontMessages() {
  CHECK(FileProblemMessage("/system/current/services/x/themes/solibre.kdl",
                           "node 3: malformed node") ==
        "display-core: /system/current/services/x/themes/solibre.kdl: node 3: "
        "malformed node");
  CHECK(FileProblemMessage("/library/settings/machine/x/display.kdl",
                           "invalid settings") ==
        "display-core: /library/settings/machine/x/display.kdl: invalid "
        "settings");
  CHECK(FontMessage("body", "/fonts/a.ttf", "cannot open resource") ==
        "display-core: font body: /fonts/a.ttf: cannot open resource");
}

}  // namespace

int main() {
  TestTheMessagesWithNoReason();
  TestTheMessagesThatGiveAReason();
  TestTheWorkerMessages();
  TestTheFileAndFontMessages();
  return check_status();
}
