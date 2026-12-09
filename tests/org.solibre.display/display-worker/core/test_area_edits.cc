// Covers: text-editor R9, Limits
//
// The edits kept for a text area while the app's connection can't take them:
// each kept as it was made up to 256 of them or 64 KiB of inserted text in a
// group, then one change covering the range, in the text before the edits it
// covers, with the newest serial; a group for each barrier.
#include "core/area_edits.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "core/area_editor.h"
#include "scene/text_rope.h"
#include "shown_text.h"

// The limits and the sizes are the spec's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AreaEdits;
using solibre::display::KeptEdit;
using solibre::display::scene::RopeAllocator;
using solibre::display::scene::TextRope;
using solibre::display::testing::EditOf;
using solibre::display::testing::RopeOf;
using solibre::testing::Expect;

// What an app that has read every message holds: the text with each kept edit
// taken in turn.
TextRope Replayed(TextRope text, AreaEdits &edits,
                  std::vector<KeptEdit> *taken = nullptr) {
  while (const KeptEdit *front = edits.Front()) {
    const auto next = text.Replace(front->change.start, front->change.end,
                                   front->change.inserted);
    Expect(next.has_value());
    text = next.value_or(text);
    if (taken != nullptr) {
      taken->push_back(*front);
    }
    edits.Pop();
  }
  return text;
}

void TestEditsAreKeptAsTheyWereMadeInOrderWithTheirSerials() {
  AreaEdits edits;
  TextRope text = RopeOf("hello");
  edits.Add(1, EditOf(text, 5, 5, "!"));
  edits.Add(2, EditOf(text, 0, 1, "J"));
  std::vector<KeptEdit> taken;
  const TextRope result = Replayed(RopeOf("hello"), edits, &taken);
  Expect(result == text);
  Expect(taken.size() == 2U);
  Expect(taken.at(0).serial == 1U && taken.at(0).change.start == 5U);
  Expect(taken.at(1).serial == 2U && taken.at(1).change.end == 1U);
  Expect(edits.Empty());
}

void TestTheFirstEditOfAGroupStartsIt() {
  AreaEdits edits;
  TextRope text = RopeOf("");
  Expect(edits.Add(1, EditOf(text, 0, 0, "a")));
  Expect(!edits.Add(2, EditOf(text, 1, 1, "b")));
  edits.Barrier();
  Expect(edits.Add(3, EditOf(text, 2, 2, "c")));
}

void TestPopSaysWhenItDroppedTheLastEditOfAGroup() {
  AreaEdits edits;
  TextRope text = RopeOf("");
  edits.Add(1, EditOf(text, 0, 0, "a"));
  edits.Add(2, EditOf(text, 1, 1, "b"));
  edits.Barrier();
  edits.Add(3, EditOf(text, 2, 2, "c"));
  Expect(!edits.Pop());
  Expect(edits.Pop());
  Expect(edits.Pop());
  Expect(edits.Empty());
  Expect(!edits.Pop());
}

void TestABarrierWithNothingKeptStartsNothing() {
  AreaEdits edits;
  edits.Barrier();
  edits.Barrier();
  Expect(edits.Empty());
  TextRope text = RopeOf("");
  Expect(edits.Add(1, EditOf(text, 0, 0, "a")));
}

void TestAGroupOf256EditsIsKeptWhole() {
  AreaEdits edits;
  TextRope text = RopeOf("");
  for (std::uint32_t serial = 1; serial <= 256; ++serial) {
    edits.Add(serial, EditOf(text, text.Size(), text.Size(), "x"));
  }
  std::vector<KeptEdit> taken;
  Expect(Replayed(RopeOf(""), edits, &taken) == text);
  Expect(taken.size() == 256U);
}

