// Covers: text-editor R10, R12, R39, Q3
//
// The toolkit's copy of a text area's text: each change applied to it and
// reversed, a change it cannot hold leaving the copy as it was, and the sets
// the app sends and the worker answers.
#include "core/area_copy.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <new>
#include <optional>
#include <string>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "core/area_text_body.h"
#include "core/typing_record.h"
#include "scene/text_rope.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/types.h"

// The offsets, serials and bytes below are test data.
// jscpd:ignore-start (each test names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace scene = solibre::display::scene;
using solibre::testing::Expect;
using solibre::toolkit::AreaRefusal;
using solibre::toolkit::Error;
// jscpd:ignore-end
using solibre::toolkit::detail::AreaCopy;
using solibre::toolkit::detail::AreaTextBody;
using solibre::toolkit::detail::TextChange;
using solibre::toolkit::testing::FakeTextMemory;

// An allocator that gives out the heap's memory until its failing call.
class FailingAllocator final : public scene::RopeAllocator {
 public:
  explicit FailingAllocator(std::size_t fail_at) : fail_at_(fail_at) {}

  void *Allocate(std::size_t bytes) override {
    if (calls_++ == fail_at_) {
      return nullptr;
    }
    return ::operator new(bytes);
  }
  void Deallocate(void *memory, std::size_t bytes) override {
    ::operator delete(memory, bytes);
  }

 private:
  std::size_t fail_at_;
  std::size_t calls_ = 0;
};

std::string TextOf(const AreaCopy &copy) {
  return copy.Body()->Copy(0, copy.Body()->Size()).value();
}

// Types `text` at the start of `copy`, as one change with the caret after it.
std::expected<void, scene::NoMemory> Type(AreaCopy &copy,
                                          std::string_view text) {
  return copy.ApplyChange(TextChange{.start = 0,
                                     .removed = {},
                                     .inserted = text,
                                     .caret_before = 0,
                                     .anchor_before = 0,
                                     .caret_after = text.size(),
                                     .anchor_after = text.size()},
                          false);
}

void TestACopyStartsEmptyAtSerialZero() {
  const AreaCopy copy;

  Expect(copy.Body()->Size() == 0);
  Expect(copy.Serial() == 0);
}

void TestAChangeCoveringTheWholeTextReplacesIt() {
  AreaCopy copy;
  Expect(Type(copy, "old text").has_value());

  Expect(copy.ApplyChange(TextChange{.start = 0,
                                     .removed = "old text",
                                     .inserted = "new",
                                     .caret_after = 3,
                                     .anchor_after = 3},
                          false)
             .has_value());

  Expect(TextOf(copy) == "new");
}

void TestEveryAllocationThatFailsLeavesTheCopyAsItWas() {
  std::size_t failures = 0;
  for (std::size_t fail_at = 0; fail_at < 64; ++fail_at) {
    FailingAllocator allocator(fail_at);
    AreaCopy copy(allocator);
    if (!Type(copy, "start")) {
      Expect(copy.Body()->Size() == 0);
      ++failures;
      continue;
    }
    const bool changed = copy.ApplyChange(TextChange{.start = 1,
                                                     .removed = "tar",
                                                     .inserted = "ELL",
                                                     .caret_after = 4,
                                                     .anchor_after = 4},
                                          false)
                             .has_value();
    if (!changed) {
      Expect(TextOf(copy) == "start");
      ++failures;
      continue;
    }
    Expect(TextOf(copy) == "sELLt");
  }

  Expect(failures > 0);
}

std::string Chars(const AreaTextBody &body) {
  return body.Copy(0, body.Size()).value();
}

void TestASetIsCheckedOnceSealedAndGivenTheTextItWillBecome() {
  AreaCopy copy;
  FakeTextMemory memory;

  const auto set = copy.Set("one\ntwo", memory);

  Expect(set.has_value());
  Expect(Chars(**set) == "one\ntwo");
  Expect(memory.sealed.size() == 1 && memory.sealed.at(0) == "one\ntwo");
  Expect(TextOf(copy).empty());
}

