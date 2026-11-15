#include "messages.h"

#include <string>
#include <string_view>

namespace solibre::display {

namespace {

constexpr std::string_view kProgram = "seat-helper: ";

std::string Line(std::string_view first, std::string_view path,
                 std::string_view rest) {
  std::string line(kProgram);
  line += first;
  line += path;
  line += rest;
  return line;
}

}  // namespace

std::string NotAFolderMessage(std::string_view path) {
  return Line("", path, " is not a folder");
}

std::string IsAFolderMessage(std::string_view path) {
  return Line("", path, " is a folder");
}

std::string CannotCreateMessage(std::string_view path,
                                std::string_view reason) {
  return Line("cannot create ", path, ": ").append(reason);
}

std::string CannotTakeBackMessage(std::string_view path,
                                  std::string_view reason) {
  return Line("cannot take back ", path, ": ").append(reason);
}

std::string ProcessesRemainMessage() {
  return Line("display processes remain after 5 seconds", "", "");
}

std::string FailureMessage(std::string_view what, std::string_view reason) {
  return Line("", what, ": ").append(reason);
}

}  // namespace solibre::display
