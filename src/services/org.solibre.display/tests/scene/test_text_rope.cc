// Covers: text-editor R2, R5, R45
//
// The text area's persistent text: edits at every place against a string, the
// paragraphs found by the summaries, equality that skips shared nodes, a few
// allocations an edit makes at any size, and every failing allocation leaving
// the text as it was.
#include "scene/text_rope.h"

#include <sys/mman.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "numbers.h"
#include "scene/text_lines.h"

// The sizes, counts and bytes below are test data.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace scene = solibre::display::scene;
using scene::NoMemory;
using scene::RopeAllocator;
using scene::TextRope;
using solibre::display::testing::Numbers;
using solibre::testing::Expect;

constexpr std::size_t kChunk = std::size_t{64} * 1024;
constexpr std::size_t kMiB = std::size_t{1024} * 1024;

/// An allocator that counts, and fails the call it is told to.
class CountingAllocator : public RopeAllocator {
 public:
  void *Allocate(std::size_t bytes) override {
    ++calls_;
    if (calls_ == fail_at_) {
      return nullptr;
    }
    ++live_;
    bytes_ += bytes;
    return ::operator new(bytes);
  }
  void Deallocate(void *memory, std::size_t bytes) override {
    --live_;
    ::operator delete(memory, bytes);
  }

  /// Fails the `call`th call from now on, counting from 1; 0 fails none.
  void FailAt(std::size_t call) {
    calls_ = 0;
    fail_at_ = call;
  }
  void ResetCounts() {
    calls_ = 0;
    bytes_ = 0;
  }
  [[nodiscard]] std::size_t Calls() const { return calls_; }
  [[nodiscard]] std::size_t Live() const { return live_; }
  [[nodiscard]] std::size_t Bytes() const { return bytes_; }

 private:
  std::size_t calls_ = 0;
  std::size_t fail_at_ = 0;
  std::size_t live_ = 0;
  std::size_t bytes_ = 0;
};

/// Text of about `size` bytes: words, accents, other scripts, blank lines and
/// line ends, so that paragraphs, multi-byte characters and runs without a
/// line break all occur.
std::string Prose(std::size_t size, std::uint64_t seed) {
  static const std::vector<std::string> kPieces = {
      "alpha ",
      "b\xC3\xA9ta ",
      "\xCE\xB3\xCE\xAC\xCE\xBC\xCE\xBC\xCE\xB1\n",
      "delta\n\n",
      "\xE6\x97\xA5\xE6\x9C\xAC ",
      "line\n",
      "x",
      "\xF0\x9F\x98\x80 "};
  Numbers source(seed);
  std::string text;
  while (text.size() < size) {
    text += kPieces[source.Below(kPieces.size())];
  }
  return text;
}

TextRope Made(const std::string &bytes, RopeAllocator &allocator) {
  auto made = TextRope::FromBytes(bytes, allocator);
  Expect(made.has_value());
  return made.has_value() ? *made : TextRope();
}

std::string Flatten(const TextRope &text) {
  std::string bytes;
  text.ForEachChunk(0, text.Size(), [&bytes](std::string_view piece) {
    Expect(!piece.empty());
    bytes.append(piece);
  });
  return bytes;
}

std::size_t CountBreaks(const std::string &bytes) {
  std::size_t count = 0;
  for (const char c : bytes) {
    count += c == '\n' ? 1U : 0U;
  }
  return count;
}

/// Whether the text holds the bytes, counts and paragraph starts of `bytes`.
bool Holds(const TextRope &text, const std::string &bytes) {
  if (Flatten(text) != bytes || text.Size() != bytes.size() ||
      text.Breaks() != CountBreaks(bytes)) {
    return false;
  }
  std::size_t start = 0;
  for (std::size_t index = 0; index <= text.Breaks(); ++index) {
    const std::size_t end = std::min(bytes.find('\n', start), bytes.size());
    if (text.ParagraphStart(index) != start ||
        text.ParagraphEnd(index) != end) {
      return false;
    }
    start = end + 1;
  }
  return true;
}

TextRope ReplacedOk(const TextRope &text, std::size_t start, std::size_t end,
                    std::string_view inserted, RopeAllocator &allocator) {
  auto replaced = text.Replace(start, end, inserted, allocator);
  Expect(replaced.has_value());
  return replaced.has_value() ? *replaced : TextRope();
}

void TestTheEmptyTextHoldsNothing() {
  const TextRope empty;

  Expect(empty.Size() == 0);
  Expect(empty.Breaks() == 0);
  Expect(empty.ParagraphStart(0) == 0);
  Expect(empty.ParagraphStart(3) == 0);
  Expect(empty.ParagraphEnd(0) == 0);
  Expect(empty.ParagraphOf(9) == 0);
  Expect(empty == TextRope());
  Expect(Flatten(empty).empty());
}

