#include "messages.h"

#include <cerrno>
#include <cstdint>
#include <string>
#include <string_view>

#include "protocol/seat.h"

namespace solibre::display {
namespace {

constexpr std::string_view kPrefix = "display-core: ";

}  // namespace

std::string CannotReachHelperMessage(std::string_view reason) {
  return std::string(kPrefix) +
         "cannot reach the seat helper: " + std::string(reason);
}

std::string LostHelperMessage() {
  return std::string(kPrefix) + "lost the seat helper";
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

std::string WorkerMissedDeadlinesMessage(std::int32_t pid) {
  return std::string(kPrefix) + "worker " + std::to_string(pid) +
         " missed its frame deadlines; restarting it";
}

std::string WorkerEndedMessage(std::int32_t pid, protocol::seat::EndedHow how,
                               std::int32_t value) {
  const std::string what = how == protocol::seat::EndedHow::kExited
                               ? "exited " + std::to_string(value)
                               : "killed by signal " + std::to_string(value);
  return std::string(kPrefix) + "worker " + std::to_string(pid) +
         " ended: " + what;
}

std::string KeepsFailingMessage(std::int32_t peer_pid) {
  return std::string(kPrefix) + "worker for app " + std::to_string(peer_pid) +
         " keeps failing";
}

std::string CannotStartWorkerMessage(std::string_view reason) {
  return std::string(kPrefix) + "cannot start a worker: " + std::string(reason);
}

std::string CannotStartTestClientMessage(std::string_view title,
                                         std::string_view reason) {
  return std::string(kPrefix) + "cannot start the test client \"" +
         std::string(title) + "\": " + std::string(reason);
}

std::string FatalMessage(std::string_view what, std::string_view reason) {
  return std::string(kPrefix) + std::string(what) + ": " + std::string(reason);
}

}  // namespace solibre::display
