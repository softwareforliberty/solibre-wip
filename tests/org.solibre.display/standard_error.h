// What a function writes to the standard error, read back for a test.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_STANDARD_ERROR_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_STANDARD_ERROR_H_

#include <unistd.h>

#include <array>
#include <cstddef>
#include <string>

#include "../support/cxx/expect.h"

namespace solibre::display::testing {

/// The bytes `write` puts on file descriptor 2, up to 64 of them.
template <typename Write>
std::string WrittenToStandardError(Write write) {
  constexpr std::size_t kMost = 64;
  std::array<int, 2> pipe{};
  solibre::testing::Expect(::pipe(pipe.data()) == 0);
  const int saved = ::dup(2);
  solibre::testing::Expect(::dup2(pipe.at(1), 2) == 2);
  write();
  solibre::testing::Expect(::dup2(saved, 2) == 2);
  // With this end closed, a write that never came reads as end of file and
  // fails the case, where it would otherwise block for ever.
  ::close(pipe.at(1));
  std::array<char, kMost> text{};
  const ssize_t got = ::read(pipe.at(0), text.data(), text.size());
  solibre::testing::Expect(got > 0);
  ::close(pipe.at(0));
  ::close(saved);
  return {text.data(), static_cast<std::size_t>(got > 0 ? got : 0)};
}

}  // namespace solibre::display::testing

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_STANDARD_ERROR_H_