void TestATextCopiedInHoldsItsBytesInChunksThatStartAtCharacters() {
  CountingAllocator allocator;
  const std::string bytes = Prose(3 * kChunk + 12345, 1);

  const TextRope text = Made(bytes, allocator);

  Expect(Holds(text, bytes));
  text.ForEachChunk(0, text.Size(), [](std::string_view piece) {
    Expect((static_cast<std::uint8_t>(piece.front()) & 0xC0U) != 0x80U);
  });
}

void TestAByteIsReadWhereverItLiesAcrossTheChunks() {
  CountingAllocator allocator;
  const std::string bytes = Prose(3 * kChunk + 12345, 2);
  const TextRope text = Made(bytes, allocator);

  for (std::size_t at = 0; at < bytes.size(); at += 997) {
    Expect(text.ByteAt(at) == static_cast<unsigned char>(bytes.at(at)));
  }
  Expect(text.ByteAt(bytes.size() - 1) ==
         static_cast<unsigned char>(bytes.back()));
  Expect(text.ByteAt(bytes.size()) == 0);
}

void TestNothingCopiedInIsTheEmptyText() {
  CountingAllocator allocator;

  const TextRope text = Made("", allocator);

  Expect(text.Size() == 0);
  Expect(allocator.Live() == 0);
}

void TestAReplacementAtEveryPlaceIsTheStringsAndLeavesTheTextAsItWas() {
  CountingAllocator allocator;
  const std::string bytes = "h\xC3\xA9llo\nw\xC3\xB6rld\n\nend\n\xE6\x97\xA5x";
  const TextRope text = Made(bytes, allocator);
  const std::vector<std::string> inserts = {"", "x", "\xC3\xA9\n", "ab\ncd\n"};

  for (std::size_t start = 0; start <= bytes.size(); ++start) {
    for (std::size_t end = start; end <= bytes.size(); ++end) {
      for (const std::string &inserted : inserts) {
        std::string expected = bytes;
        expected.replace(start, end - start, inserted);
        Expect(
            Holds(ReplacedOk(text, start, end, inserted, allocator), expected));
      }
    }
  }
  Expect(Holds(text, bytes));
}

void TestReplacementsAcrossChunksAreTheStrings() {
  CountingAllocator allocator;
  const std::string bytes = Prose(3 * kChunk + 999, 2);
  const TextRope text = Made(bytes, allocator);
  const std::string big = Prose(2 * kChunk + 7, 3);
  struct Edit {
    std::size_t start;
    std::size_t end;
    const std::string *inserted;
  };
  const std::string small = "z\n";
  const std::vector<Edit> edits = {
      {kChunk - 2, kChunk + 2, &small},   {kChunk, kChunk, &big},
      {0, bytes.size(), &small},          {5, bytes.size() - 5, &big},
      {kChunk - 1, 2 * kChunk + 1, &big}, {bytes.size(), bytes.size(), &small}};

  for (const Edit &edit : edits) {
    std::string expected = bytes;
    expected.replace(edit.start, edit.end - edit.start, *edit.inserted);
    Expect(
        Holds(ReplacedOk(text, edit.start, edit.end, *edit.inserted, allocator),
              expected));
  }
}

void TestRandomEditsKeepTheTextTheStrings() {
  CountingAllocator allocator;
  Numbers source(7);
  std::string expected = Prose(std::size_t{300} * 1024, 4);
  TextRope text = Made(expected, allocator);

  for (int step = 0; step < 1500; ++step) {
    const std::size_t start = source.Below(expected.size() + 1);
    const std::size_t length = std::min(
        source.Below(4) == 0 ? source.Below(3 * kChunk) : source.Below(40),
        expected.size() - start);
    const std::string inserted =
        Prose(source.Below(3) == 0 ? source.Below(12000) : source.Below(30),
              static_cast<std::uint64_t>(step) + 100);
    expected.replace(start, length, inserted);
    text = ReplacedOk(text, start, start + length, inserted, allocator);
    Expect(text.Size() == expected.size());
    Expect(text.Breaks() == CountBreaks(expected));
    if (step % 100 == 99) {
      Expect(Holds(text, expected));
    }
  }
}

void TestTypingOneByteAtATimeAndDeletingItBackIsTheString() {
  CountingAllocator allocator;
  TextRope text;
  std::string expected;

  for (int i = 0; i < 9000; ++i) {
    const std::string typed(1, i % 50 == 49 ? '\n' : 'a');
    text = ReplacedOk(text, expected.size(), expected.size(), typed, allocator);
    expected += typed;
  }
  Expect(Holds(text, expected));
  while (expected.size() > 3) {
    text =
        ReplacedOk(text, expected.size() - 1, expected.size(), "", allocator);
    expected.pop_back();
  }
  Expect(Holds(text, expected));
}

void TestAnEditLeavesTheTextItEditedAsItWas() {
  CountingAllocator allocator;
  const std::string bytes = Prose(2 * kChunk, 5);
  const TextRope before = Made(bytes, allocator);

  const TextRope after = ReplacedOk(before, 100, 200, "changed", allocator);

  Expect(Holds(before, bytes));
  Expect(!(before == after));
}

