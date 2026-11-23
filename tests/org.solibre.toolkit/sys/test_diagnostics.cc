// Covers: toolkit-demo R57
//
// A failure the toolkit cannot hand back is one line on standard error, which
// names the toolkit.
#include "sys/diagnostics.h"

#include <unistd.h>

#include <array>
#include <cstddef>
#include <string>

#include "../../support/check.h"
#include "../../support/cxx/expect.h"

namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::Report;

constexpr int kStandardError = 2;
// More than the line the test writes.
constexpr std::size_t kLineLimit = 256;

// What `Report` writes, read back through a pipe that stands in for standard
// error while it runs.
std::string Reported(const std::string &what) {
  std::array<int, 2> pipe{};
  Expect(::pipe(pipe.data()) == 0);
  const int saved = ::dup(kStandardError);
  Expect(::dup2(pipe.at(1), kStandardError) == kStandardError);
  Report(what);
  Expect(::dup2(saved, kStandardError) == kStandardError);
  ::close(saved);
  ::close(pipe.at(1));
  std::array<char, kLineLimit> buffer{};
  const auto got = ::read(pipe.at(0), buffer.data(), buffer.size());
  ::close(pipe.at(0));
  return {buffer.data(), static_cast<std::size_t>(got)};
}

void TestALineNamesTheToolkitAndEndsWithANewline() {
  Expect(Reported("cannot send: errno 32") ==
         "toolkit: cannot send: errno 32\n");
}

}  // namespace

int main() {
  TestALineNamesTheToolkitAndEndsWithANewline();
  return check_status();
}
