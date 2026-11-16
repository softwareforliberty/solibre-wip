// Covers: scene-workers R21
//
// The worker's process facts: its id, a line on its standard error and the
// text of a failure.
#include "sys/process.h"

#include <sys/types.h>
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
using solibre::display::ProcessId;
using solibre::display::testing::Expect;

void TestTheProcessIdIsTheCallers() { Expect(ProcessId() == ::getpid()); }

void TestAFailureNamesWhatFailedAndWhy() {
  Expect(FailureText("bind", ENOENT) == "bind: No such file or directory");
}

void TestALineGoesToStandardErrorWithANewline() {
  std::array<int, 2> pipe{};
  Expect(::pipe(pipe.data()) == 0);
  const int saved = ::dup(2);
  Expect(::dup2(pipe.at(1), 2) == 2);
  PrintLine("display-worker: hello");
  Expect(::dup2(saved, 2) == 2);
  constexpr std::size_t kLine = 64;
  std::array<char, kLine> text{};
  const ssize_t got = ::read(pipe.at(0), text.data(), text.size());
  Expect(got > 0);
  Expect(std::string(text.data(), static_cast<std::size_t>(got)) ==
         "display-worker: hello\n");
  ::close(pipe.at(0));
  ::close(pipe.at(1));
  ::close(saved);
}

}  // namespace

int main() {
  TestTheProcessIdIsTheCallers();
  TestAFailureNamesWhatFailedAndWhy();
  TestALineGoesToStandardErrorWithANewline();
  return check_status();
}