void TestASetThatIsNotTextIsRefusedAndKeptNowhere() {
  AreaCopy copy;
  FakeTextMemory memory;

  const auto bad_bytes = copy.Set("a\xffz", memory);
  const auto nul = copy.Set(std::string_view("a\0b", 3), memory);

  Expect(!bad_bytes.has_value() && bad_bytes.error() == Error::kTextInvalid);
  Expect(!nul.has_value() && nul.error() == Error::kTextInvalid);
  Expect(memory.sealed.empty());
  Expect(!copy.HasUnsent());
}

void TestASetThatCannotBeSealedOrHeldIsNoMemoryAndKeptNowhere() {
  AreaCopy copy;
  FakeTextMemory memory;
  memory.fail_seal = true;

  const auto unsealed = copy.Set("text", memory);

  Expect(!unsealed.has_value() && unsealed.error() == Error::kNoMemory);
  Expect(!copy.HasUnsent());
  memory.fail_seal = false;
  for (std::size_t fail_at = 0; fail_at < 8; ++fail_at) {
    FailingAllocator allocator(fail_at);
    AreaCopy failing(allocator);
    const auto set = failing.Set("text", memory);
    Expect(set.has_value() == failing.HasUnsent());
  }
}

void TestASetIsSentWithItsMemory() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(Type(copy, "abc").has_value());
  Expect(copy.Set("replacement", memory).has_value());
  Expect(copy.HasUnsent());

  const auto sent = copy.TakeToSend();

  Expect(sent.has_value());
  if (!sent) {
    return;
  }
  Expect(sent->bytes == 11);
  Expect(sent->memory != nullptr);
  Expect(!copy.HasUnsent());
  Expect(!copy.TakeToSend().has_value());
}

void TestASetTakesTheNextSerialAndTheNextSetTheOneAfter() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(Type(copy, "abc").has_value());
  Expect(copy.Set("one", memory).has_value());
  const auto first = copy.TakeToSend();
  Expect(first.has_value() && first->serial == 1);
  Expect(copy.Serial() == 1);
  Expect(copy.Answered(std::nullopt));
  Expect(copy.Set("two", memory).has_value());
  const auto second = copy.TakeToSend();
  Expect(second.has_value() && second->serial == 2);
  Expect(copy.NextSerial() == 3);
}

void TestAnEmptySetIsSentWithNoMemory() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(copy.Set("", memory).has_value());

  const auto sent = copy.TakeToSend();

  Expect(sent.has_value());
  if (!sent) {
    return;
  }
  Expect(sent->bytes == 0 && sent->memory == nullptr);
}

void TestOnlyOneSetIsOutstandingAndTheNewestWaits() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(copy.Set("first", memory).has_value());
  Expect(copy.TakeToSend().has_value());

  Expect(copy.Set("second", memory).has_value());
  Expect(copy.Set("third", memory).has_value());

  Expect(copy.HasUnsent());
  Expect(!copy.TakeToSend().has_value());
  Expect(copy.Answered(std::nullopt));
  const auto next = copy.TakeToSend();
  Expect(next.has_value() && next->bytes == 5);
  Expect(copy.Answered(std::nullopt));
  Expect(TextOf(copy) == "third");
}

void TestTheTextBecomesTheSetTextWhenTheWorkerAnswersSet() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(Type(copy, "old").has_value());
  const auto set = copy.Set("new", memory);
  Expect(set.has_value() && copy.TakeToSend().has_value());
  Expect(TextOf(copy) == "old");

  Expect(copy.Answered(std::nullopt));

  Expect(TextOf(copy) == "new");
  Expect(copy.Body() == *set);
  Expect(copy.Serial() == 1);
}