void TestThe257thEditMakesTheGroupOneChangeCoveringItsRange() {
  AreaEdits edits;
  const TextRope original = RopeOf("0123456789");
  TextRope text = original;
  for (std::uint32_t serial = 1; serial <= 257; ++serial) {
    edits.Add(serial,
              EditOf(text, 2, 2 + (serial % 2), (serial % 2) != 0 ? "ab" : ""));
  }
  std::vector<KeptEdit> taken;
  Expect(Replayed(original, edits, &taken) == text);
  Expect(taken.size() == 1U);
  Expect(taken.at(0).serial == 257U);
  // The range is in the text as it stood before the edits.
  Expect(taken.at(0).change.start == 2U);
  Expect(taken.at(0).change.end <= 3U);
}

void TestTheGroupKeepsAtMost64KiBOfInsertedText() {
  AreaEdits edits;
  const TextRope original = RopeOf("start");
  TextRope text = original;
  const std::string chunk(std::size_t{40} * 1024, 'q');
  edits.Add(1, EditOf(text, 5, 5, chunk));
  edits.Add(2, EditOf(text, text.Size(), text.Size(), chunk));
  std::vector<KeptEdit> taken;
  Expect(Replayed(original, edits, &taken) == text);
  Expect(taken.size() == 1U);
  Expect(taken.at(0).serial == 2U);
  Expect(taken.at(0).change.start == 5U && taken.at(0).change.end == 5U);
  Expect(taken.at(0).change.inserted.Size() == 2 * chunk.size());
}

void TestExactly64KiBOfInsertedTextIsKeptWhole() {
  AreaEdits edits;
  const TextRope original = RopeOf("start");
  TextRope text = original;
  const std::string half(std::size_t{32} * 1024, 'q');
  edits.Add(1, EditOf(text, 5, 5, half));
  edits.Add(2, EditOf(text, text.Size(), text.Size(), half));
  std::vector<KeptEdit> taken;
  Expect(Replayed(original, edits, &taken) == text);
  Expect(taken.size() == 2U);
}

void TestACoveringChangeReachesTheTextAnEditRightOfTheRangeReplaced() {
  AreaEdits edits;
  const TextRope original = RopeOf(std::string(100, 'o'));
  TextRope text = original;
  const std::string first(std::size_t{40} * 1024, 'a');
  const std::string second(std::size_t{30} * 1024, 'b');
  edits.Add(1, EditOf(text, 0, 0, first));
  // 10 to 20 bytes past the end of what the first edit put there.
  edits.Add(2, EditOf(text, first.size() + 10, first.size() + 20, second));
  std::vector<KeptEdit> taken;
  Expect(Replayed(original, edits, &taken) == text);
  Expect(taken.size() == 1U);
  // In the text before both: the first 20 bytes were replaced.
  Expect(taken.at(0).change.start == 0U && taken.at(0).change.end == 20U);
}

void TestJoiningTheLastGroupOrBeyondItChangesNothing() {
  AreaEdits edits;
  TextRope text = RopeOf("");
  edits.Add(1, EditOf(text, 0, 0, "a"));
  edits.Join(0);
  edits.Barrier();
  edits.Add(2, EditOf(text, 1, 1, "b"));
  edits.Join(1);
  edits.Join(7);
  Expect(edits.Pop());
  Expect(edits.Pop());
  Expect(edits.Empty());
}

void TestJoinFollowsTheGroupsEditsWithTheNextGroupsAndKeepsTheRest() {
  AreaEdits edits;
  const TextRope original = RopeOf("");
  TextRope text = original;
  edits.Add(1, EditOf(text, 0, 0, "a"));
  edits.Barrier();
  edits.Add(2, EditOf(text, 1, 1, "b"));
  edits.Add(3, EditOf(text, 2, 2, "c"));
  edits.Barrier();
  edits.Add(4, EditOf(text, 3, 3, "d"));
  edits.Join(0);
  std::vector<KeptEdit> taken;
  Expect(Replayed(original, edits, &taken) == text);
  Expect(taken.size() == 4U);
  for (std::size_t index = 0; index < taken.size(); ++index) {
    Expect(taken.at(index).serial == index + 1);
  }
}

