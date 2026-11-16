#include "messages.h"

#include <cstdint>
#include <string>
#include <string_view>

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

std::string CannotStartWorkerMessage(std::string_view reason) {
  return std::string(kPrefix) + "cannot start a worker: " + std::string(reason);
}

std::string FatalMessage(std::string_view what, std::string_view reason) {
  return std::string(kPrefix) + std::string(what) + ": " + std::string(reason);
}

}  // namespace solibre::display