void TestAnAnsweredSetPutsTheCaretAtItsEndAndStartsAnotherEpoch() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(Type(copy, "old").has_value());
  copy.SetSelection(1, 0);
  Expect(copy.Set("newer", memory).has_value() && copy.TakeToSend());
  const std::uint32_t before = copy.Epoch();

  Expect(copy.Answered(AreaRefusal::kNoMemory));
  Expect(copy.Epoch() == before);
  Expect(copy.Caret() == 1 && copy.Anchor() == 0);

  Expect(copy.Set("newer", memory).has_value() && copy.TakeToSend());
  Expect(copy.Answered(std::nullopt));
  Expect(copy.Epoch() != before);
  Expect(copy.Caret() == 0 && copy.Anchor() == 0);
}

void TestARefusedSetLeavesTheTextAndFreesTheOutstandingSet() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(Type(copy, "old").has_value());
  Expect(copy.Set("new", memory).has_value());
  Expect(copy.TakeToSend().has_value());

  Expect(copy.Answered(AreaRefusal::kNoMemory));
  Expect(TextOf(copy) == "old");
  Expect(copy.Set("again", memory).has_value());
  Expect(copy.TakeToSend().has_value());
}

void TestAnAnswerWithNoOutstandingSetChangesNothing() {
  AreaCopy copy;

  Expect(!copy.Answered(std::nullopt));
  Expect(!copy.Answered(AreaRefusal::kNoMemory));
  Expect(TextOf(copy).empty());
}

// The copy takes the typed "typed", then a set of "older set", which is sent.
void TypeThenSetOlderAndSend(AreaCopy &copy, FakeTextMemory &memory) {
  Expect(Type(copy, "typed").has_value());
  Expect(copy.Set("older set", memory).has_value());
  Expect(copy.TakeToSend().has_value());
}

void TestAReplaySendsTheCurrentCopyNeverTheLastSetAtSerialZero() {
  AreaCopy copy;
  FakeTextMemory memory;
  TypeThenSetOlderAndSend(copy, memory);

  const auto replayed = copy.Replay(memory);

  Expect(replayed.has_value());
  if (!replayed) {
    return;
  }
  const auto &set = *replayed;
  Expect(set.has_value());
  if (!set) {
    return;
  }
  Expect(set->bytes == 5);
  Expect(set->memory != nullptr);
  Expect(memory.sealed.back() == "typed");
  Expect(copy.Serial() == 0);
  Expect(TextOf(copy) == "typed");
}

void TestTheReplayedSetIsOutstandingAndTheOldOneFollowsItsAnswer() {
  AreaCopy copy;
  FakeTextMemory memory;
  TypeThenSetOlderAndSend(copy, memory);
  Expect(copy.Replay(memory).has_value());

  Expect(copy.HasUnsent());
  Expect(!copy.TakeToSend().has_value());
  Expect(copy.Answered(std::nullopt));
  Expect(TextOf(copy) == "typed");
  const auto next = copy.TakeToSend();
  Expect(next.has_value());
  if (!next) {
    return;
  }
  Expect(next->bytes == 9);
}

void TestAWaitingSetStillFollowsTheReplayedOne() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(Type(copy, "kept").has_value());
  Expect(copy.Set("first", memory).has_value());
  Expect(copy.TakeToSend().has_value());
  Expect(copy.Set("newest", memory).has_value());
  Expect(copy.Replay(memory).has_value());

  Expect(copy.Answered(std::nullopt));
  const auto next = copy.TakeToSend();

  Expect(next.has_value() && next->bytes == 6);
}

void TestAReplayOfAnEmptyCopyWithNoSetSendsNothing() {
  AreaCopy copy;
  FakeTextMemory memory;

  const auto replayed = copy.Replay(memory);

  Expect(replayed.has_value() && !replayed->has_value());
  Expect(memory.sealed.empty());
}

