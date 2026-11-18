// Covers: display-core R9, R10, R11, R14, R17, R20; scene-workers R59
//
// The core's texts of the spec's Messages table, word for word.
#include "core/messages.h"

#include <cerrno>

#include "protocol/seat.h"

#include "../../../support/check.h"

namespace {

using solibre::display::CannotReachHelperMessage;
using solibre::display::KeepsFailingMessage;
using solibre::display::WorkerEndedMessage;
using EndedHow = solibre::display::protocol::seat::EndedHow;
using solibre::display::CannotSetModeMessage;
using solibre::display::CannotStartTestClientMessage;
using solibre::display::CannotStartWorkerMessage;
using solibre::display::FatalMessage;
using solibre::display::FileProblemMessage;
using solibre::display::FileReadMessage;
using solibre::display::FontMessage;
using solibre::display::KeymapFallbackMessage;
using solibre::display::LostHelperMessage;
using solibre::display::NoScreenMessage;
using solibre::display::WorkerMissedDeadlinesMessage;
using solibre::display::WorkerNotRespondingMessage;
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
  CHECK(WorkerNotRespondingMessage(321) ==
        "display-core: worker 321 is not responding");
  CHECK(WorkerMissedDeadlinesMessage(321) ==
        "display-core: worker 321 missed its frame deadlines; restarting it");
  CHECK(WorkerEndedMessage(321, EndedHow::kExited, 3) ==
        "display-core: worker 321 ended: exited 3");
  CHECK(WorkerEndedMessage(321, EndedHow::kKilled, 11) ==
        "display-core: worker 321 ended: killed by signal 11");
  CHECK(KeepsFailingMessage(654) ==
        "display-core: worker for app 654 keeps failing");
  CHECK(CannotStartWorkerMessage("Cannot allocate memory") ==
        "display-core: cannot start a worker: Cannot allocate memory");
  CHECK(CannotStartTestClientMessage("Solibre",
                                     "Resource temporarily unavailable") ==
        "display-core: cannot start the test client \"Solibre\": Resource "
        "temporarily unavailable");
}

void TestAFileThatCannotBeReadIsTooLargeOrHasItsReason() {
  CHECK(FileReadMessage("/x/solibre.kdl", EFBIG, "File too large") ==
        "display-core: /x/solibre.kdl: too large");
  CHECK(FileReadMessage("/x/solibre.kdl", EACCES, "Permission denied") ==
        "display-core: /x/solibre.kdl: Permission denied");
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
  TestAFileThatCannotBeReadIsTooLargeOrHasItsReason();
  TestTheFileAndFontMessages();
  return check_status();
}