void TestAReplacementOutOfRangeIsClamped() {
  CountingAllocator allocator;
  const TextRope text = Made("0123456789", allocator);

  Expect(Holds(ReplacedOk(text, 8, 99, "X", allocator), "01234567X"));
  Expect(Holds(ReplacedOk(text, 50, 60, "X", allocator), "0123456789X"));
  Expect(Holds(ReplacedOk(text, 6, 2, "X", allocator), "012345X6789"));
}

void TestAnEditCostsFewAllocationsHoweverLargeTheText() {
  CountingAllocator allocator;
  const std::string bytes = Prose(16 * kMiB, 6);
  const TextRope text = Made(bytes, allocator);

  allocator.ResetCounts();
  const TextRope typed =
      ReplacedOk(text, bytes.size() / 2, bytes.size() / 2, "x", allocator);
  const std::size_t typing = allocator.Calls();
  allocator.ResetCounts();
  const TextRope cut =
      ReplacedOk(text, 1000, bytes.size() - 1000, "", allocator);

  Expect(typing <= 40);
  Expect(allocator.Calls() <= 100);
  Expect(typed.Size() == bytes.size() + 1);
  Expect(cut.Size() == 2000);
}

void TestAnInsertedTextIsSharedNotCopied() {
  CountingAllocator allocator;
  const TextRope inserted = Made(Prose(4 * kMiB, 7), allocator);
  const TextRope text = Made(Prose(2 * kMiB, 8), allocator);

  allocator.ResetCounts();
  auto replaced = text.Replace(1000, 2000, inserted, allocator);

  Expect(replaced.has_value());
  Expect(allocator.Bytes() < 4096);
  if (replaced.has_value()) {
    Expect(replaced->Size() == text.Size() - 1000 + inserted.Size());
  }
}

void TestASliceIsTheStringsAndSharesWhatItCan() {
  CountingAllocator allocator;
  const std::string bytes = Prose(3 * kChunk, 9);
  const TextRope text = Made(bytes, allocator);

  allocator.ResetCounts();
  auto slice = text.Slice(kChunk - 10, 2 * kChunk + 10, allocator);

  Expect(slice.has_value());
  Expect(allocator.Bytes() < 4096);
  if (slice.has_value()) {
    Expect(Holds(*slice, bytes.substr(kChunk - 10, kChunk + 20)));
  }
  auto outside = text.Slice(bytes.size() + 5, 1, allocator);
  Expect(outside.has_value() && outside->Size() == 0);
}

void TestParagraphsAreFoundBySummaries() {
  CountingAllocator allocator;
  const std::string bytes = "ab\n\ncd\nef";
  const TextRope text = Made(bytes, allocator);

  Expect(text.Breaks() == 3);
  Expect(text.ParagraphStart(0) == 0);
  Expect(text.ParagraphStart(1) == 3);
  Expect(text.ParagraphStart(2) == 4);
  Expect(text.ParagraphStart(3) == 7);
  Expect(text.ParagraphStart(4) == bytes.size());
  Expect(text.ParagraphEnd(0) == 2);
  Expect(text.ParagraphEnd(1) == 3);
  Expect(text.ParagraphEnd(3) == bytes.size());
  Expect(text.ParagraphOf(0) == 0);
  Expect(text.ParagraphOf(2) == 0);
  Expect(text.ParagraphOf(3) == 1);
  Expect(text.ParagraphOf(4) == 2);
  Expect(text.ParagraphOf(7) == 3);
  Expect(text.ParagraphOf(99) == 3);
}

void TestATextEndingInABreakHasALastEmptyParagraph() {
  CountingAllocator allocator;
  const TextRope text = Made("a\n", allocator);

  Expect(text.Breaks() == 1);
  Expect(text.ParagraphStart(1) == 2);
  Expect(text.ParagraphEnd(1) == 2);
  Expect(text.ParagraphOf(2) == 1);
}

void TestParagraphsOfALargeTextAreTheStrings() {
  CountingAllocator allocator;
  const std::string bytes = Prose(5 * kChunk, 10);
  const TextRope text = Made(bytes, allocator);

  Expect(Holds(text, bytes));
  for (const std::size_t at :
       {std::size_t{0}, kChunk - 1, kChunk, 3 * kChunk + 7, bytes.size() - 1,
        bytes.size()}) {
    Expect(text.ParagraphOf(at) == CountBreaks(bytes.substr(0, at)));
  }
}

void TestBreaksAreCountedAtEverySizeAndPlace() {
  CountingAllocator allocator;
  for (std::size_t size = 0; size < 140; ++size) {
    std::string bytes;
    for (std::size_t i = 0; i < size; ++i) {
      bytes += i % 3 == 0 ? '\n' : 'q';
    }
    Expect(Made(bytes, allocator).Breaks() == CountBreaks(bytes));
  }
  const std::string many(3000, '\n');
  Expect(Made(many, allocator).Breaks() == 3000);
}

