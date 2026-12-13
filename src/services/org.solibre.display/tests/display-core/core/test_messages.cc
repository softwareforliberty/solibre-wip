// Covers: display-core R9, R10, R11, R14, R17, R20; scene-workers R59
// Covers: seat-helper-split R15, R16, R20, text-editor R14, system-settings R33
//
// The core's texts of the spec's Messages table, word for word.
#include "core/messages.h"

#include <cerrno>
#include <string_view>

#include "protocol/processes.h"

#include "../../../../../../tests/support/check.h"

namespace {

using solibre::display::CannotReachHelperMessage;
using solibre::display::EscapedText;
using solibre::display::KeepsFailingMessage;
using solibre::display::NoAppOpensMessage;
using solibre::display::WorkerEndedMessage;
using EndedHow = solibre::display::protocol::processes::EndedHow;
using solibre::display::AppNotRespondingMessage;
using solibre::display::AppRespondingMessage;
using solibre::display::CannotKeepVariantMessage;
using solibre::display::CannotSetModeMessage;
using solibre::display::CannotStartDesktopMessage;
using solibre::display::CannotStartFoundAppMessage;
using solibre::display::CannotStartTestClientMessage;
using solibre::display::CannotStartWorkerMessage;
using solibre::display::DesktopKeepsFailingMessage;
using solibre::display::FatalMessage;
using solibre::display::FileProblemMessage;
using solibre::display::FileReadMessage;
using solibre::display::FontMessage;
using solibre::display::HelperProblemMessage;
using solibre::display::KeymapFallbackMessage;
using solibre::display::LostHelperMessage;
using solibre::display::NoScreenMessage;
using solibre::display::UnknownStartupAppMessage;
using solibre::display::WorkerMissedDeadlinesMessage;
using solibre::display::WorkerNotRespondingMessage;
using solibre::display::WorkerProblemMessage;

void TestTheMessagesWithNoReason() {
  CHECK(LostHelperMessage("device") == "display-core: lost the device helper");
  CHECK(LostHelperMessage("process") ==
        "display-core: lost the process helper");
  CHECK(NoScreenMessage() == "display-core: no screen found");
  CHECK(KeymapFallbackMessage() ==
        "display-core: cannot compile the keymap; using the default");
}

void TestTheMessagesThatGiveAReason() {
  CHECK(CannotReachHelperMessage("device", "No such file or directory") ==
        "display-core: cannot reach the device helper: No such file or "
        "directory");
  CHECK(CannotReachHelperMessage("process", "Connection refused") ==
        "display-core: cannot reach the process helper: Connection "
        "refused");
  CHECK(HelperProblemMessage("device", "no reply within 250 ms") ==
        "display-core: device helper: no reply within 250 ms");
  CHECK(HelperProblemMessage("process", "unexpected message") ==
        "display-core: process helper: unexpected message");
  CHECK(CannotSetModeMessage("Invalid argument") ==
        "display-core: cannot set the mode: Invalid argument");
  CHECK(FatalMessage("epoll_wait", "Bad file descriptor") ==
        "display-core: epoll_wait: Bad file descriptor");
}

void TestHowAWorkerEnded() {
  CHECK(WorkerEndedMessage(321, EndedHow::kExited, 3) ==
        "display-core: worker 321 ended: exited 3");
  CHECK(WorkerEndedMessage(321, EndedHow::kKilled, 11) ==
        "display-core: worker 321 ended: killed by signal 11");
  CHECK(WorkerEndedMessage(321, EndedHow::kGone, 0) ==
        "display-core: worker 321 ended: gone");
}

// Covers: system-settings R33
void TestTheVariantMessage() {
  CHECK(CannotKeepVariantMessage("not-permitted") ==
        "display-core: cannot keep the variant: not-permitted");
}

void TestTheWorkerMessages() {
  CHECK(WorkerProblemMessage(321, "no common version") ==
        "display-core: worker 321: no common version");
  CHECK(WorkerNotRespondingMessage(321) ==
        "display-core: worker 321 is not responding");
  // Covers: toolkit-demo R48: the app's own mark has lines of its own.
  CHECK(AppNotRespondingMessage(321) ==
        "display-core: app of worker 321 is not responding");
  CHECK(AppRespondingMessage(321) ==
        "display-core: app of worker 321 is responding");
  CHECK(WorkerMissedDeadlinesMessage(321) ==
        "display-core: worker 321 missed its frame deadlines; restarting it");
  CHECK(KeepsFailingMessage(654) ==
        "display-core: worker for app 654 keeps failing");
  CHECK(CannotStartWorkerMessage("Cannot allocate memory") ==
        "display-core: cannot start a worker: Cannot allocate memory");
  CHECK(CannotStartTestClientMessage("Solibre",
                                     "Resource temporarily unavailable") ==
        "display-core: cannot start the test client \"Solibre\": Resource "
        "temporarily unavailable");
}

// Covers: desktop Startup file
void TestAnAppNamedByTheStartupFileThatIsNotFoundIsNamedWithTheFile() {
  CHECK(UnknownStartupAppMessage("/x/startup.kdl", "org.a.one") ==
        "display-core: /x/startup.kdl: unknown app org.a.one");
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

// Covers: desktop R13, R33
void TestTheDesktopAndFoundAppMessages() {
  CHECK(CannotStartFoundAppMessage("org.a.one", "Too many open files") ==
        "display-core: cannot start org.a.one: Too many open files");
  CHECK(CannotStartDesktopMessage("No such file or directory") ==
        "display-core: cannot start the desktop: No such file or directory");
  CHECK(DesktopKeepsFailingMessage() ==
        "display-core: the desktop keeps failing");
}

// Covers: text-editor R14
void TestNoAppOpensQuotesThePathWithItsControlBytesEscaped() {
  CHECK(NoAppOpensMessage("/home/a.txt") ==
        "display-core: no app opens /home/a.txt");
  CHECK(NoAppOpensMessage("/a\nb\x1b[2Jc\x7f") ==
        "display-core: no app opens /a\\x0ab\\x1b[2Jc\\x7f");
  // A C1 control, U+0085, is two bytes; other text is left as it is.
  CHECK(NoAppOpensMessage("/\xc2\x85x/\xc3\xa9") ==
        "display-core: no app opens /\\xc2\\x85x/\xc3\xa9");
}

// Covers: text-editor R14
void TestAC1ControlIsEscapedWhereverItIsAndFromEndToEndOfItsRange() {
  // At the start of the text, and at both ends of U+0080 to U+009F.
  CHECK(EscapedText("\xc2\x80") == "\\xc2\\x80");
  CHECK(EscapedText("\xc2\x9f") == "\\xc2\\x9f");
  // The ends of the range are the only bytes just outside it.
  CHECK(EscapedText("\xc2\xa0") == "\xc2\xa0");
  CHECK(EscapedText("\xc2\x7f") == "\xc2\\x7f");
}

// Covers: text-editor R14
void TestALoneC1LeadAtTheEndOfTheTextIsLeftAsItIs() {
  const std::string_view whole = "\xc2\x85";
  CHECK(EscapedText(whole.substr(0, 1)) == "\xc2");
}

// Covers: text-editor R14
void TestASpaceIsNotEscaped() {
  CHECK(EscapedText(" ") == " ");
  CHECK(EscapedText("\x1f ") == "\\x1f ");
}

}  // namespace

int main() {
  TestAC1ControlIsEscapedWhereverItIsAndFromEndToEndOfItsRange();
  TestALoneC1LeadAtTheEndOfTheTextIsLeftAsItIs();
  TestASpaceIsNotEscaped();
  TestNoAppOpensQuotesThePathWithItsControlBytesEscaped();
  TestTheMessagesWithNoReason();
  TestTheMessagesThatGiveAReason();
  TestHowAWorkerEnded();
  TestTheWorkerMessages();
  TestTheVariantMessage();
  TestAnAppNamedByTheStartupFileThatIsNotFoundIsNamedWithTheFile();
  TestAFileThatCannotBeReadIsTooLargeOrHasItsReason();
  TestTheFileAndFontMessages();
  TestTheDesktopAndFoundAppMessages();
  return check_status();
}
