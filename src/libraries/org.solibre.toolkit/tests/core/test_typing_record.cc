// Covers: file-tracking R40, R47
//
// The record of a Typing step: what it holds of an edit, how typed keys
// join it by their times, and a memory that gives out.
#include "core/typing_record.h"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"

// The values are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::toolkit::detail::kRunMostBytes;
using solibre::toolkit::detail::MergeResult;
using solibre::toolkit::detail::TextChange;
using solibre::toolkit::detail::TypingRecord;

/// Typing `typed` where the caret is at `at`.
TextChange Typed(std::size_t at, std::string_view typed) {
  return {.start = at,
          .removed = {},
          .inserted = typed,
          .caret_before = at,
          .anchor_before = at,
          .caret_after = at + typed.size(),
          .anchor_after = at + typed.size()};
}

void TestARecordHoldsTheChangeItWasMadeOf() {
  FailingMemory memory;
  const TextChange change{.start = 2,
                          .removed = "cd",
                          .inserted = "xyz",
                          .caret_before = 4,
                          .anchor_before = 2,
                          .caret_after = 5,
                          .anchor_after = 5};
  const auto record = TypingRecord::Make(memory, change, 100);
  Expect(record != nullptr);
  if (record == nullptr) {
    return;
  }
  const TextChange held = record->Change();
  Expect(held.start == 2 && held.removed == "cd" && held.inserted == "xyz");
  Expect(held.caret_before == 4 && held.anchor_before == 2);
  Expect(held.caret_after == 5 && held.anchor_after == 5);
}

void TestARecordTheMemoryCannotHoldIsNone() {
  FailingMemory memory(0);
  Expect(TypingRecord::Make(memory, Typed(0, "a"), 0) == nullptr);
  Expect(memory.live() == 0);
}

void TestARecordFreesWhatItTook() {
  FailingMemory memory;
  { const auto record = TypingRecord::Make(memory, Typed(0, "abc"), 0); }
  Expect(memory.live() == 0);
}

void TestTypingAtTheCaretWithinASecondJoinsTheRun() {
  FailingMemory memory;
  const auto record = TypingRecord::Make(memory, Typed(0, "a"), 100);
  Expect(record->Merge(Typed(1, "b"), 900) == MergeResult::kMerged);
  const TextChange held = record->Change();
  Expect(held.start == 0 && held.removed.empty() && held.inserted == "ab");
  Expect(held.caret_before == 0 && held.caret_after == 2);
  Expect(held.anchor_before == 0 && held.anchor_after == 2);
}

void TestTheSecondIsCountedFromTheLastKeyNotTheFirst() {
  FailingMemory memory;
  const auto record = TypingRecord::Make(memory, Typed(0, "a"), 0);
  Expect(record->Merge(Typed(1, "b"), 900) == MergeResult::kMerged);
  Expect(record->Merge(Typed(2, "c"), 1800) == MergeResult::kMerged);
  Expect(record->Change().inserted == "abc");
}

void TestTypingMoreThanASecondLaterIsASeparateStep() {
  FailingMemory memory;
  const auto record = TypingRecord::Make(memory, Typed(0, "a"), 100);
  Expect(record->Merge(Typed(1, "b"), 1101) == MergeResult::kSeparate);
  Expect(record->Change().inserted == "a");
}

// Covers: file-tracking R40, R47: a run holds at most `kRunMostBytes` of typed
// text; the key past it is a step of its own, so one step never outgrows the
// stack's byte limit.
void TestARunEndsWhereItWouldPassItsMostBytes() {
  FailingMemory memory;
  const std::string most(kRunMostBytes - 1, 'a');
  const auto record = TypingRecord::Make(memory, Typed(0, most), 0);
  Expect(record->Merge(Typed(most.size(), "b"), 10) == MergeResult::kMerged);
  Expect(record->Merge(Typed(most.size() + 1, "c"), 20) ==
         MergeResult::kSeparate);
  Expect(record->Change().inserted.size() == kRunMostBytes);
}

void TestTypingAwayFromTheCaretIsASeparateStep() {
  FailingMemory memory;
  const auto record = TypingRecord::Make(memory, Typed(0, "a"), 0);
  Expect(record->Merge(Typed(5, "b"), 10) == MergeResult::kSeparate);
  Expect(record->Change().inserted == "a");
}

void TestADeletionAndNonPrintableTextAreSeparateSteps() {
  FailingMemory memory;
  const auto record = TypingRecord::Make(memory, Typed(0, "a"), 0);
  TextChange deletion = Typed(1, "");
  deletion.removed = "a";
  deletion.start = 0;
  Expect(record->Merge(deletion, 10) == MergeResult::kSeparate);
  Expect(record->Merge(Typed(1, "\n"), 10) == MergeResult::kSeparate);
  Expect(record->Change().inserted == "a");
}

void TestARecordThatReplacedASelectionKeepsWhatItRemovedWhenTypingJoins() {
  FailingMemory memory;
  const TextChange replacing{.start = 2,
                             .removed = "cd",
                             .inserted = "x",
                             .caret_before = 4,
                             .anchor_before = 2,
                             .caret_after = 3,
                             .anchor_after = 3};
  const auto record = TypingRecord::Make(memory, replacing, 0);
  Expect(record->Merge(Typed(3, "y"), 10) == MergeResult::kMerged);
  const TextChange held = record->Change();
  Expect(held.start == 2 && held.removed == "cd" && held.inserted == "xy");
  Expect(held.caret_before == 4 && held.caret_after == 4);
}

void TestAJoinTheMemoryCannotHoldLeavesTheRecordAsItWas() {
  FailingMemory memory;
  const auto record = TypingRecord::Make(memory, Typed(0, "a"), 0);
  memory.FailFrom(0);
  Expect(record->Merge(Typed(1, "b"), 10) == MergeResult::kNoMemory);
  memory.FailFrom(-1);
  const TextChange held = record->Change();
  Expect(held.inserted == "a" && held.caret_after == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestARecordHoldsTheChangeItWasMadeOf();
  TestARecordTheMemoryCannotHoldIsNone();
  TestARecordFreesWhatItTook();
  TestTypingAtTheCaretWithinASecondJoinsTheRun();
  TestTheSecondIsCountedFromTheLastKeyNotTheFirst();
  TestTypingMoreThanASecondLaterIsASeparateStep();
  TestARunEndsWhereItWouldPassItsMostBytes();
  TestTypingAwayFromTheCaretIsASeparateStep();
  TestADeletionAndNonPrintableTextAreSeparateSteps();
  TestARecordThatReplacedASelectionKeepsWhatItRemovedWhenTypingJoins();
  TestAJoinTheMemoryCannotHoldLeavesTheRecordAsItWas();
  return check_status();
}