void TestTextsAreEqualByTheirBytesWhateverTheirShape() {
  CountingAllocator allocator;
  const std::string bytes = Prose(3 * kChunk, 11);
  const TextRope whole = Made(bytes, allocator);
  TextRope pieced;
  for (std::size_t at = 0; at < bytes.size(); at += 9000) {
    pieced = ReplacedOk(pieced, pieced.Size(), pieced.Size(),
                        bytes.substr(at, 9000), allocator);
  }

  const TextRope &same = whole;
  Expect(whole == same);
  Expect(whole == pieced);
  Expect(pieced == whole);
  Expect(!(whole == ReplacedOk(pieced, 77, 78, "~", allocator)));
  Expect(!(whole == ReplacedOk(pieced, 77, 77, "~", allocator)));
  Expect(!(whole == TextRope()));
  Expect(TextRope() == TextRope());
}

void TestTwoTextsOfTheSameSizeAndBreaksDifferByOneByte() {
  CountingAllocator allocator;
  const std::string bytes = Prose(2 * kChunk, 12);
  const TextRope text = Made(bytes, allocator);
  std::string other = bytes;
  other[bytes.size() - 1] = other[bytes.size() - 1] == 'z' ? 'y' : 'z';

  Expect(!(text == Made(other, allocator)));
}

/// An allocator whose large blocks are pages of their own, so that a test can
/// take the right to read them away.
class PagedAllocator : public RopeAllocator {
 public:
  struct Region {
    void *start;
    std::size_t bytes;
  };

  void *Allocate(std::size_t bytes) override {
    if (bytes < kChunk) {
      return ::operator new(bytes);
    }
    void *memory = ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE,
                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    regions_.push_back({memory, bytes});
    return memory;
  }
  void Deallocate(void *memory, std::size_t bytes) override {
    if (bytes < kChunk) {
      ::operator delete(memory);
    } else {
      ::munmap(memory, bytes);
    }
  }

  /// Takes the right to read from every region but the one holding `inside`.
  void ProtectAllBut(const void *inside) const {
    for (const Region &region : regions_) {
      const auto *begin = static_cast<const char *>(region.start);
      // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
      const bool holds = inside >= begin && inside < begin + region.bytes;
      ::mprotect(region.start, region.bytes, holds ? PROT_READ : PROT_NONE);
    }
  }
  void UnprotectAll() const {
    for (const Region &region : regions_) {
      ::mprotect(region.start, region.bytes, PROT_READ | PROT_WRITE);
    }
  }

 private:
  std::vector<Region> regions_;
};

void TestEqualityReadsNoNodeTheTwoTextsShare() {
  PagedAllocator allocator;
  const std::string bytes = Prose(16 * kChunk, 13);
  const TextRope text = Made(bytes, allocator);
  const std::size_t middle = 8 * kChunk + 100;
  const TextRope changed =
      ReplacedOk(text, middle, middle + 3, "xyz", allocator);
  const TextRope same =
      ReplacedOk(text, middle, middle + 3, bytes.substr(middle, 3), allocator);
  const char *inside = nullptr;
  text.ForEachChunk(middle, middle + 1, [&inside](std::string_view piece) {
    inside = piece.data();
  });

  allocator.ProtectAllBut(inside);
  const bool differs = !(text == changed);
  const bool equals = text == same;
  allocator.UnprotectAll();

  Expect(differs);
  Expect(equals);
}

/// Runs `operation` with the first, second, third... allocation failing, until
/// one succeeds, and checks each failure was `NoMemory` and left `text` and
/// every allocation as they were.
void ExpectEveryFailureLeavesTheTextAsItWas(
    const TextRope &text, CountingAllocator &allocator,
    const std::function<TextRope::Result(CountingAllocator &)> &operation) {
  const std::string before = Flatten(text);
  const std::size_t live = allocator.Live();
  for (std::size_t call = 1; call < 1000; ++call) {
    allocator.FailAt(call);
    auto result = operation(allocator);
    allocator.FailAt(0);
    if (result.has_value()) {
      return;
    }
    Expect(result.error() == NoMemory{});
    Expect(allocator.Live() == live);
    Expect(Flatten(text) == before);
  }
  Expect(false);
}