void TestAnOutstandingSetOfAnEmptyCopyIsSentAgain() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(copy.Set("not answered", memory).has_value());
  Expect(copy.TakeToSend().has_value());

  const auto replayed = copy.Replay(memory);

  Expect(replayed.has_value() && !replayed->has_value());
  const auto again = copy.TakeToSend();
  Expect(again.has_value() && again->bytes == 12);
}

void TestAReplayThatCannotSealChangesNothing() {
  AreaCopy copy;
  FakeTextMemory memory;
  TypeThenSetOlderAndSend(copy, memory);
  memory.fail_seal = true;

  const auto replayed = copy.Replay(memory);

  Expect(!replayed.has_value() && replayed.error() == Error::kNoMemory);
  Expect(copy.Serial() == 1);
  Expect(!copy.HasUnsent());
}

// Covers: file-tracking R40
void TestAChangeIsAppliedWithItsCaretsAndReversedWithTheOldOnes() {
  AreaCopy copy;
  Expect(Type(copy, "hello").has_value());

  const TextChange change{.start = 1,
                          .removed = "el",
                          .inserted = "ipp",
                          .caret_before = 3,
                          .anchor_before = 1,
                          .caret_after = 4,
                          .anchor_after = 4};
  Expect(copy.ApplyChange(change, false).has_value());
  Expect(TextOf(copy) ==
         "hippl"
         "o");
  Expect(copy.Caret() == 4 && copy.Anchor() == 4);

  Expect(copy.ApplyChange(change, true).has_value());
  Expect(TextOf(copy) == "hello");
  Expect(copy.Caret() == 3 && copy.Anchor() == 1);
}

// Covers: toolkit-polish R44, file-tracking R40
void TestTheCaretReportComesFromTheCopysTextCaretAndAnchor() {
  AreaCopy copy;
  Expect(copy.Report() == solibre::toolkit::TextAreaCaret{});
  Expect(Type(copy, "ab\ncd").has_value());
  copy.SetSelection(4, 1);
  const solibre::toolkit::TextAreaCaret report = copy.Report();
  Expect(report.line == 2 && report.column == 2);
  Expect(report.selected == 3 && report.lines == 2);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestACopyStartsEmptyAtSerialZero();
  TestAChangeCoveringTheWholeTextReplacesIt();
  TestEveryAllocationThatFailsLeavesTheCopyAsItWas();
  TestASetIsCheckedOnceSealedAndGivenTheTextItWillBecome();
  TestASetThatIsNotTextIsRefusedAndKeptNowhere();
  TestASetThatCannotBeSealedOrHeldIsNoMemoryAndKeptNowhere();
  TestASetIsSentWithItsMemory();
  TestAChangeIsAppliedWithItsCaretsAndReversedWithTheOldOnes();
  TestASetTakesTheNextSerialAndTheNextSetTheOneAfter();
  TestAnEmptySetIsSentWithNoMemory();
  TestOnlyOneSetIsOutstandingAndTheNewestWaits();
  TestTheTextBecomesTheSetTextWhenTheWorkerAnswersSet();
  TestAnAnsweredSetPutsTheCaretAtItsEndAndStartsAnotherEpoch();
  TestARefusedSetLeavesTheTextAndFreesTheOutstandingSet();
  TestAnAnswerWithNoOutstandingSetChangesNothing();
  TestAReplaySendsTheCurrentCopyNeverTheLastSetAtSerialZero();
  TestTheReplayedSetIsOutstandingAndTheOldOneFollowsItsAnswer();
  TestAWaitingSetStillFollowsTheReplayedOne();
  TestAReplayOfAnEmptyCopyWithNoSetSendsNothing();
  TestAnOutstandingSetOfAnEmptyCopyIsSentAgain();
  TestAReplayThatCannotSealChangesNothing();
  TestTheCaretReportComesFromTheCopysTextCaretAndAnchor();
  return check_status();
}
