// Shared by the core tests that change a sheet in every way and look at what
// is left: a graph worth changing, the changes to make, and a snapshot.
#ifndef SOLIBRE_SPREADSHEET_TESTS_CORE_GRAPH_FIXTURES_H_
#define SOLIBRE_SPREADSHEET_TESTS_CORE_GRAPH_FIXTURES_H_

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/sheet.h"
#include "core/value.h"
#include "sheet_fixtures.h"

// Test fixtures: plain helpers, named as the standard ones are.
// NOLINTBEGIN(cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,readability-identifier-naming,bugprone-unchecked-optional-access,google-runtime-int)
namespace solibre::spreadsheet::testing {

inline const char *const kGraphCells[] = {"A1", "A2", "A3", "B1", "B2",
                                          "C1", "C2", "D1", "E1"};

/// A graph worth failing in: a chain, a fan, a range, a branch and a text.
inline const std::pair<const char *, const char *> kGraphInputs[] = {
    {"A1", "1"},
    {"A2", "=A1+1"},
    {"A3", "=A2*2"},
    {"B1", "=SUM(A1:A3)"},
    {"B2", "=\"text\""},
    {"C1", "=B1+A3"},
    {"C2", "=IF(A1,B2,C1)"},
    {"D1", "label"}};

/// A change to a cell's input.
struct Attempt {
  const char *address;
  const char *input;
};

/// What the changes do to the graph: an input, a formula, an empty input, a
/// cycle, a range, a text and an error.
inline const Attempt kAttempts[] = {
    {.address = "A1", .input = "10"},
    {.address = "A1", .input = "=C1"},
    {.address = "A1", .input = ""},
    {.address = "B2", .input = "=B2+1"},
    {.address = "D1", .input = "=A1+B1"},
    {.address = "A2", .input = "a long text"},
    {.address = "E1", .input = "=SUM(A1:D3)"},
    {.address = "A3", .input = "=1/0"},
    {.address = "C1", .input = "=SUM(A1:A3)+B1"}};

/// The inputs and values of the graph's cells, and the sheet's counts, as
/// text.
inline std::string Snapshot(const Sheet &sheet) {
  std::string all;
  for (const char *address : kGraphCells) {
    const Value value = sheet.ValueAt(At(address));
    all += std::string(address) + "=" + std::string(sheet.Input(At(address))) +
           "->" + std::to_string(static_cast<int>(value.kind)) + ":" +
           std::to_string(value.number) + ":" + std::string(value.text) + ":" +
           std::to_string(static_cast<int>(value.error)) + ";";
  }
  return all + std::to_string(sheet.NonEmpty()) + "/" +
         std::to_string(sheet.RangeCells());
}

/// Commits the graph's inputs to `sheet`.
inline void Fill(Sheet &sheet) {
  for (const auto &[address, input] : kGraphInputs) {
    solibre::testing::Expect(sheet.Commit(At(address), input).has_value());
  }
}

inline std::vector<std::string> Sorted(const std::vector<std::string> &names) {
  std::vector<std::string> sorted = names;
  std::ranges::sort(sorted);
  return sorted;
}

/// A change to a precedent must reach every reader in `victim` as it does in
/// `reference`, a sheet that was only ever committed to.
inline void ExpectTheGraphIsAsItWas(Sheet &victim, Sheet &reference) {
  for (const Attempt &next : {Attempt{.address = "A1", .input = "7"},
                              Attempt{.address = "A3", .input = "5"},
                              Attempt{.address = "A2", .input = "=A1*3"},
                              Attempt{.address = "B2", .input = "5"},
                              Attempt{.address = "A1", .input = ""}}) {
    const auto got = victim.Commit(At(next.address), next.input);
    const auto want = reference.Commit(At(next.address), next.input);
    solibre::testing::Expect(got.has_value() && want.has_value());
    solibre::testing::Expect(Sorted(Typed::Names(got->evaluated)) ==
                             Sorted(Typed::Names(want->evaluated)));
    solibre::testing::Expect(Snapshot(victim) == Snapshot(reference));
  }
}

/// Makes `attempt` through `change(sheet, attempt)`, which says whether the
/// change was made, once with every allocation held, then once for each
/// allocation that failing: the change is refused, the sheet and its graph
/// are as they were, and nothing leaks.
template <typename Change>
void ExpectAFailedChangeChangesNothing(const Attempt &attempt, Change change) {
  using solibre::testing::Expect;
  solibre::testing::FailingMemory counter;
  long allocations = 0;
  {
    Sheet sheet = *Sheet::Create(counter);
    Fill(sheet);
    counter.FailFrom(-1);
    Expect(change(sheet, attempt), attempt.input);
    allocations = counter.count();
  }
  Expect(counter.live() == 0, attempt.input);
  Expect(allocations > 0, attempt.input);
  for (long at = 0; at < allocations; ++at) {
    solibre::testing::FailingMemory memory;
    {
      Sheet victim = *Sheet::Create(memory);
      Fill(victim);
      Typed reference;
      Fill(reference.sheet());
      const std::string before = Snapshot(victim);
      memory.FailFrom(at);
      const bool made = change(victim, attempt);
      memory.FailFrom(-1);
      Expect(!made, attempt.input);
      Expect(Snapshot(victim) == before, attempt.input);
      ExpectTheGraphIsAsItWas(victim, reference.sheet());
    }
    Expect(memory.live() == 0, attempt.input);
  }
}

}  // namespace solibre::spreadsheet::testing
// NOLINTEND(cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,readability-identifier-naming,bugprone-unchecked-optional-access,google-runtime-int)

#endif  // SOLIBRE_SPREADSHEET_TESTS_CORE_GRAPH_FIXTURES_H_