void TestEveryFailingAllocationLeavesTheTextAsItWas() {
  CountingAllocator allocator;
  {
    const std::string bytes = Prose(2 * kChunk + 5000, 14);
    const TextRope text = Made(bytes, allocator);
    const TextRope other = Made(Prose(3 * kChunk, 15), allocator);
    const std::string big = Prose(kChunk + 100, 16);

    ExpectEveryFailureLeavesTheTextAsItWas(
        TextRope(), allocator,
        [&](RopeAllocator &a) { return TextRope::FromBytes(bytes, a); });
    ExpectEveryFailureLeavesTheTextAsItWas(
        text, allocator, [&](RopeAllocator &a) {
          return text.Replace(kChunk + 3, kChunk + 3, "t", a);
        });
    ExpectEveryFailureLeavesTheTextAsItWas(
        text, allocator, [&](RopeAllocator &a) {
          return text.Replace(100, 3 * kChunk / 2, big, a);
        });
    ExpectEveryFailureLeavesTheTextAsItWas(
        text, allocator, [&](RopeAllocator &a) {
          return text.Replace(70, kChunk * 2, other, a);
        });
    ExpectEveryFailureLeavesTheTextAsItWas(
        text, allocator,
        [&](RopeAllocator &a) { return text.Slice(100, kChunk + 100, a); });
    ExpectEveryFailureLeavesTheTextAsItWas(
        text, allocator,
        [&](RopeAllocator &a) { return text.Replace(0, text.Size(), "", a); });
  }
  Expect(allocator.Live() == 0);
}

/// Says when it is destroyed, standing for the mapping that a text's bytes are
/// in.
class Keeper {
 public:
  explicit Keeper(bool *alive) : alive_(alive) { *alive_ = true; }
  Keeper(const Keeper &) = delete;
  Keeper &operator=(const Keeper &) = delete;
  Keeper(Keeper &&) = delete;
  Keeper &operator=(Keeper &&) = delete;
  ~Keeper() { *alive_ = false; }

 private:
  bool *alive_;
};

// Covers: text-editor R2, R10
void TestAMappedTextIsViewedNotCopiedAndKeptAliveByItsKeeper() {
  CountingAllocator allocator;
  const std::string mapped = Prose(4 * kMiB, 20);
  bool alive = false;
  std::optional<TextRope> text;
  {
    const std::shared_ptr<const void> keeper = std::make_shared<Keeper>(&alive);
    allocator.ResetCounts();
    auto made = TextRope::FromMapping(keeper, mapped, allocator);
    Expect(made.has_value());
    if (!made.has_value()) {
      return;
    }
    text = *made;
  }
  Expect(allocator.Bytes() < std::size_t{64} * 1024);
  Expect(alive);
  // Not `Holds`, whose every paragraph start scans a chunk: over 4 MiB that is
  // twenty seconds, which Mull's timeout does not allow.
  Expect(Flatten(*text) == mapped);
  Expect(text->Size() == mapped.size());
  Expect(text->Breaks() == CountBreaks(mapped));
  const char *first = nullptr;
  text->ForEachChunk(
      0, 1, [&first](std::string_view piece) { first = piece.data(); });
  Expect(first == mapped.data());

  auto edited = text->Replace(100, 110, "edited", allocator);
  Expect(edited.has_value());
  text.reset();
  Expect(alive);
  edited = std::unexpected(NoMemory{});
  Expect(!alive);
  Expect(allocator.Live() == 0);
}

// Covers: text-editor R2, R10
void TestAMappedTextOfNothingIsTheEmptyTextAndLetsGoOfItsKeeper() {
  CountingAllocator allocator;
  bool alive = false;

  auto made =
      TextRope::FromMapping(std::make_shared<Keeper>(&alive), "", allocator);

  Expect(made.has_value() && made->Size() == 0);
  Expect(!alive);
  Expect(allocator.Live() == 0);
}

// Covers: text-editor R2, R10
void TestEveryFailingAllocationOfAMappedTextLeavesNothingBehind() {
  CountingAllocator allocator;
  const std::string mapped = Prose(3 * kChunk + 5, 21);
  bool alive = false;
  {
    ExpectEveryFailureLeavesTheTextAsItWas(
        TextRope(), allocator, [&](RopeAllocator &a) {
          return TextRope::FromMapping(std::make_shared<Keeper>(&alive), mapped,
                                       a);
        });
  }
  Expect(!alive);
  Expect(allocator.Live() == 0);
}

void TestTheDefaultAllocatorHoldsATextToo() {
  auto made = TextRope::FromBytes("héllo\nthere");

  Expect(made.has_value() && made->Breaks() == 1);
  if (made.has_value()) {
    auto edited = made->Replace(0, 1, "J");
    Expect(edited.has_value() && Flatten(*edited) == "J\xC3\xA9llo\nthere");
  }
}

void TestReplacingNothingWithNothingAllocatesNothing() {
  CountingAllocator allocator;
  const TextRope text = Made("hello\nworld", allocator);
  const TextRope nothing;

  allocator.ResetCounts();
  const auto same = text.Replace(3, 3, nothing, allocator);
  Expect(same.has_value() && *same == text);
  Expect(allocator.Calls() == 0);

  const auto removed = text.Replace(2, 5, nothing, allocator);
  Expect(removed.has_value() && Holds(*removed, "he\nworld"));
  const auto empty = text.Replace(0, 99, nothing, allocator);
  Expect(empty.has_value() && empty->Size() == 0);
}

