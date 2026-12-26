// Covers: file-tracking R39, R45
//
// The text the worker draws for a field or an area: what the app sends is
// applied (a field's whole text, an area's whole text, a change by `after`, a
// caret move); what can't be true of the text is a protocol error; the caret
// is revealed by the least scroll; and a press is a paragraph's start and the
// point within it.
#include "display-worker/core/drawn_text.h"

#include <cstddef>
#include <string>
#include <string_view>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "rule_unicode.h"
#include "scene/area_layout.h"
#include "scene/area_layout_lines.h"
#include "scene/text_layout.h"
#include "scene/text_rope.h"

// The numbers are the fake shaper's: 10 pixels for each code point and a line
// of 16.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AreaLayout;
using solibre::display::AreaLayoutLines;
using solibre::display::DrawnText;
using solibre::display::TextLayouter;
using solibre::display::scene::TextRope;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::kSampleBodyId;
using solibre::display::testing::RuleUnicode;
using solibre::testing::Expect;
using Outcome = DrawnText::Outcome;

TextRope Rope(std::string_view text) {
  auto made = TextRope::FromBytes(text);
  Expect(made.has_value());
  return made.value_or(TextRope());
}

bool Is(const DrawnText::Result &result, Outcome outcome) {
  return result.has_value() && *result == outcome;
}

void TestAFieldTextIsHeldWithItsCaretAndAnchor() {
  DrawnText drawn;
  Expect(Is(drawn.SetFieldText("héllo", 3, 1), Outcome::kApplied));
  Expect(drawn.Text() == Rope("héllo"));
  Expect(drawn.Caret() == 3 && drawn.Anchor() == 1);
}

void TestAFieldTextOver1024BytesOrNotUtf8IsAProblem() {
  DrawnText drawn;
  Expect(
      Is(drawn.SetFieldText(std::string(1024, 'a'), 0, 0), Outcome::kApplied));
  Expect(!drawn.SetFieldText(std::string(1025, 'a'), 0, 0).has_value());
  Expect(!drawn.SetFieldText("\xff\xfe", 0, 0).has_value());
  Expect(drawn.Text().Size() == 1024);
}

void TestACaretPastTheEndOrOffABoundaryIsAProblem() {
  DrawnText drawn;
  Expect(!drawn.SetFieldText("abc", 4, 0).has_value());
  Expect(!drawn.SetFieldText("abc", 0, 4).has_value());
  // 'é' is two bytes: 2 is inside it.
  Expect(!drawn.SetFieldText("aéb", 2, 2).has_value());
  Expect(Is(drawn.SetFieldText("aéb", 3, 1), Outcome::kApplied));
  Expect(Is(drawn.SetFieldText("", 0, 0), Outcome::kApplied));
}

void TestAnAreasWholeTextIsHeldWithItsSerial() {
  DrawnText drawn;
  Expect(Is(drawn.SetAreaText(Rope("one\ntwo"), 5), Outcome::kApplied));
  Expect(drawn.Text() == Rope("one\ntwo") && drawn.Serial() == 5);
  Expect(drawn.Caret() == 7 && drawn.Anchor() == 7);
}

void TestAChangeMadeOnTheTextAppliedLastIsApplied() {
  DrawnText drawn;
  Expect(Is(drawn.SetAreaText(Rope("hello world"), 1), Outcome::kApplied));
  Expect(Is(drawn.ChangeAreaText(2, 1, 0, 5, "bye", 3, 3), Outcome::kApplied));
  Expect(drawn.Text() == Rope("bye world") && drawn.Serial() == 2);
  Expect(drawn.Caret() == 3 && drawn.Anchor() == 3);
}

void TestAChangeMadeOnAnotherTextIsIgnored() {
  DrawnText drawn;
  Expect(Is(drawn.SetAreaText(Rope("hello"), 1), Outcome::kApplied));
  Expect(Is(drawn.ChangeAreaText(4, 3, 0, 1, "j", 1, 1), Outcome::kIgnored));
  Expect(drawn.Text() == Rope("hello") && drawn.Serial() == 1);
}

