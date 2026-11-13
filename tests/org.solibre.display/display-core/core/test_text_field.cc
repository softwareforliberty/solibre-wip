// Covers: display-core R23
//
// The field's text: what a key press may append, the 64 code point limit,
// and BackSpace over UTF-8.
#include "core/text_field.h"

#include <cstddef>
#include <string>

#include "../../../support/check.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::TextField;

void TestPrintableTextIsAppended() {
  TextField field;
  CHECK(field.Append("a"));
  CHECK(field.Append("b c"));
  CHECK(field.Text() == "ab c");
}

void TestMultiByteCodePointsAreAppendedWhole() {
  TextField field;
  CHECK(field.Append("\xC3\xA9"));          // U+00E9
  CHECK(field.Append("\xE2\x82\xAC"));      // U+20AC
  CHECK(field.Append("\xF0\x9F\x98\x80"));  // U+1F600
  CHECK(field.Text() == "\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80");
}

void TestEmptyTextChangesNothing() {
  TextField field;
  CHECK(!field.Append(""));
  CHECK(field.Text().empty());
}

void TestAControlCodePointRefusesTheWholeText() {
  TextField field;
  CHECK(!field.Append("\x1F"));
  CHECK(!field.Append("\n"));
  CHECK(!field.Append("\t"));
  CHECK(!field.Append("\x7F"));
  CHECK(!field.Append("a\x01"));
  CHECK(!field.Append("\xC2\x80"));  // U+0080
  CHECK(!field.Append("\xC2\x9F"));  // U+009F
  CHECK(field.Text().empty());
}

void TestTheEdgesOfTheControlRangesArePrintable() {
  TextField field;
  CHECK(field.Append(" "));         // U+0020
  CHECK(field.Append("~"));         // U+007E
  CHECK(field.Append("\xC2\xA0"));  // U+00A0
  CHECK(field.Text().size() == 4);
}

void TestTextThatIsNotUtf8IsRefused() {
  TextField field;
  for (const char *text : {"\x80",              // a continuation byte alone
                           "\xFF",              // never valid
                           "\xC3",              // cut short
                           "\xC3\x28",          // bad continuation
                           "\xE2\x82",          // cut short
                           "\xC0\xAF",          // overlong
                           "\xE0\x80\xAF",      // overlong
                           "\xED\xA0\x80",      // a surrogate
                           "\xF4\x90\x80\x80",  // above U+10FFFF
                           "\xF8\x88\x80\x80\x80"}) {
    CHECK(!field.Append(text));
  }
  CHECK(field.Text().empty());
}

void TestTextBeyondSixtyFourCodePointsIsDropped() {
  TextField field;
  CHECK(field.Append(std::string(60, 'a')));
  CHECK(field.Append("bcdefgh"));
  CHECK(field.Text() == std::string(60, 'a') + "bcde");
  CHECK(!field.Append("x"));
  CHECK(field.Text().size() == 64);
}

void TestTheLimitCountsCodePointsNotBytes() {
  TextField field;
  for (int i = 0; i < 70; ++i) {
    field.Append("\xE2\x82\xAC");
  }
  CHECK(field.Text().size() == std::size_t{64} * 3);
}

void TestBackspaceRemovesTheLastCodePoint() {
  TextField field;
  CHECK(!field.Backspace());
  field.Append("a\xC3\xA9");
  CHECK(field.Backspace());
  CHECK(field.Text() == "a");
  field.Append("\xF0\x9F\x98\x80");
  CHECK(field.Backspace());
  CHECK(field.Text() == "a");
  CHECK(field.Backspace());
  CHECK(field.Text().empty());
  CHECK(!field.Backspace());
}

void TestBackspaceFreesRoomUnderTheLimit() {
  TextField field;
  field.Append(std::string(70, 'a'));
  CHECK(field.Backspace());
  CHECK(field.Append("zz"));
  CHECK(field.Text() == std::string(63, 'a') + "z");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestPrintableTextIsAppended();
  TestMultiByteCodePointsAreAppendedWhole();
  TestEmptyTextChangesNothing();
  TestAControlCodePointRefusesTheWholeText();
  TestTheEdgesOfTheControlRangesArePrintable();
  TestTextThatIsNotUtf8IsRefused();
  TestTextBeyondSixtyFourCodePointsIsDropped();
  TestTheLimitCountsCodePointsNotBytes();
  TestBackspaceRemovesTheLastCodePoint();
  TestBackspaceFreesRoomUnderTheLimit();
  return check_status();
}
