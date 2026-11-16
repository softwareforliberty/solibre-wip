// Covers: scene-workers R49
//
// The test client's console: a line on standard error and the text of a
// failure.
#include "sys/console.h"

#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <string>

#include "../../../support/check.h"
#include "../../expect.h"

namespace {

using solibre::display::FailureText;
using solibre::display::PrintLine;
using solibre::display::testing::Expect;

void TestAFailureNamesWhatFailedAndWhy() {
  Expect(FailureText("connect", ENOENT) ==
         "connect: No such file or directory");
}

void TestALineGoesToStandardErrorWithANewline() {
  std::array<int, 2> pipe{};
  Expect(::pipe(pipe.data()) == 0);
  const int saved = ::dup(2);
  Expect(::dup2(pipe.at(1), 2) == 2);
  PrintLine("test-client: hello");
  Expect(::dup2(saved, 2) == 2);
  constexpr std::size_t kLine = 64;
  std::array<char, kLine> text{};
  const ssize_t got = ::read(pipe.at(0), text.data(), text.size());
  Expect(got > 0);
  Expect(std::string(text.data(), static_cast<std::size_t>(got)) ==
         "test-client: hello\n");
  ::close(pipe.at(0));
  ::close(pipe.at(1));
  ::close(saved);
}

}  // namespace

int main() {
  TestAFailureNamesWhatFailedAndWhy();
  TestALineGoesToStandardErrorWithANewline();
  return check_status();
}
