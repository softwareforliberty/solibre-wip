#include "sys/process.h"

#include <sys/types.h>
#include <unistd.h>

#include <string>
#include <string_view>
#include <system_error>
#include <tuple>

namespace solibre::display {

namespace {

constexpr int kStandardError = 2;

}  // namespace

pid_t ProcessId() { return ::getpid(); }

void PrintLine(std::string_view line) {
  const std::string text = std::string(line) + '\n';
  // A line that can't be written has nowhere else to go.
  std::ignore = ::write(kStandardError, text.data(), text.size());
}

std::string FailureText(std::string_view what, int error) {
  return std::string(what) + ": " + std::generic_category().message(error);
}

}  // namespace solibre::display
