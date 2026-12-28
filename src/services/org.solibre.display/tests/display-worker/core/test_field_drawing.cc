// Covers: file-tracking R45
//
// What the worker draws a single-line field with when the app is gone: the
// caret and selection it was given, its blink, and the sideways scroll that
// keeps the caret in the box.
#include "core/field_drawing.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "rule_unicode.h"
#include "scene/text_layout.h"

// The numbers are the fake shaper's: 10 pixels for each code point, so that
// "abcdefghij" is 100 pixels wide.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test names the symbols it uses)
using solibre::display::FieldDrawing;
using solibre::display::TextLayout;
using solibre::display::TextLayouter;
using solibre::display::TextSpec;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::RuleUnicode;
using solibre::testing::Expect;
// jscpd:ignore-end

constexpr std::int64_t kMs = 1000;
constexpr std::int64_t kSecond = 1000 * kMs;

// A text laid out over the fakes, as the worker lays a field's.
class Rig {
 public:
  Rig() : layouter_(shaper_, unicode_, 1) {}

  [[nodiscard]] std::shared_ptr<const TextLayout> Lay(std::string_view text) {
    TextSpec spec;
    spec.text = text;
    return layouter_.Lay(spec, std::numeric_limits<double>::infinity());
  }

 private:
  FakeShaper shaper_;
  RuleUnicode unicode_;
  TextLayouter layouter_;
};

void TestTheCaretAndSelectionAreThoseTheAppGave() {
  FieldDrawing drawing(5);
  Expect(drawing.Caret() == 5);
  Expect(!drawing.Selection().has_value());
  drawing.Select(8, 2);
  Expect(drawing.Caret() == 8);
  Expect((drawing.Selection() == std::pair<std::size_t, std::size_t>{2, 8}));
  drawing.Select(2, 8);
  Expect(drawing.Caret() == 2);
  Expect((drawing.Selection() == std::pair<std::size_t, std::size_t>{2, 8}));
  drawing.Select(4, 4);
  Expect(!drawing.Selection().has_value());
}

void TestATextTheAppSetPutsTheCaretAtItsEndWithNothingSelected() {
  FieldDrawing drawing(5);
  drawing.Select(1, 3);
  drawing.TextSet(7);
  Expect(drawing.Caret() == 7);
  Expect(!drawing.Selection().has_value());
}

void TestSettleKeepsACaretOnABoundaryAndClampsOneThatIsNot() {
  Rig rig;
  FieldDrawing drawing(3);
  drawing.Select(3, 1);
  drawing.Settle(*rig.Lay("abcd"));
  Expect(drawing.Caret() == 3);
  Expect((drawing.Selection() == std::pair<std::size_t, std::size_t>{1, 3}));
  drawing.Settle(*rig.Lay("ab"));
  Expect(drawing.Caret() == 2);
  Expect((drawing.Selection() == std::pair<std::size_t, std::size_t>{1, 2}));
}

void TestTheScrollMovesTheLeastThatKeepsTheCaretInsideTheBox() {
  // Ten letters of 10 pixels in a box of 50.
  Rig rig;
  const auto layout = rig.Lay("abcdefghij");
  FieldDrawing drawing(0);
  Expect(drawing.Scroll(*layout, 50) == 0);
  drawing.Select(10, 10);
  Expect(drawing.Scroll(*layout, 50) == 50);
  // Left of the box: the caret's x is the new scroll.
  drawing.Select(2, 2);
  Expect(drawing.Scroll(*layout, 50) == 20);
  // Inside the box: no change.
  drawing.Select(5, 5);
  Expect(drawing.Scroll(*layout, 50) == 20);
  drawing.Select(7, 7);
  Expect(drawing.Scroll(*layout, 50) == 20);
  drawing.Select(8, 8);
  Expect(drawing.Scroll(*layout, 50) == 30);
}

void TestTheScrollNeverLeavesAGapWhenTheTextShrinksOrFits() {
  Rig rig;
  FieldDrawing drawing(10);
  Expect(drawing.Scroll(*rig.Lay("abcdefghij"), 50) == 50);
  drawing.Select(4, 4);
  const auto shrunk = rig.Lay("abcd");
  Expect(drawing.Scroll(*shrunk, 50) == 0);
  Expect(drawing.Scroll(*shrunk, 500) == 0);
}

void TestTheCaretBlinksAsAnAreasDoes() {
  FieldDrawing drawing;
  drawing.TakeFocus(2 * kSecond);
  Expect(drawing.CaretShown(2 * kSecond, true));
  Expect(!drawing.CaretShown(2 * kSecond + 500 * kMs, true));
  Expect(!drawing.CaretShown(2 * kSecond, false));
  Expect(drawing.NextBlink(2 * kSecond, true) == 2 * kSecond + 500 * kMs);
  drawing.Touch(3 * kSecond);
  Expect(drawing.CaretShown(13 * kSecond, true));
  Expect(!drawing.NextBlink(13 * kSecond, true).has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheCaretAndSelectionAreThoseTheAppGave();
  TestATextTheAppSetPutsTheCaretAtItsEndWithNothingSelected();
  TestSettleKeepsACaretOnABoundaryAndClampsOneThatIsNot();
  TestTheScrollMovesTheLeastThatKeepsTheCaretInsideTheBox();
  TestTheScrollNeverLeavesAGapWhenTheTextShrinksOrFits();
  TestTheCaretBlinksAsAnAreasDoes();
  return check_status();
}
