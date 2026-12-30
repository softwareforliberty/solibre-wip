// Covers: spreadsheet R49, R11
//
// A sheet that can't hold a change: with every allocation failing in turn, a
// commit changes nothing, the graph is as it was, and nothing leaks.
#include <string>
#include <utility>
#include <vector>

#include <solibre/memory/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/sheet.h"
#include "graph_fixtures.h"
#include "sheet_fixtures.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

// jscpd:ignore-start (the usings of a test program)
using solibre::memory::FallibleText;
using solibre::memory::HeapMemory;
using solibre::spreadsheet::InputRecord;
using solibre::spreadsheet::Sheet;
using solibre::spreadsheet::testing::At;
using solibre::spreadsheet::testing::Attempt;
using solibre::spreadsheet::testing::ExpectAFailedChangeChangesNothing;
using solibre::spreadsheet::testing::Fill;
using solibre::spreadsheet::testing::kAttempts;
using solibre::spreadsheet::testing::kGraphInputs;
using solibre::spreadsheet::testing::Snapshot;
using solibre::spreadsheet::testing::Typed;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;
// jscpd:ignore-end

void TestACommitThatCannotBeHeldChangesNothingAtAnyAllocation() {
  for (const Attempt &attempt : kAttempts) {
    ExpectAFailedChangeChangesNothing(
        attempt, [](Sheet &sheet, const Attempt &made) {
          return sheet.Commit(At(made.address), made.input).has_value();
        });
  }
}

void TestAnUnchangedCommitThatCannotListItsCellFails() {
  FailingMemory memory;
  Sheet sheet = *Sheet::Create(memory);
  memory.FailFrom(0);
  // An unchanged commit lists its cell, and fails when it can't.
  const auto same = sheet.Commit(At("A1"), "");
  Expect(!same.has_value());
}

std::vector<InputRecord> Records(solibre::memory::MemoryPort &memory) {
  std::vector<InputRecord> records;
  for (const auto &[address, input] : kGraphInputs) {
    FallibleText text(memory);
    Expect(text.Assign(input));
    records.push_back({.address = At(address), .text = std::move(text)});
  }
  return records;
}

void TestOpeningThatCannotBeHeldFailsAtAnyAllocationAndLeaksNothing() {
  Typed reference;
  Fill(reference.sheet());
  FailingMemory counter;
  {
    std::vector<InputRecord> records = Records(HeapMemory());
    Sheet sheet = *Sheet::Create(counter);
    counter.FailFrom(-1);
    Expect(sheet.LoadAll(records).has_value());
    Expect(Snapshot(sheet) == Snapshot(reference.sheet()));
  }
  Expect(counter.live() == 0);
  const long allocations = counter.count();
  Expect(allocations > 0);
  for (long at = 0; at < allocations; ++at) {
    FailingMemory memory;
    {
      std::vector<InputRecord> records = Records(HeapMemory());
      Sheet sheet = *Sheet::Create(memory);
      memory.FailFrom(at);
      const auto loaded = sheet.LoadAll(records);
      Expect(!loaded.has_value());
      memory.FailFrom(-1);
    }
    Expect(memory.live() == 0);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestACommitThatCannotBeHeldChangesNothingAtAnyAllocation();
  TestAnUnchangedCommitThatCannotListItsCellFails();
  TestOpeningThatCannotBeHeldFailsAtAnyAllocationAndLeaksNothing();
  return check_status();
}