// An edit of a text that is one leaf makes one leaf, however it comes out,
// while the result holds `kLeafMax` (4 KiB) bytes at most.
void TestAnEditWithinALeafMakesOneNewLeafUpToItsLimit() {
  CountingAllocator allocator;
  const TextRope text = Made(std::string(4000, 'a'), allocator);

  std::vector<std::size_t> calls;
  for (const std::size_t inserted :
       {std::size_t{1}, std::size_t{96}, std::size_t{97}, std::size_t{200}}) {
    allocator.ResetCounts();
    const auto edited =
        text.Replace(10, 10, std::string(inserted, 'b'), allocator);
    Expect(edited.has_value() && edited->Size() == 4000 + inserted);
    calls.push_back(allocator.Calls());
  }
  // 4001 and 4096 bytes are one leaf each, the same; 4097 and more are not.
  Expect(calls.at(0) == calls.at(1));
  Expect(calls.at(2) > calls.at(1));
  Expect(calls.at(3) > calls.at(1));
  Expect(calls.at(1) <= 4);
}

void TestAnEditThatEmptiesALeafLeavesTheEmptyText() {
  CountingAllocator allocator;
  const TextRope text = Made("hello", allocator);

  const auto edited = text.Replace(0, 5, "", allocator);

  Expect(edited.has_value() && edited->Size() == 0);
}

// The pieces ForEachChunk gives for `[start, end)`.
std::vector<std::string> PiecesOf(const TextRope &text, std::size_t start,
                                  std::size_t end) {
  std::vector<std::string> pieces;
  text.ForEachChunk(start, end, [&pieces](std::string_view piece) {
    pieces.emplace_back(piece);
  });
  return pieces;
}

void TestARangeAtAChunkBoundaryGivesOnlyItsOwnNonEmptyPieces() {
  CountingAllocator allocator;
  const std::string bytes = Prose(3 * kChunk, 30);
  const TextRope text = Made(bytes, allocator);
  for (const std::size_t at : {std::size_t{4096}, kChunk - 3, kChunk,
                               kChunk + 1, 2 * kChunk - 2, 2 * kChunk}) {
    for (const std::size_t length : {std::size_t{3}, std::size_t{70}}) {
      const auto after = PiecesOf(text, at, at + length);
      const auto before = PiecesOf(text, at - length, at);
      std::string joined;
      for (const std::string &piece : after) {
        Expect(!piece.empty());
        joined += piece;
      }
      Expect(joined == bytes.substr(at, length));
      joined.clear();
      for (const std::string &piece : before) {
        Expect(!piece.empty());
        joined += piece;
      }
      Expect(joined == bytes.substr(at - length, length));
    }
  }
}

void TestARangeInsideALeafGivesTheBytesBetweenItsEnds() {
  CountingAllocator allocator;
  const std::string bytes = "0123456789";
  const TextRope text = Made(bytes, allocator);

  const auto pieces = PiecesOf(text, 3, 7);

  Expect(pieces == std::vector<std::string>{"3456"});
}

/// What a plain scan says of the lines of `bytes`: the first byte of each.
std::vector<std::size_t> LineStartsOf(std::string_view bytes) {
  std::vector<std::size_t> starts{0};
  for (std::size_t at = 0; at < bytes.size();) {
    const std::size_t length = scene::BreakLengthAt(bytes.substr(at));
    at += length == 0 ? 1 : length;
    if (length != 0) {
      starts.push_back(at);
    }
  }
  return starts;
}

/// The code points of `[start, end)` by a scan, a CR LF within it one.
std::size_t PointsOf(std::string_view bytes, std::size_t start,
                     std::size_t end) {
  std::size_t points = 0;
  for (std::size_t at = start; at < end; ++at) {
    const auto byte = static_cast<unsigned char>(bytes[at]);
    const bool continuation = (byte & 0xC0U) == 0x80U;
    const bool second_of_pair =
        byte == '\n' && at > start && bytes[at - 1] == '\r';
    points += continuation || second_of_pair ? 0U : 1U;
  }
  return points;
}

/// Whether the text's lines, the line of each byte (every `step`th), each
/// line's start and the code points of ranges agree with a scan of `bytes`.
bool LinesMatch(const TextRope &text, std::string_view bytes,
                std::size_t step = 1) {
  const std::vector<std::size_t> starts = LineStartsOf(bytes);
  bool same =
      text.Lines() == starts.size() && text.LineBreaks() == starts.size() - 1 &&
      text.LineStart(starts.size()) == bytes.size() &&
      text.CodePoints(0, bytes.size()) == PointsOf(bytes, 0, bytes.size());
  // Each call scans a leaf, so a large text's lines are sampled.
  const std::size_t line_step = starts.size() / 100 + 1;
  for (std::size_t line = 0; line < starts.size() && same; line += line_step) {
    same = text.LineStart(line) == starts.at(line);
  }
  for (std::size_t byte = 0; byte <= bytes.size() && same; byte += step) {
    const auto after = std::upper_bound(starts.begin(), starts.end(), byte);
    same = text.LineOf(byte) ==
           static_cast<std::size_t>(after - starts.begin()) - 1;
    const std::size_t end = std::min(bytes.size(), byte + 7 * step + 3);
    same = same && text.CodePoints(byte, end) == PointsOf(bytes, byte, end);
  }
  return same;
}

