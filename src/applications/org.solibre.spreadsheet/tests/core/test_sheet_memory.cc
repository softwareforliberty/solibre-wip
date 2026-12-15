// Covers: spreadsheet R49
//
// The sheet's own containers over the memory port: each reports a failed
// allocation and changes nothing when it does.
#include "core/sheet_memory.h"

#include <cstddef>
#include <memory>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "memory_fixtures.h"

// The sizes are the tests' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

using solibre::spreadsheet::FallibleArray;
using solibre::spreadsheet::FallibleText;
using solibre::spreadsheet::FallibleVector;
using solibre::spreadsheet::testing::FailingMemory;
using solibre::testing::Expect;

void TestAVectorGrowsAndKeepsItsValues() {
  FailingMemory memory;
  FallibleVector<int> values(memory);
  for (int i = 0; i < 100; ++i) {
    Expect(values.PushBack(i));
  }
  Expect(values.size() == 100);
  Expect(values[0] == 0 && values[99] == 99);
}

void TestAVectorThatCannotGrowChangesNothing() {
  FailingMemory memory;
  FallibleVector<int> values(memory);
  Expect(values.PushBack(1));
  memory.FailFrom(0);
  Expect(!values.Reserve(1000));
  Expect(values.size() == 1 && values[0] == 1);
  const int more[] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
  Expect(!values.Append(more));
  Expect(values.size() == 1);
}

void TestAVectorEraseMovesTheLastIntoThePlace() {
  FailingMemory memory;
  FallibleVector<int> values(memory);
  for (const int v : {1, 2, 3}) {
    Expect(values.PushBack(v));
  }
  Expect(values.EraseOne(1));
  Expect(values.size() == 2 && values[0] == 3 && values[1] == 2);
  Expect(!values.EraseOne(9));
}

void TestAVectorFreesWhatItTook() {
  FailingMemory memory;
  {
    FallibleVector<long> values(memory);
    Expect(values.Reserve(50));
    Expect(memory.live() > 0);
  }
  Expect(memory.live() == 0);
}

void TestATextKeepsItsOldBytesWhenACopyFails() {
  FailingMemory memory;
  FallibleText text(memory);
  Expect(text.Assign("hello"));
  memory.FailFrom(0);
  Expect(!text.Assign("something longer"));
  Expect(text.view() == "hello");
  Expect(text.Assign(""));
  Expect(text.view().empty());
}

void TestAnArrayBuildsEachValueOrNothing() {
  FailingMemory memory;
  FallibleArray<int> array;
  Expect(array.Build(memory, 5,
                     [](std::size_t i) { return static_cast<int>(i); }));
  Expect(array.size() == 5 && array[4] == 4);
  Expect(array.data() == std::addressof(array[0]));
  memory.FailFrom(0);
  Expect(!array.Build(memory, 10, [](std::size_t) { return 0; }));
  Expect(array.size() == 5 && array[4] == 4);
}

void TestTheHeapGivesNothingForZeroBytes() {
  Expect(solibre::spreadsheet::HeapMemory().Allocate(0) == nullptr);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestAVectorGrowsAndKeepsItsValues();
  TestAVectorThatCannotGrowChangesNothing();
  TestAVectorEraseMovesTheLastIntoThePlace();
  TestAVectorFreesWhatItTook();
  TestATextKeepsItsOldBytesWhenACopyFails();
  TestAnArrayBuildsEachValueOrNothing();
  TestTheHeapGivesNothingForZeroBytes();
  return check_status();
}
