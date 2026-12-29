// Covers: toolkit-parts R37, R58, spreadsheet R49, app-framework R31
//
// The memory library's containers over the memory port: each reports a failed
// allocation and changes nothing when it does, and the port gives an
// optional that is never null.
#include <solibre/memory/memory.h>

#include <unistd.h>

#include <csignal>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

#include "../../../../tests/support/check.h"
#include "../../../../tests/support/cxx/child_process.h"
#include "../../../../tests/support/cxx/expect.h"
#include "../../../../tests/support/cxx/failing_memory.h"

// The sizes are the tests' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

using solibre::memory::FallibleArray;
using solibre::memory::FallibleText;
using solibre::memory::FallibleVector;
using solibre::memory::HeapMemory;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::testing::WaitForChild;

void TestAVectorGrowsAndKeepsItsValues() {
  FailingMemory memory;
  FallibleVector<int> values(memory);
  for (int i = 0; i < 100; ++i) {
    Expect(values.PushBack(i));
  }
  Expect(values.size() == 100);
  Expect(values[0] == 0 && values[99] == 99);
}

// A caller that reserves one more than it holds, as a grid copy does for each
// cell, costs the allocations of a doubling, not one for each value.
void TestReservingOneMoreEachTimeGrowsByDoubling() {
  FailingMemory memory;
  FallibleVector<int> values(memory);
  for (int i = 0; i < 1000; ++i) {
    Expect(values.Reserve(values.size() + 1));
    Expect(values.PushBack(i));
  }
  Expect(values.size() == 1000 && values[999] == 999);
  Expect(memory.count() <= 16);
}

// The heap, refusing a block over a size that the test sets.
class LimitedMemory final : public solibre::memory::MemoryPort {
 public:
  std::optional<void *> Allocate(std::size_t bytes) override {
    if (bytes > most) {
      return std::nullopt;
    }
    return HeapMemory().Allocate(bytes);
  }
  void Free(void *memory, std::size_t bytes) override {
    HeapMemory().Free(memory, bytes);
  }
  std::size_t most = SIZE_MAX;
};

// A reserve for a little more than it holds is given when only the doubling
// of the room is more than the memory has (spreadsheet R49).
void TestAReserveThatDoublingCannotFillIsGivenExactly() {
  LimitedMemory memory;
  FallibleVector<int> values(memory);
  Expect(values.Reserve(100));
  memory.most = 150 * sizeof(int);

  Expect(values.Reserve(101));
  Expect(!values.Reserve(151));
}

// The growth a reserve will take counts the doubling, none within the room
// (file-tracking R40).
void TestGrowthBytesCountsTheDoubledRoom() {
  FallibleVector<int> values(HeapMemory());
  Expect(values.GrowthBytes(0) == 0);
  Expect(values.GrowthBytes(3) == 3 * sizeof(int));
  Expect(values.Reserve(10));
  Expect(values.GrowthBytes(10) == 0);
  Expect(values.GrowthBytes(11) == 10 * sizeof(int));
  Expect(values.GrowthBytes(25) == 15 * sizeof(int));
  Expect(values.GrowthBytes(static_cast<std::size_t>(-1)) ==
         static_cast<std::size_t>(-1));
  FallibleText text(HeapMemory());
  Expect(text.Append("abcd"));
  Expect(text.GrowthBytes(0) == 0);
  Expect(text.GrowthBytes(1) == 4);
}

