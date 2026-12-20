#include "messages.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "protocol/processes.h"

namespace solibre::display {
namespace {

constexpr std::string_view kPrefix = "display-core: ";

constexpr unsigned char kFirstPrintable = 0x20;
constexpr unsigned char kDelete = 0x7f;
constexpr unsigned kHexBase = 16;
constexpr unsigned char kC1Lead = 0xc2;
constexpr unsigned char kC1First = 0x80;
constexpr unsigned char kC1Last = 0x9f;

// `\x` and the two lowercase hex digits of a byte.
std::string HexEscape(unsigned char byte) {
  constexpr std::string_view kDigits = "0123456789abcdef";
  return {'\\', 'x', kDigits[byte / kHexBase], kDigits[byte % kHexBase]};
}

// Whether the two bytes at `at` are a UTF-8 C1 control, U+0080 to U+009F,
// which a terminal takes for a command as it does a byte below 0x20.
bool IsC1(std::string_view text, std::size_t at) {
  return at + 1 < text.size() &&
         static_cast<unsigned char>(text[at]) == kC1Lead &&
         static_cast<unsigned char>(text[at + 1]) >= kC1First &&
         static_cast<unsigned char>(text[at + 1]) <= kC1Last;
}

// How a process ended, in the words of R47 and R20.
std::string EndedText(protocol::processes::EndedHow how, std::int32_t value) {
  switch (how) {
    case protocol::processes::EndedHow::kGone:
      return "gone";
    case protocol::processes::EndedHow::kExited:
      return "exited " + std::to_string(value);
    case protocol::processes::EndedHow::kKilled:
      break;
  }
  return "killed by signal " + std::to_string(value);
}

}  // namespace

// Each byte below 0x20, and 0x7f, and each C1 control, as `\x` and two
// lowercase hex digits for each of its bytes, as gui-toolchain escapes what a
// terminal could take for commands.
std::string EscapedText(std::string_view text) {
  std::string escaped;
  for (std::size_t at = 0; at < text.size(); ++at) {
    const auto byte = static_cast<unsigned char>(text[at]);
    if (IsC1(text, at)) {
      escaped += HexEscape(byte);
      escaped += HexEscape(static_cast<unsigned char>(text[++at]));
    } else if (byte < kFirstPrintable || byte == kDelete) {
      escaped += HexEscape(byte);
    } else {
      escaped += text[at];
    }
  }
  return escaped;
}

std::string NoAppOpensMessage(std::string_view path) {
  return std::string(kPrefix) + "no app opens " + EscapedText(path);
}

std::string CannotReachHelperMessage(std::string_view helper,
                                     std::string_view reason) {
  return std::string(kPrefix) + "cannot reach the " + std::string(helper) +
         " helper: " + std::string(reason);
}

std::string LostHelperMessage(std::string_view helper) {
  return std::string(kPrefix) + "lost the " + std::string(helper) + " helper";
}

std::string HelperProblemMessage(std::string_view helper,
                                 std::string_view problem) {
  return std::string(kPrefix) + std::string(helper) +
         " helper: " + std::string(problem);
}

std::string NoScreenMessage() {
  return std::string(kPrefix) + "no screen found";
}

std::string CannotSetModeMessage(std::string_view reason) {
  return std::string(kPrefix) + "cannot set the mode: " + std::string(reason);
}

std::string FileProblemMessage(std::string_view file,
                               std::string_view problem) {
  return std::string(kPrefix) + std::string(file) + ": " + std::string(problem);
}

std::string FileReadMessage(std::string_view file, int error,
                            std::string_view reason) {
  return FileProblemMessage(file, error == EFBIG ? "too large" : reason);
}

std::string FontMessage(std::string_view token, std::string_view path,
                        std::string_view reason) {
  return std::string(kPrefix) + "font " + std::string(token) + ": " +
         std::string(path) + ": " + std::string(reason);
}

std::string KeymapFallbackMessage() {
  return std::string(kPrefix) + "cannot compile the keymap; using the default";
}

std::string WorkerProblemMessage(std::int32_t pid, std::string_view problem) {
  return std::string(kPrefix) + "worker " + std::to_string(pid) + ": " +
         std::string(problem);
}

std::string WorkerNotRespondingMessage(std::int32_t pid) {
  return std::string(kPrefix) + "worker " + std::to_string(pid) +
         " is not responding";
}

std::string AppNotRespondingMessage(std::int32_t pid) {
  return std::string(kPrefix) + "app of worker " + std::to_string(pid) +
         " is not responding";
}

std::string AppRespondingMessage(std::int32_t pid) {
  return std::string(kPrefix) + "app of worker " + std::to_string(pid) +
         " is responding";
}

std::string WorkerMissedDeadlinesMessage(std::int32_t pid) {
  return std::string(kPrefix) + "worker " + std::to_string(pid) +
         " missed its frame deadlines; restarting it";
}

std::string WorkerEndedMessage(std::int32_t pid,
                               protocol::processes::EndedHow how,
                               std::int32_t value) {
  return std::string(kPrefix) + "worker " + std::to_string(pid) +
         " ended: " + EndedText(how, value);
}

std::string KeepsFailingMessage(std::int32_t peer_pid) {
  return std::string(kPrefix) + "worker for app " + std::to_string(peer_pid) +
         " keeps failing";
}

std::string CannotKeepVariantLead() {
  return std::string(kPrefix) + "cannot keep the variant: ";
}

std::string CannotKeepVariantMessage(std::string_view message) {
  return CannotKeepVariantLead() + std::string(message);
}

std::string CannotStartWorkerMessage(std::string_view reason) {
  return std::string(kPrefix) + "cannot start a worker: " + std::string(reason);
}

std::string CannotStartTestClientMessage(std::string_view title,
                                         std::string_view reason) {
  return std::string(kPrefix) + "cannot start the test client \"" +
         std::string(title) + "\": " + std::string(reason);
}

std::string UnknownStartupAppMessage(std::string_view file,
                                     std::string_view id) {
  return std::string(kPrefix) + std::string(file) + ": unknown app " +
         std::string(id);
}

std::string CannotStartFoundAppMessage(std::string_view id,
                                       std::string_view reason) {
  return std::string(kPrefix) + "cannot start " + std::string(id) + ": " +
         std::string(reason);
}

std::string CannotStartDesktopMessage(std::string_view reason) {
  return std::string(kPrefix) +
         "cannot start the desktop: " + std::string(reason);
}

std::string DesktopKeepsFailingMessage() {
  return std::string(kPrefix) + "the desktop keeps failing";
}

std::string FatalMessage(std::string_view what, std::string_view reason) {
  return std::string(kPrefix) + std::string(what) + ": " + std::string(reason);
}

}  // namespace solibre::display
