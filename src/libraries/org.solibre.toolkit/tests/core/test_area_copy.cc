// Covers: text-editor R10, R12, R39, Q3
//
// The toolkit's copy of a text area's text: each `area-edited` applied to it,
// inline or from a memfd the worker sealed, mapped and never copied, with the
// last serial applied, and a change it cannot hold leaving the copy as it was.
#include "core/area_copy.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "core/area_text_body.h"
#include "core/typing_record.h"
#include "protocol/app.h"
#include "scene/text_rope.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/types.h"

// The offsets, serials and bytes below are test data.
// jscpd:ignore-start (each test names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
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

app::AreaEdited Edit(std::uint32_t serial, std::uint64_t start,
                     std::uint64_t end, std::string text) {
  app::AreaEdited edited;
  edited.window = 1;
  edited.node = 2;
  edited.serial = serial;
  edited.start = start;
  edited.end = end;
  edited.text = std::move(text);
  return edited;
}

std::string TextOf(const AreaCopy &copy) {
  return copy.Body()->Copy(0, copy.Body()->Size()).value();
}

void TestACopyStartsEmptyAtSerialZero() {
  const AreaCopy copy;

  Expect(copy.Body()->Size() == 0);
  Expect(copy.Serial() == 0);
}

void TestAnInlineEditIsAppliedAndItsSerialKept() {
  AreaCopy copy;
  FakeTextMemory memory;

  const auto first = copy.Apply(Edit(1, 0, 0, "hello"), memory);
  Expect(first.has_value());
  Expect(first->start == 0 && first->end == 0);
  Expect(first->inserted->Copy(0, 5).value() == "hello");
  const auto second = copy.Apply(Edit(4, 1, 3, "ipp"), memory);
  Expect(second.has_value());
  Expect(second->start == 1 && second->end == 3);

  Expect(TextOf(copy) == "hipplo");
  Expect(copy.Serial() == 4);
}

void TestAnEditCoveringTheWholeTextReplacesIt() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(copy.Apply(Edit(1, 0, 0, "old text"), memory).has_value());

  Expect(copy.Apply(Edit(2, 0, 8, "new"), memory).has_value());

  Expect(TextOf(copy) == "new");
}

void TestAnEditFromAMemfdIsMappedNotCopied() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(copy.Apply(Edit(1, 0, 0, "ab"), memory).has_value());
  const std::string inserted(100000, 'x');
  app::AreaEdited edited = Edit(2, 1, 1, "");
  edited.text_memfd = memory.Provide(inserted);
  const auto mapped = memory.Map(edited.text_memfd);
  Expect(mapped.has_value());

  const auto applied = copy.Apply(edited, memory);

  Expect(applied.has_value());
  Expect(copy.Body()->Size() == 100002);
  Expect(copy.Serial() == 2);
  Expect(applied->inserted->Size() == inserted.size());
  const char *first_byte = nullptr;
  applied->inserted->ForEachChunk([&first_byte](std::string_view chunk) {
    first_byte = first_byte == nullptr ? chunk.data() : first_byte;
  });
  Expect(first_byte == mapped->bytes.data());
}

void TestAMemfdThatCannotBeMappedChangesNothing() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(copy.Apply(Edit(1, 0, 0, "kept"), memory).has_value());
  app::AreaEdited edited = Edit(2, 0, 4, "");
  edited.text_memfd = memory.Provide("replacement");
  memory.fail_map = true;

  const auto applied = copy.Apply(edited, memory);

  Expect(!applied.has_value());
  Expect(TextOf(copy) == "kept");
  Expect(copy.Serial() == 1);
}

