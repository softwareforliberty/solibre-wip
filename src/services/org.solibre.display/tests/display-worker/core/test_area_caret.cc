// Covers: toolkit-polish R44
//
// The caret report's units: the line and column from 1, the selection in code
// points with a CR LF counting one, and the line count, for tabs, CR LF, a
// combining mark, a final break and an empty text.
#include "core/area_caret.h"

#include <cstddef>
#include <string>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "scene/text_rope.h"

// The offsets are the cases' bytes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::CaretOf;
using solibre::display::CaretReport;
using solibre::display::scene::TextRope;
using solibre::testing::Expect;

TextRope Made(const std::string &bytes) {
  auto made = TextRope::FromBytes(bytes);
  Expect(made.has_value());
  return made.has_value() ? *made : TextRope();
}

void TestAnEmptyTextIsLineOneColumnOneOfOneLine() {
  const TextRope text = Made("");
  Expect(CaretOf(text, 0, 0) == (CaretReport{1, 1, 0, 1}));
}

void TestTheColumnCountsCodePointsAndATabAsOne() {
  const TextRope text = Made("ab\tc\nxy");
  Expect(CaretOf(text, 0, 0) == (CaretReport{1, 1, 0, 2}));
  Expect(CaretOf(text, 3, 3) == (CaretReport{1, 4, 0, 2}));
  Expect(CaretOf(text, 6, 6) == (CaretReport{2, 2, 0, 2}));
}

void TestACrLfIsOneBreakAndOneSelectedPoint() {
  const TextRope text = Made("a\r\nb\r\nc");
  Expect(CaretOf(text, 3, 3) == (CaretReport{2, 1, 0, 3}));
  Expect(CaretOf(text, 6, 1) == (CaretReport{3, 1, 3, 3}));
}

void TestACombiningMarkIsItsOwnCodePoint() {
  // "e" and U+0301, then "x".
  const TextRope text = Made("e\xCC\x81x");
  Expect(CaretOf(text, 3, 3) == (CaretReport{1, 3, 0, 1}));
}

void TestTheSelectionIsTheSameWhicheverEndIsTheCaret() {
  const TextRope text = Made("hello world");
  Expect(CaretOf(text, 2, 7).selected == 5);
  Expect(CaretOf(text, 7, 2).selected == 5);
}

void TestAFinalBreakStartsAnEmptyLastLine() {
  const TextRope text = Made("ab\n");
  Expect(CaretOf(text, 3, 3) == (CaretReport{2, 1, 0, 2}));
}

void TestOffsetsPastTheEndAreTheEnd() {
  const TextRope text = Made("ab");
  Expect(CaretOf(text, 99, 99) == (CaretReport{1, 3, 0, 1}));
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
  return check_status();
}
