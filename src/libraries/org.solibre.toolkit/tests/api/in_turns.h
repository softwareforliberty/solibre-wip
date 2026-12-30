// Runs functions in turns of the event loop, one to a turn, for the tests of
// what the app does across turns (toolkit-parts R44).
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_API_IN_TURNS_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_API_IN_TURNS_H_

#include <cstddef>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"

namespace solibre::toolkit::testing {

/// Runs each function in a turn of its own, in order: the first in the turn of
/// the handshake, the next in the turn after it. `later[i]` is what the
/// worker sends in the turn that runs the function `i + 1`, handled before it.
/// The run ends when the script does, with the status 1.
template <typename AnyHarness>
void InTurns(AnyHarness &harness, std::vector<std::function<void()>> turns,
             std::vector<Batch> later = {}) {
  const std::size_t count = turns.size();
  const auto shared =
      std::make_shared<std::vector<std::function<void()>>>(std::move(turns));
  const auto step = std::make_shared<std::function<void(std::size_t)>>();
  AnyHarness *where = &harness;
  *step = [where, shared, step](std::size_t at) {
    if (at >= shared->size()) {
      return;
    }
    (*shared)[at]();
    where->App().Post([step, at] { (*step)(at + 1); });
  };
  harness.App().Post([step] { (*step)(0); });
  while (later.size() < count) {
    later.emplace_back(Messages());
  }
  solibre::testing::Expect(harness.Run(later) == 1);
  // Breaks the cycle the turns hold through `step`.
  *step = nullptr;
}

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_API_IN_TURNS_H_
