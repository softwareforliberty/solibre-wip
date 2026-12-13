// Covers: display-core R9, R11
//
// The core's messages: one line on standard error, which is the kernel log.
#include "sys/output.h"

#include <fcntl.h>
#include <unistd.h>

#include <array>
#include <cstddef>
#include <string>

#include "../../../../../../tests/support/check.h"
#include "kit/unique_fd.h"

namespace {

constexpr std::size_t kBufferSize = 256;

using solibre::display::PrintError;
using solibre::kit::UniqueFd;

// What PrintError writes to standard error while `print` runs.
template <typename Print>
std::string Captured(Print print) {
  std::array<int, 2> ends{};
  CHECK(::pipe2(ends.data(), O_CLOEXEC) == 0);
  const UniqueFd read_end(ends[0]);
  const UniqueFd write_end(ends[1]);
  const UniqueFd saved(::dup(STDERR_FILENO));
  CHECK(::dup2(write_end.Get(), STDERR_FILENO) >= 0);
  print();
  CHECK(::dup2(saved.Get(), STDERR_FILENO) >= 0);
  std::array<char, kBufferSize> buffer{};
  const auto got = ::read(read_end.Get(), buffer.data(), buffer.size());
  return got > 0 ? std::string(buffer.data(), static_cast<std::size_t>(got))
                 : std::string();
}

void TestALineGoesToStandardErrorWithANewline() {
  CHECK(Captured([] { PrintError("display-core: lost the device helper"); }) ==
        "display-core: lost the device helper\n");
}

void TestAnEmptyLineIsJustTheNewline() {
  CHECK(Captured([] { PrintError(""); }) == "\n");
}

}  // namespace

int main() {
  TestALineGoesToStandardErrorWithANewline();
  TestAnEmptyLineIsJustTheNewline();
  return check_status();
}