// Covers: toolkit-polish R44
void TestTheEmptyTextHasOneEmptyLine() {
  const TextRope empty;

  Expect(empty.Lines() == 1);
  Expect(empty.LineBreaks() == 0);
  Expect(empty.LineStart(0) == 0);
  Expect(empty.LineStart(3) == 0);
  Expect(empty.LineOf(5) == 0);
  Expect(empty.CodePoints(0, 9) == 0);
}

// Covers: toolkit-polish R44
void TestEveryKindOfBreakEndsALineAndACrLfIsOne() {
  CountingAllocator allocator;
  const std::string bytes =
      "a\nb\rc\r\nd\vf\fg\xC2\x85h\xE2\x80\xA8i\xE2\x80\xA9j\n\r";
  const TextRope text = Made(bytes, allocator);

  Expect(text.Lines() == 11);
  Expect(text.LineStart(1) == 2);
  Expect(text.LineStart(3) == 7);
  Expect(text.LineStart(6) == 14);
  Expect(text.LineStart(7) == 18);
  Expect(text.LineStart(8) == 22);
  Expect(text.LineStart(11) == bytes.size());
  Expect(LinesMatch(text, bytes));
  Expect(LinesMatch(Made("\r\n", allocator), "\r\n"));
  Expect(Made("\r\n", allocator).Lines() == 2);
  Expect(Made("\n\r", allocator).Lines() == 3);
}

// Covers: toolkit-polish R44
void TestAByteInsideACrLfIsOnTheLineOfItsCr() {
  CountingAllocator allocator;
  const TextRope text = Made("ab\r\ncd", allocator);

  Expect(text.LineOf(2) == 0);
  Expect(text.LineOf(3) == 0);
  Expect(text.LineOf(4) == 1);
  Expect(text.CodePoints(2, 4) == 1);
  Expect(text.CodePoints(3, 4) == 1);
  Expect(text.CodePoints(2, 3) == 1);
}

// Covers: toolkit-polish R44
void TestACrLfAcrossAChunkJoinIsCountedOnce() {
  CountingAllocator allocator;
  std::string bytes(kChunk - 1, 'a');
  bytes += "\r\nbb\n";
  const TextRope text = Made(bytes, allocator);

  Expect(text.Lines() == 3);
  Expect(text.LineStart(1) == kChunk + 1);
  Expect(LinesMatch(text, bytes, 997));

  // The same pair met by a join of two texts, and cut by a slice.
  const TextRope left = Made(std::string(10, 'x') + "\r", allocator);
  const TextRope right = Made("\ny", allocator);
  const auto joined = left.Replace(left.Size(), left.Size(), right, allocator);
  Expect(joined.has_value() && joined->Lines() == 2);
  Expect(joined.has_value() && joined->LineStart(1) == 12);
  const auto cut = joined.has_value() ? joined->Slice(0, 11, allocator)
                                      : TextRope::Result(TextRope());
  Expect(cut.has_value() && cut->Lines() == 2);
  const auto rest = joined.has_value() ? joined->Slice(11, 13, allocator)
                                       : TextRope::Result(TextRope());
  Expect(rest.has_value() && rest->Lines() == 2);
}

/// A text of about `size` bytes of every line break, whole and in parts.
std::string Broken(std::size_t size, std::uint64_t seed) {
  static const std::vector<std::string> kPieces = {
      "ab",           "\n",           "\r",       "\r\n",
      "\v",           "\f",           "\xC2\x85", "\xE2\x80\xA8",
      "\xE2\x80\xA9", "\xE2\x80\xA7", "\xC3\xA9", "\xF0\x9F\x98\x80",
      "\xE6\x97\xA5"};
  Numbers source(seed);
  std::string text;
  while (text.size() < size) {
    text += kPieces[source.Below(kPieces.size())];
  }
  return text;
}

// Covers: toolkit-polish R44
void TestLineSumsAreTheScansAfterRandomEditsAtAnySize() {
  CountingAllocator allocator;
  for (const std::size_t size :
       {std::size_t{40}, std::size_t{9000}, 2 * kChunk + 77}) {
    std::string bytes = Broken(size, size);
    TextRope text = Made(bytes, allocator);
    Numbers source(size + 1);
    for (std::size_t edit = 0; edit < 60; ++edit) {
      std::size_t start = source.Below(bytes.size() + 1);
      while (start < bytes.size() &&
             (static_cast<unsigned char>(bytes[start]) & 0xC0U) == 0x80U) {
        ++start;
      }
      std::size_t end = std::min(bytes.size(), start + source.Below(40));
      while (end < bytes.size() &&
             (static_cast<unsigned char>(bytes[end]) & 0xC0U) == 0x80U) {
        ++end;
      }
      const std::string inserted = Broken(source.Below(20), edit);
      text = ReplacedOk(text, start, end, inserted, allocator);
      bytes.replace(start, end - start, inserted);
      Expect(Flatten(text) == bytes);
      Expect(LinesMatch(text, bytes, bytes.size() / 200 + 1));
    }
  }
}