// A push to a full vector is given the one more value when only the doubling
// is more than the memory has (spreadsheet R49).
void TestAPushThatDoublingCannotFillIsGivenOneMore() {
  LimitedMemory memory;
  FallibleVector<int> values(memory);
  Expect(values.Reserve(100));
  for (int i = 0; i < 100; ++i) {
    Expect(values.PushBack(i));
  }
  memory.most = 150 * sizeof(int);

  Expect(values.PushBack(100));
  Expect(values.size() == 101 && values[100] == 100);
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

void TestPoppingAnEmptyVectorDoesNothing() {
  FailingMemory memory;
  FallibleVector<int> values(memory);
  values.PopBack();
  Expect(values.empty());
  Expect(values.PushBack(7));
  values.PopBack();
  values.PopBack();
  Expect(values.empty());
  Expect(values.PushBack(8));
  Expect(values.size() == 1 && values[0] == 8);
}

// An index past the size stops the program in the debug and sanitizer builds
// the tests run in; checked in a child, which the assertion ends.
int IndexPastTheEnd() {
  FailingMemory memory;
  FallibleVector<int> values(memory);
  if (!values.PushBack(1)) {
    return 1;
  }
  return values[1] == 0 ? 2 : 3;
}

void TestAnIndexPastTheEndStopsTheProgram() {
  const ::pid_t child = ::fork();
  if (child == 0) {
    // The child's output is the assertion's, not the test's.
    ::close(STDERR_FILENO);
    ::_exit(IndexPastTheEnd());
  }
  Expect(WaitForChild(child, 100, 20) == -SIGABRT);
}

// A value that is not trivially copyable, counting the ones alive.
class Counted {
 public:
  explicit Counted(int id) : id_(id) { ++alive_; }
  // The analyzer loses sight of the slots `PushReserved` filled.
  // NOLINTNEXTLINE(clang-analyzer-core.uninitialized.Assign)
  Counted(Counted &&other) noexcept : id_(other.id_) { ++alive_; }
  Counted(const Counted &) = delete;
  Counted &operator=(const Counted &) = delete;
  Counted &operator=(Counted &&) = delete;
  ~Counted() { --alive_; }
  [[nodiscard]] int id() const { return id_; }
  static inline int alive_ = 0;

 private:
  int id_;
};

void TestAVectorOfValuesThatMoveKeepsThemWhileItGrowsAndDestroysEach() {
  FailingMemory memory;
  {
    FallibleVector<Counted> values(memory);
    for (int i = 0; i < 20; ++i) {
      Expect(values.PushBack(Counted(i)));
    }
    Expect(values.size() == 20 && Counted::alive_ == 20);
    Expect(values[0].id() == 0 && values[19].id() == 19);
    values.PopBack();
    values.Truncate(10);
    Expect(values.size() == 10 && Counted::alive_ == 10);
    memory.FailFrom(0);
    Expect(!values.Reserve(1000));
    Expect(values.size() == 10 && values[9].id() == 9);
  }
  Expect(Counted::alive_ == 0 && memory.live() == 0);
}

void TestAVectorInsertsAndErasesInPlaceInRoomItReserved() {
  FailingMemory memory;
  FallibleVector<Counted> values(memory);
  Expect(values.Reserve(6));
  for (const int id : {1, 3, 5}) {
    values.PushReserved(Counted(id));
  }
  values.InsertReserved(1, Counted(2));
  values.InsertReserved(3, Counted(4));
  values.InsertReserved(0, Counted(0));
  Expect(values.size() == 6);
  for (int i = 0; i < 6; ++i) {
    Expect(values[i].id() == i);
  }
  values.EraseIf([](const Counted &value) { return value.id() % 2 == 1; });
  Expect(values.size() == 3 && Counted::alive_ == 3);
  Expect(values[0].id() == 0 && values[1].id() == 2 && values[2].id() == 4);
  memory.FailFrom(0);
  Expect(values.size() == 3 && memory.count() == 0);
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

void TestTheHeapGivesAnOptionalThatIsNeverNull() {
  const auto block = HeapMemory().Allocate(16);
  Expect(block.has_value() && *block != nullptr);
  if (block.has_value()) {
    HeapMemory().Free(*block, 16);
  }
  Expect(!HeapMemory().Allocate(0).has_value());
}

// What a failing allocation leaves behind, for every allocation in turn of a
// run that grows a vector, a text and an array: the run either finished or
// the containers are as they were, and nothing leaked.
bool Runs(FailingMemory &memory) {
  FallibleVector<int> values(memory);
  FallibleText text(memory);
  FallibleArray<int> array;
  for (int i = 0; i < 20; ++i) {
    if (!values.PushBack(i)) {
      return false;
    }
  }
  return text.Assign("some text") && text.Append(" and more") &&
         array.Build(memory, 4,
                     [](std::size_t i) { return static_cast<int>(i); });
}

void TestEveryAllocationFailingInTurnLeaksNothing() {
  FailingMemory memory;
  Expect(Runs(memory));
  const long total = memory.count();
  Expect(total > 3 && memory.live() == 0);
  for (long at = 0; at < total; ++at) {
    memory.FailFrom(at);
    Expect(!Runs(memory));
    Expect(memory.live() == 0);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestAVectorGrowsAndKeepsItsValues();
  TestReservingOneMoreEachTimeGrowsByDoubling();
  TestAVectorThatCannotGrowChangesNothing();
  TestAVectorEraseMovesTheLastIntoThePlace();
  TestAVectorFreesWhatItTook();
  TestPoppingAnEmptyVectorDoesNothing();
  TestAVectorOfValuesThatMoveKeepsThemWhileItGrowsAndDestroysEach();
  TestAReserveThatDoublingCannotFillIsGivenExactly();
  TestGrowthBytesCountsTheDoubledRoom();
  TestAPushThatDoublingCannotFillIsGivenOneMore();
  TestAVectorInsertsAndErasesInPlaceInRoomItReserved();
  TestAnIndexPastTheEndStopsTheProgram();
  TestATextKeepsItsOldBytesWhenACopyFails();
  TestAnArrayBuildsEachValueOrNothing();
  TestTheHeapGivesAnOptionalThatIsNeverNull();
  TestEveryAllocationFailingInTurnLeaksNothing();
  return check_status();
}
