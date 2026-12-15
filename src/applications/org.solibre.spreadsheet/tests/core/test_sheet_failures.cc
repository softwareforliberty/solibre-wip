// Covers: spreadsheet R49, R11
//
// A sheet that can't hold a change: with every allocation failing in turn, a
// commit changes nothing, the graph is as it was, and nothing leaks.
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/sheet.h"
#include "core/sheet_memory.h"
#include "core/value.h"
#include "memory_fixtures.h"
#include "sheet_fixtures.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

using solibre::spreadsheet::FallibleText;
using solibre::spreadsheet::HeapMemory;
using solibre::spreadsheet::InputRecord;
using solibre::spreadsheet::Sheet;
using solibre::spreadsheet::Value;
using solibre::spreadsheet::testing::At;
using solibre::spreadsheet::testing::FailingMemory;
using solibre::spreadsheet::testing::Typed;
using solibre::testing::Expect;

const char *const kCells[] = {"A1", "A2", "A3", "B1", "B2",
                              "C1", "C2", "D1", "E1"};

// A graph worth failing in: a chain, a fan, a range, a branch and a text.
const std::pair<const char *, const char *> kInputs[] = {
    {"A1", "1"},
    {"A2", "=A1+1"},
    {"A3", "=A2*2"},
    {"B1", "=SUM(A1:A3)"},
    {"B2", "=\"text\""},
    {"C1", "=B1+A3"},
    {"C2", "=IF(A1,B2,C1)"},
    {"D1", "label"}};

// The inputs and values of the cells above, as text.
std::string Snapshot(const Sheet &sheet) {
  std::string all;
  for (const char *address : kCells) {
    const Value value = sheet.ValueAt(At(address));
    all += std::string(address) + "=" + std::string(sheet.Input(At(address))) +
           "->" + std::to_string(static_cast<int>(value.kind)) + ":" +
           std::to_string(value.number) + ":" + std::string(value.text) + ":" +
           std::to_string(static_cast<int>(value.error)) + ";";
  }
  return all + std::to_string(sheet.NonEmpty());
}

void Fill(Sheet &sheet) {
  for (const auto &[address, input] : kInputs) {
    Expect(sheet.Commit(At(address), input).has_value());
  }
}

std::vector<std::string> Sorted(const std::vector<std::string> &names) {
  std::vector<std::string> sorted = names;
  std::ranges::sort(sorted);
  return sorted;
}

struct Attempt {
  const char *address;
  const char *input;
};

// After the failed commit, a change to a precedent must reach every reader
// as it does in a sheet that never failed.
void ExpectTheGraphIsAsItWas(Sheet &victim) {
  Typed reference;
  Fill(reference.sheet());
  for (const Attempt &next :
       {Attempt{"A1", "7"}, Attempt{"A3", "5"}, Attempt{"A2", "=A1*3"},
        Attempt{"B2", "5"}, Attempt{"A1", ""}}) {
    const auto got = victim.Commit(At(next.address), next.input);
    const auto want = reference.sheet().Commit(At(next.address), next.input);
    Expect(got.has_value() && want.has_value());
    Expect(Sorted(Typed::Names(got->evaluated)) ==
           Sorted(Typed::Names(want->evaluated)));
    Expect(Snapshot(victim) == Snapshot(reference.sheet()));
  }
}

void TestACommitThatCannotBeHeldChangesNothingAtAnyAllocation() {
  const Attempt attempts[] = {
      {"A1", "10"},          {"A1", "=C1"},    {"A1", ""},
      {"B2", "=B2+1"},       {"D1", "=A1+B1"}, {"A2", "a long text"},
      {"E1", "=SUM(A1:D3)"}, {"A3", "=1/0"},   {"C1", "=SUM(A1:A3)+B1"}};
  for (const Attempt &attempt : attempts) {
    FailingMemory counter;
    long allocations = 0;
    {
      Sheet sheet = *Sheet::Create(counter);
      Fill(sheet);
      counter.FailFrom(-1);
      Expect(sheet.Commit(At(attempt.address), attempt.input).has_value());
      allocations = counter.count();
    }
    Expect(counter.live() == 0, attempt.input);
    Expect(allocations > 0, attempt.input);
    for (long at = 0; at < allocations; ++at) {
      FailingMemory memory;
      {
        Sheet victim = *Sheet::Create(memory);
        Fill(victim);
        const std::string before = Snapshot(victim);
        memory.FailFrom(at);
        const auto changed = victim.Commit(At(attempt.address), attempt.input);
        memory.FailFrom(-1);
        Expect(!changed.has_value(), attempt.input);
        Expect(Snapshot(victim) == before, attempt.input);
        ExpectTheGraphIsAsItWas(victim);
      }
      Expect(memory.live() == 0, attempt.input);
    }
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

std::vector<InputRecord> Records(solibre::spreadsheet::SheetMemory &memory) {
  std::vector<InputRecord> records;
  for (const auto &[address, input] : kInputs) {
    FallibleText text(memory);
    Expect(text.Assign(input));
    records.push_back({At(address), std::move(text)});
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
