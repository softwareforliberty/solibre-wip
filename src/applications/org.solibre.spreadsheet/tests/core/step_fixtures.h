// Shared by Spreadsheet's core tests: the steps a session keeps, held as the
// document's stack holds them, for a test to swap by hand.
#ifndef SOLIBRE_SPREADSHEET_TESTS_CORE_STEP_FIXTURES_H_
#define SOLIBRE_SPREADSHEET_TESTS_CORE_STEP_FIXTURES_H_

#include <cstddef>
#include <utility>
#include <vector>

#include <solibre/memory/memory.h>

#include "core/address.h"
#include "core/sheet.h"
#include "core/sheet_session.h"

// Test fixtures: plain data the tests read.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,readability-container-data-pointer)
namespace solibre::spreadsheet::testing {

// Keeps each step's change as the document's stack does, for a test to swap.
class FakeSteps final : public StepSink {
 public:
  struct Step {
    memory::FallibleArray<PreparedChange> change;
    Address cell;
    StepKind kind;
  };

  explicit FakeSteps(memory::MemoryPort &memory) : memory_(&memory) {}

  // jscpd:ignore-start (the fake keeps a step as the document does)
  PreparedChange *Keep(PreparedChange &change, StepKind kind,
                       Address cell) override {
    memory::FallibleArray<PreparedChange> held;
    if (!held.Build(*memory_, 1,
                    [&change](std::size_t) { return std::move(change); })) {
      return nullptr;
    }
    PreparedChange *const kept = &held[0];
    steps.push_back({.change = std::move(held), .cell = cell, .kind = kind});
    return kept;
  }
  // jscpd:ignore-end

  std::vector<Step> steps;

 private:
  memory::MemoryPort *memory_;
};

}  // namespace solibre::spreadsheet::testing
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,readability-container-data-pointer)

#endif  // SOLIBRE_SPREADSHEET_TESTS_CORE_STEP_FIXTURES_H_
