#include "sys/console.h"

#include <unistd.h>

#include <string>
#include <string_view>
#include <system_error>

namespace solibre::display {

namespace {

constexpr int kStandardError = 2;

}  // namespace

void PrintLine(std::string_view line) {
  std::string text(line);
  text.push_back('\n');
  // A line that can't be written has nowhere else to go.
  static_cast<void>(::write(kStandardError, text.c_str(), text.size()));
}

std::string FailureText(std::string_view what, int error) {
  std::string text(what);
  text += ": ";
  text += std::generic_category().message(error);
  return text;
}

}  // namespace solibre::display