// Covers: toolkit-polish R44
void TestSlicesAndJoinsOfAnyCutKeepTheLineSums() {
  CountingAllocator allocator;
  const std::string bytes = Broken(3 * kChunk, 5);
  const TextRope text = Made(bytes, allocator);
  Numbers source(8);

  for (std::size_t round = 0; round < 12; ++round) {
    std::size_t start = source.Below(bytes.size());
    std::size_t end = start + source.Below(bytes.size() - start);
    while (start > 0 &&
           (static_cast<unsigned char>(bytes[start]) & 0xC0U) == 0x80U) {
      --start;
    }
    while (end < bytes.size() &&
           (static_cast<unsigned char>(bytes[end]) & 0xC0U) == 0x80U) {
      ++end;
    }
    const auto slice = text.Slice(start, end, allocator);
    Expect(slice.has_value());
    if (slice.has_value()) {
      Expect(LinesMatch(*slice, bytes.substr(start, end - start), 4099));
      const auto again = slice->Replace(0, 0, *slice, allocator);
      Expect(again.has_value());
      if (again.has_value()) {
        const std::string twice = bytes.substr(start, end - start);
        Expect(LinesMatch(*again, twice + twice, 4099));
      }
    }
  }
}

// Covers: toolkit-polish R44
void TestEveryFailingAllocationLeavesTheLineSumsAsTheyWere() {
  CountingAllocator allocator;
  const std::string bytes = Broken(2 * kChunk + 5000, 3);
  const TextRope text = Made(bytes, allocator);
  const std::string inserted = "x\r\ny\n";
  std::string expected = bytes;
  expected.replace(kChunk - 1, 9, inserted);

  for (std::size_t call = 1; call < 1000; ++call) {
    allocator.FailAt(call);
    const auto result =
        text.Replace(kChunk - 1, kChunk + 8, inserted, allocator);
    allocator.FailAt(0);
    if (result.has_value()) {
      Expect(LinesMatch(*result, expected, 1999));
      return;
    }
    Expect(LinesMatch(text, bytes, 1999));
  }
  Expect(false);
}

}  // namespace

int main() {
  TestTheEmptyTextHoldsNothing();
  TestATextCopiedInHoldsItsBytesInChunksThatStartAtCharacters();
  TestAByteIsReadWhereverItLiesAcrossTheChunks();
  TestNothingCopiedInIsTheEmptyText();
  TestAReplacementAtEveryPlaceIsTheStringsAndLeavesTheTextAsItWas();
  TestReplacementsAcrossChunksAreTheStrings();
  TestRandomEditsKeepTheTextTheStrings();
  TestTypingOneByteAtATimeAndDeletingItBackIsTheString();
  TestAnEditLeavesTheTextItEditedAsItWas();
  TestAReplacementOutOfRangeIsClamped();
  TestAnEditCostsFewAllocationsHoweverLargeTheText();
  TestAnInsertedTextIsSharedNotCopied();
  TestASliceIsTheStringsAndSharesWhatItCan();
  TestParagraphsAreFoundBySummaries();
  TestATextEndingInABreakHasALastEmptyParagraph();
  TestParagraphsOfALargeTextAreTheStrings();
  TestBreaksAreCountedAtEverySizeAndPlace();
  TestTextsAreEqualByTheirBytesWhateverTheirShape();
  TestTwoTextsOfTheSameSizeAndBreaksDifferByOneByte();
  TestEqualityReadsNoNodeTheTwoTextsShare();
  TestEveryFailingAllocationLeavesTheTextAsItWas();
  TestAMappedTextIsViewedNotCopiedAndKeptAliveByItsKeeper();
  TestAMappedTextOfNothingIsTheEmptyTextAndLetsGoOfItsKeeper();
  TestEveryFailingAllocationOfAMappedTextLeavesNothingBehind();
  TestTheDefaultAllocatorHoldsATextToo();
  TestReplacingNothingWithNothingAllocatesNothing();
  TestAnEditWithinALeafMakesOneNewLeafUpToItsLimit();
  TestAnEditThatEmptiesALeafLeavesTheEmptyText();
  TestARangeAtAChunkBoundaryGivesOnlyItsOwnNonEmptyPieces();
  TestARangeInsideALeafGivesTheBytesBetweenItsEnds();
  TestTheEmptyTextHasOneEmptyLine();
  TestEveryKindOfBreakEndsALineAndACrLfIsOne();
  TestAByteInsideACrLfIsOnTheLineOfItsCr();
  TestACrLfAcrossAChunkJoinIsCountedOnce();
  TestLineSumsAreTheScansAfterRandomEditsAtAnySize();
  TestSlicesAndJoinsOfAnyCutKeepTheLineSums();
  TestEveryFailingAllocationLeavesTheLineSumsAsTheyWere();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
