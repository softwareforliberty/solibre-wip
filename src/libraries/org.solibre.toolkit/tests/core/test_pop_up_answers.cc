// Covers: toolkit-parts R25, R27
//
// What waits for a pop-up's answer: each answered once, by its id, and the
// longest-waiting let go past the most kept.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include "core/pop_up_answers.h"

#include <cstdint>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
// jscpd:ignore-end

// The numbers are ids and items.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
using solibre::testing::Expect;
using solibre::toolkit::detail::PopUpAnswers;
// jscpd:ignore-end

void TestAnAnswerGoesToItsPopUpOnce() {
  PopUpAnswers waiting;
  std::vector<std::uint32_t> heard;
  waiting.Wait(7, [&heard](std::uint32_t item) { heard.push_back(item); });
  waiting.Wait(8,
               [&heard](std::uint32_t item) { heard.push_back(item + 100); });

  Expect(waiting.Answer(7, 3));
  Expect(!waiting.Answer(7, 4));
  Expect(!waiting.Answer(9, 1));
  Expect(waiting.Answer(8, 0));

  Expect(heard == (std::vector<std::uint32_t>{3, 100}));
}

void TestAnAnswerMayOpenAnotherPopUpWithTheSameId() {
  PopUpAnswers waiting;
  int heard = 0;
  waiting.Wait(7, [&](std::uint32_t) {
    ++heard;
    waiting.Wait(7, [&heard](std::uint32_t) { heard += 10; });
  });

  Expect(waiting.Answer(7, 1));
  Expect(waiting.Answer(7, 1));

  Expect(heard == 11);
}

void TestThePopUpWaitingLongestIsLetGoPastTheMost() {
  PopUpAnswers waiting;
  for (std::uint32_t id = 1; id <= PopUpAnswers::kMostWaiting + 1; ++id) {
    waiting.Wait(id, [](std::uint32_t) {});
  }

  Expect(!waiting.Answer(1, 1));
  Expect(waiting.Answer(2, 1));
  Expect(waiting.Answer(PopUpAnswers::kMostWaiting + 1, 1));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnAnswerGoesToItsPopUpOnce();
  TestAnAnswerMayOpenAnotherPopUpWithTheSameId();
  TestThePopUpWaitingLongestIsLetGoPastTheMost();
  return check_status();
}