void TestARangeOutsideTheTextIsAProblemAndTheTextIsAsItWas() {
  DrawnText drawn;
  Expect(Is(drawn.SetAreaText(Rope("hello"), 1), Outcome::kApplied));
  Expect(!drawn.ChangeAreaText(2, 1, 3, 6, "", 0, 0).has_value());
  Expect(!drawn.ChangeAreaText(2, 1, 4, 3, "", 0, 0).has_value());
  Expect(drawn.Text() == Rope("hello") && drawn.Serial() == 1);
}

void TestTheCaretOfAChangeIsCheckedAgainstTheTextAfterIt() {
  DrawnText drawn;
  Expect(Is(drawn.SetAreaText(Rope("hello"), 1), Outcome::kApplied));
  // After the change the text is "hi", so a caret at 4 is past its end.
  Expect(!drawn.ChangeAreaText(2, 1, 0, 5, "hi", 4, 4).has_value());
  Expect(drawn.Text() == Rope("hello"));
  Expect(Is(drawn.ChangeAreaText(2, 1, 0, 5, "hi", 2, 0), Outcome::kApplied));
}

void TestACaretMoveAloneChecksTheCaretAndTheAnchor() {
  DrawnText drawn;
  Expect(Is(drawn.SetAreaText(Rope("aéb"), 1), Outcome::kApplied));
  Expect(Is(drawn.SetCaret(3, 0), Outcome::kApplied));
  Expect(drawn.Caret() == 3 && drawn.Anchor() == 0);
  Expect(!drawn.SetCaret(2, 0).has_value());
  Expect(!drawn.SetCaret(0, 5).has_value());
  Expect(drawn.Caret() == 3);
}

// A layout over the fakes, 100 pixels wide.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the cases read.
struct Layout {
  explicit Layout(std::string_view text)
      : layouter(shaper, unicode, 1),
        area(layouter, unicode, kSampleBodyId, 100),
        rope(Rope(text)) {}
  FakeShaper shaper;
  RuleUnicode unicode;
  TextLayouter layouter;
  AreaLayout area;
  TextRope rope;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestTheCaretIsRevealedByTheLeastScroll() {
  Layout l("aaaa bbbb cccc\nxy");
  AreaLayoutLines lines(l.area, l.rope);
  // The caret at byte 15 is on the third line, whose bottom is `bottom`.
  const auto third = lines.PlaceOf(15);
  const double bottom = third.top + third.height;
  Expect(DrawnText::RevealedTop(lines, 15, 0, bottom) == 0);
  Expect(DrawnText::RevealedTop(lines, 15, 0, bottom - 10) == 10);
  Expect(DrawnText::RevealedTop(lines, 0, 20, 32) == 0);
  Expect(DrawnText::RevealedTop(lines, 15, 0, bottom + 50) == 0);
}

void TestAPressIsTheParagraphsStartAndThePointWithinIt() {
  Layout l("aaaa bbbb cccc\nxy");
  // The first paragraph holds two lines, 0 to 32; the second starts at 15.
  auto place = DrawnText::PlaceOfPress(l.area, l.rope, {24, 20});
  Expect(place.paragraph == 0 && place.x == 24 && place.y == 20);
  AreaLayoutLines lines(l.area, l.rope);
  const double second = lines.PlaceOf(15).top;
  place = DrawnText::PlaceOfPress(l.area, l.rope, {5, second + 3});
  Expect(place.paragraph == 15 && place.x == 5 && place.y == 3);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAFieldTextIsHeldWithItsCaretAndAnchor();
  TestAFieldTextOver1024BytesOrNotUtf8IsAProblem();
  TestACaretPastTheEndOrOffABoundaryIsAProblem();
  TestAnAreasWholeTextIsHeldWithItsSerial();
  TestAChangeMadeOnTheTextAppliedLastIsApplied();
  TestAChangeMadeOnAnotherTextIsIgnored();
  TestARangeOutsideTheTextIsAProblemAndTheTextIsAsItWas();
  TestTheCaretOfAChangeIsCheckedAgainstTheTextAfterIt();
  TestACaretMoveAloneChecksTheCaretAndTheAnchor();
  TestTheCaretIsRevealedByTheLeastScroll();
  TestAPressIsTheParagraphsStartAndThePointWithinIt();
  return check_status();
}