void TestJoinTakesTheGroupAfterTheOneNamed() {
  AreaEdits edits;
  const TextRope original = RopeOf("");
  TextRope text = original;
  edits.Add(1, EditOf(text, 0, 0, "a"));
  edits.Barrier();
  edits.Add(2, EditOf(text, 1, 1, "b"));
  edits.Barrier();
  edits.Add(3, EditOf(text, 2, 2, "c"));
  edits.Barrier();
  edits.Add(4, EditOf(text, 3, 3, "d"));
  edits.Join(1);
  // Groups are now {1}, {2, 3}, {4}.
  Expect(edits.Pop());
  Expect(!edits.Pop());
  Expect(edits.Pop());
  Expect(edits.Pop());
  Expect(edits.Empty());
}

void TestJoiningGroupsOf256EditsInAllKeepsThemWhole() {
  AreaEdits edits;
  const TextRope original = RopeOf("");
  TextRope text = original;
  std::uint32_t serial = 0;
  for (; serial < 128; ++serial) {
    edits.Add(serial + 1, EditOf(text, text.Size(), text.Size(), "x"));
  }
  edits.Barrier();
  for (; serial < 256; ++serial) {
    edits.Add(serial + 1, EditOf(text, text.Size(), text.Size(), "y"));
  }
  edits.Join(0);
  std::vector<KeptEdit> taken;
  Expect(Replayed(original, edits, &taken) == text);
  Expect(taken.size() == 256U);
}

void TestJoiningGroupsOver256EditsMakesOneChangeCoveringThem() {
  AreaEdits edits;
  const TextRope original = RopeOf("");
  TextRope text = original;
  std::uint32_t serial = 0;
  for (; serial < 128; ++serial) {
    edits.Add(serial + 1, EditOf(text, text.Size(), text.Size(), "x"));
  }
  edits.Barrier();
  for (; serial < 257; ++serial) {
    edits.Add(serial + 1, EditOf(text, text.Size(), text.Size(), "y"));
  }
  edits.Join(0);
  std::vector<KeptEdit> taken;
  Expect(Replayed(original, edits, &taken) == text);
  Expect(taken.size() == 1U);
  Expect(taken.at(0).serial == 257U);
}

void TestJoiningGroupsOf64KiBInAllKeepsThemWhole() {
  AreaEdits edits;
  const TextRope original = RopeOf("start");
  TextRope text = original;
  const std::string half(std::size_t{32} * 1024, 'q');
  edits.Add(1, EditOf(text, 5, 5, half));
  edits.Barrier();
  edits.Add(2, EditOf(text, text.Size(), text.Size(), half));
  edits.Join(0);
  std::vector<KeptEdit> taken;
  Expect(Replayed(original, edits, &taken) == text);
  Expect(taken.size() == 2U);
}

void TestJoiningGroupsOverTheByteLimitMakesOneChangeCoveringThem() {
  AreaEdits edits;
  const TextRope original = RopeOf("start");
  TextRope text = original;
  const std::string chunk(std::size_t{40} * 1024, 'q');
  edits.Add(1, EditOf(text, 5, 5, chunk));
  edits.Barrier();
  edits.Add(2, EditOf(text, text.Size(), text.Size(), chunk));
  edits.Join(0);
  std::vector<KeptEdit> taken;
  Expect(Replayed(original, edits, &taken) == text);
  Expect(taken.size() == 1U);
  Expect(taken.at(0).serial == 2U);
}

void TestAnEditsAfterABarrierAreNeverMergedBeforeIt() {
  AreaEdits edits;
  const TextRope original = RopeOf("");
  TextRope text = original;
  std::uint32_t serial = 0;
  for (; serial < 100; ++serial) {
    edits.Add(serial + 1, EditOf(text, text.Size(), text.Size(), "a"));
  }
  edits.Barrier();
  for (; serial < 400; ++serial) {
    edits.Add(serial + 1, EditOf(text, 0, 0, "b"));
  }
  std::vector<KeptEdit> taken;
  Expect(Replayed(original, edits, &taken) == text);
  // The 100 before the barrier as they were; the 300 after it, one at the
  // 257th and then the 43 that came later.
  Expect(taken.size() == 144U);
  Expect(taken.at(99).serial == 100U);
  Expect(taken.at(100).serial == 357U);
  Expect(taken.back().serial == 400U);
}