void TestEveryAllocationThatFailsLeavesTheCopyAsItWas() {
  FakeTextMemory memory;
  std::size_t failures = 0;
  for (std::size_t fail_at = 0; fail_at < 64; ++fail_at) {
    FailingAllocator allocator(fail_at);
    AreaCopy copy(allocator);
    const auto first = copy.Apply(Edit(1, 0, 0, "start"), memory);
    if (!first) {
      Expect(copy.Body()->Size() == 0 && copy.Serial() == 0);
      ++failures;
      continue;
    }
    const auto second = copy.Apply(Edit(2, 1, 4, "ELL"), memory);
    if (!second) {
      Expect(TextOf(copy) == "start" && copy.Serial() == 1);
      ++failures;
      continue;
    }
    Expect(TextOf(copy) == "sELLt" && copy.Serial() == 2);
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

void TestASetIsSentWithTheSerialOfTheLastEditAndItsMemory() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(copy.Apply(Edit(7, 0, 0, "abc"), memory).has_value());
  Expect(copy.Set("replacement", memory).has_value());
  Expect(copy.HasUnsent());

  const auto sent = copy.TakeToSend();

  Expect(sent.has_value());
  if (!sent) {
    return;
  }
  Expect(sent->seen == 7);
  Expect(sent->bytes == 11);
  Expect(sent->memory != nullptr);
  Expect(!copy.HasUnsent());
  Expect(!copy.TakeToSend().has_value());
}

void TestASetTakesTheNextSerialAndTheNextSetTheOneAfter() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(copy.Apply(Edit(7, 0, 0, "abc"), memory).has_value());
  Expect(copy.Set("one", memory).has_value());
  const auto first = copy.TakeToSend();
  Expect(first.has_value() && first->serial == 8);
  Expect(copy.Serial() == 8);
  Expect(copy.Answered(std::nullopt));
  Expect(copy.Set("two", memory).has_value());
  const auto second = copy.TakeToSend();
  Expect(second.has_value() && second->serial == 9);
  Expect(copy.NextSerial() == 10);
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
  Expect(copy.Apply(Edit(3, 0, 0, "old"), memory).has_value());
  const auto set = copy.Set("new", memory);
  Expect(set.has_value() && copy.TakeToSend().has_value());
  Expect(TextOf(copy) == "old");

  Expect(copy.Answered(std::nullopt));

  Expect(TextOf(copy) == "new");
  Expect(copy.Body() == *set);
  // The set took the serial after the last edit's.
  Expect(copy.Serial() == 4);
}

void TestAnAnsweredSetPutsTheCaretAtItsEndAndStartsAnotherEpoch() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(copy.Apply(Edit(3, 0, 0, "old"), memory).has_value());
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
  Expect(copy.Apply(Edit(3, 0, 0, "old"), memory).has_value());
  Expect(copy.Set("new", memory).has_value());
  Expect(copy.TakeToSend().has_value());

  Expect(copy.Answered(AreaRefusal::kStale));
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

// The copy takes the edit "typed" at serial 5, then a set of "older set", which
// is sent.
void TypeThenSetOlderAndSend(AreaCopy &copy, FakeTextMemory &memory) {
  Expect(copy.Apply(Edit(5, 0, 0, "typed"), memory).has_value());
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
  Expect(set->seen == 0 && set->bytes == 5);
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
  Expect(next->seen == 0 && next->bytes == 9);
}

void TestAWaitingSetStillFollowsTheReplayedOne() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(copy.Apply(Edit(2, 0, 0, "kept"), memory).has_value());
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
  Expect(again.has_value() && again->bytes == 12 && again->seen == 0);
}

void TestAReplayThatCannotSealChangesNothing() {
  AreaCopy copy;
  FakeTextMemory memory;
  TypeThenSetOlderAndSend(copy, memory);
  memory.fail_seal = true;

  const auto replayed = copy.Replay(memory);

  Expect(!replayed.has_value() && replayed.error() == Error::kNoMemory);
  Expect(copy.Serial() == 6);
  Expect(!copy.HasUnsent());
}

// Covers: file-tracking R40
void TestAChangeIsAppliedWithItsCaretsAndReversedWithTheOldOnes() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(copy.Apply(Edit(1, 0, 0, "hello"), memory).has_value());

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
  FakeTextMemory memory;
  Expect(copy.Report() == solibre::toolkit::TextAreaCaret{});
  Expect(copy.Apply(Edit(1, 0, 0, "ab\ncd"), memory).has_value());
  copy.SetSelection(4, 1);
  const solibre::toolkit::TextAreaCaret report = copy.Report();
  Expect(report.line == 2 && report.column == 2);
  Expect(report.selected == 3 && report.lines == 2);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestACopyStartsEmptyAtSerialZero();
  TestAnInlineEditIsAppliedAndItsSerialKept();
  TestAnEditCoveringTheWholeTextReplacesIt();
  TestAnEditFromAMemfdIsMappedNotCopied();
  TestAMemfdThatCannotBeMappedChangesNothing();
  TestEveryAllocationThatFailsLeavesTheCopyAsItWas();
  TestASetIsCheckedOnceSealedAndGivenTheTextItWillBecome();
  TestASetThatIsNotTextIsRefusedAndKeptNowhere();
  TestASetThatCannotBeSealedOrHeldIsNoMemoryAndKeptNowhere();
  TestASetIsSentWithTheSerialOfTheLastEditAndItsMemory();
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
