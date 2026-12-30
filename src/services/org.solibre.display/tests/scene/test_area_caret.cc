// Covers: toolkit-polish R44
//
// The caret report's units: the line and column from 1, the selection in code
// points with a CR LF counting one, and the line count, for tabs, CR LF, a
// combining mark, a final break and an empty text.
#include "scene/area_caret.h"

#include <cstddef>
#include <string>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "paged_allocator.h"
#include "scene/text_rope.h"

// The offsets are the cases' bytes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::CaretOf;
using solibre::display::CaretReport;
using solibre::display::scene::PagedAllocator;
using solibre::display::scene::TextRope;
using solibre::testing::Expect;

TextRope Made(const std::string &bytes) {
  auto made = TextRope::FromBytes(bytes);
  Expect(made.has_value());
  return made.has_value() ? *made : TextRope();
}

void TestAnEmptyTextIsLineOneColumnOneOfOneLine() {
  const TextRope text = Made("");
  Expect(CaretOf(text, 0, 0) ==
         (CaretReport{.line = 1, .column = 1, .selected = 0, .lines = 1}));
}

void TestTheColumnCountsCodePointsAndATabAsOne() {
  const TextRope text = Made("ab\tc\nxy");
  Expect(CaretOf(text, 0, 0) ==
         (CaretReport{.line = 1, .column = 1, .selected = 0, .lines = 2}));
  Expect(CaretOf(text, 3, 3) ==
         (CaretReport{.line = 1, .column = 4, .selected = 0, .lines = 2}));
  Expect(CaretOf(text, 6, 6) ==
         (CaretReport{.line = 2, .column = 2, .selected = 0, .lines = 2}));
}

void TestACrLfIsOneBreakAndOneSelectedPoint() {
  const TextRope text = Made("a\r\nb\r\nc");
  Expect(CaretOf(text, 3, 3) ==
         (CaretReport{.line = 2, .column = 1, .selected = 0, .lines = 3}));
  Expect(CaretOf(text, 6, 1) ==
         (CaretReport{.line = 3, .column = 1, .selected = 3, .lines = 3}));
}

void TestACombiningMarkIsItsOwnCodePoint() {
  // "e" and U+0301, then "x".
  const TextRope text = Made("e\xCC\x81x");
  Expect(CaretOf(text, 3, 3) ==
         (CaretReport{.line = 1, .column = 3, .selected = 0, .lines = 1}));
}

void TestTheSelectionIsTheSameWhicheverEndIsTheCaret() {
  const TextRope text = Made("hello world");
  Expect(CaretOf(text, 2, 7).selected == 5);
  Expect(CaretOf(text, 7, 2).selected == 5);
}

void TestAFinalBreakStartsAnEmptyLastLine() {
  const TextRope text = Made("ab\n");
  Expect(CaretOf(text, 3, 3) ==
         (CaretReport{.line = 2, .column = 1, .selected = 0, .lines = 2}));
}

void TestOffsetsPastTheEndAreTheEnd() {
  const TextRope text = Made("ab");
  Expect(CaretOf(text, 99, 99) ==
         (CaretReport{.line = 1, .column = 3, .selected = 0, .lines = 1}));
}

/// Where `text`'s byte `at` is held in memory.
const void *HeldAt(const TextRope &text, std::size_t at) {
  const void *held = nullptr;
  text.ForEachChunk(at, at + 1,
                    [&held](std::string_view piece) { held = piece.data(); });
  return held;
}

/// The report for the caret in the middle of a text of `size` bytes in lines
/// of 10, with every part of the text unreadable but the parts around the
/// caret and its line's start: a read of any other part ends the test.
CaretReport ReportWithOnlyTheCaretsPartsReadable(std::size_t size) {
  PagedAllocator allocator;
  std::string bytes;
  while (bytes.size() < size) {
    bytes += "abcdefghi\n";
  }
  auto made = TextRope::FromBytes(bytes, allocator);
  Expect(made.has_value());
  const TextRope text = made.has_value() ? *made : TextRope();
  const std::size_t caret = (size / 20 * 10) + 4;
  const std::size_t line_start = caret - 4;
  allocator.ProtectAllBut({HeldAt(text, caret - 5), HeldAt(text, caret),
                           HeldAt(text, caret + 1), HeldAt(text, line_start)});
  const CaretReport report = CaretOf(text, caret, caret);
  allocator.UnprotectAll();
  return report;
}

void TestTheSameBytesAreReadInA1MiBAnd128MiBText() {
  constexpr std::size_t kMiB = std::size_t{1} << 20;
  const CaretReport small = ReportWithOnlyTheCaretsPartsReadable(kMiB);
  const CaretReport large = ReportWithOnlyTheCaretsPartsReadable(128 * kMiB);
  Expect(small.column == 5);
  Expect(large.column == 5);
  Expect(small.line == (kMiB / 20) + 1);
  Expect(large.line == (128 * kMiB / 20) + 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnEmptyTextIsLineOneColumnOneOfOneLine();
  TestTheColumnCountsCodePointsAndATabAsOne();
  TestACrLfIsOneBreakAndOneSelectedPoint();
  TestACombiningMarkIsItsOwnCodePoint();
  TestTheSelectionIsTheSameWhicheverEndIsTheCaret();
  TestAFinalBreakStartsAnEmptyLastLine();
  TestOffsetsPastTheEndAreTheEnd();
  TestTheSameBytesAreReadInA1MiBAnd128MiBText();
  return check_status();
}