void TestCoalescingRangesLeftOfAndRightOfEachOtherAndDeletions() {
  AreaEdits edits;
  const TextRope original = RopeOf(std::string(1000, 'x'));
  TextRope text = original;
  std::uint32_t seed = 12345;
  for (std::uint32_t serial = 1; serial <= 700; ++serial) {
    seed = (seed * 1103515245U) + 12345U;
    const std::size_t size = text.Size();
    const std::size_t start = (seed >> 8) % (size + 1);
    const std::size_t end = std::min(size, start + ((seed >> 4) % 5));
    const std::string put((seed >> 16) % 4,
                          static_cast<char>('a' + serial % 26));
    edits.Add(serial, EditOf(text, start, end, put));
  }
  Expect(Replayed(original, edits) == text);
}

// A rope allocator that has no memory while told so.
class Stingy final : public RopeAllocator {
 public:
  void *Allocate(std::size_t bytes) override {
    return refuse_ ? nullptr
                   : solibre::display::scene::DefaultRopeAllocator().Allocate(
                         bytes);
  }
  void Deallocate(void *memory, std::size_t bytes) override {
    solibre::display::scene::DefaultRopeAllocator().Deallocate(memory, bytes);
  }
  void Refuse(bool refusing) { refuse_ = refusing; }

 private:
  bool refuse_ = false;
};

void TestACoalesceThatCannotBeHeldLeavesTheGroupAndIsTriedAgain() {
  Stingy allocator;
  AreaEdits edits(allocator);
  const TextRope original = RopeOf("start of the text");
  TextRope text = original;
  for (std::uint32_t serial = 1; serial <= 256; ++serial) {
    edits.Add(serial, EditOf(text, text.Size(), text.Size(), "x"));
  }
  allocator.Refuse(true);
  edits.Add(257, EditOf(text, text.Size(), text.Size(), "y"));
  std::vector<KeptEdit> before;
  AreaEdits copy = edits;
  Expect(Replayed(original, copy, &before) == text);
  Expect(before.size() == 257U);
  allocator.Refuse(false);
  edits.Add(258, EditOf(text, text.Size(), text.Size(), "z"));
  std::vector<KeptEdit> after;
  Expect(Replayed(original, edits, &after) == text);
  Expect(after.size() == 1U);
  Expect(after.at(0).serial == 258U);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEditsAreKeptAsTheyWereMadeInOrderWithTheirSerials();
  TestTheFirstEditOfAGroupStartsIt();
  TestPopSaysWhenItDroppedTheLastEditOfAGroup();
  TestABarrierWithNothingKeptStartsNothing();
  TestAGroupOf256EditsIsKeptWhole();
  TestThe257thEditMakesTheGroupOneChangeCoveringItsRange();
  TestTheGroupKeepsAtMost64KiBOfInsertedText();
  TestExactly64KiBOfInsertedTextIsKeptWhole();
  TestACoveringChangeReachesTheTextAnEditRightOfTheRangeReplaced();
  TestJoiningTheLastGroupOrBeyondItChangesNothing();
  TestJoinFollowsTheGroupsEditsWithTheNextGroupsAndKeepsTheRest();
  TestJoinTakesTheGroupAfterTheOneNamed();
  TestJoiningGroupsOf256EditsInAllKeepsThemWhole();
  TestJoiningGroupsOver256EditsMakesOneChangeCoveringThem();
  TestJoiningGroupsOf64KiBInAllKeepsThemWhole();
  TestJoiningGroupsOverTheByteLimitMakesOneChangeCoveringThem();
  TestAnEditsAfterABarrierAreNeverMergedBeforeIt();
  TestCoalescingRangesLeftOfAndRightOfEachOtherAndDeletions();
  TestACoalesceThatCannotBeHeldLeavesTheGroupAndIsTriedAgain();
  return check_status();
}
