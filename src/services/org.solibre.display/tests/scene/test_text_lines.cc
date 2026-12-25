// Covers: toolkit-polish R44
//
// The one line break rule: which bytes at the start or the end of a text are
// a line break, and how long it is.
#include "scene/text_lines.h"

#include <cstddef>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The lengths are the Unicode line break lengths.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace scene = solibre::display::scene;
using solibre::testing::Expect;

void TestEachSingleByteBreakIsOneByte() {
  for (const std::string_view text : {"\n", "\v", "\f", "\r"}) {
    Expect(scene::BreakLengthAt(text) == 1);
    Expect(scene::TerminatorLength(text) == 1);
  }
}

void TestACarriageReturnLineFeedIsOneBreakOfTwoBytes() {
  Expect(scene::BreakLengthAt("\r\nx") == 2);
  Expect(scene::TerminatorLength("x\r\n") == 2);
  Expect(scene::BreakLengthAt("\rx") == 1);
  Expect(scene::TerminatorLength("\n\r") == 1);
}

void TestNextLineIsTwoBytesAndTheSeparatorsAreThree() {
  Expect(scene::BreakLengthAt("\xC2\x85y") == 2);
  Expect(scene::TerminatorLength("y\xC2\x85") == 2);
  Expect(scene::BreakLengthAt("\xE2\x80\xA8y") == 3);
  Expect(scene::BreakLengthAt("\xE2\x80\xA9y") == 3);
  Expect(scene::TerminatorLength("y\xE2\x80\xA8") == 3);
  Expect(scene::TerminatorLength("y\xE2\x80\xA9") == 3);
}

void TestOtherBytesAreNoBreak() {
  Expect(scene::BreakLengthAt("") == 0);
  Expect(scene::TerminatorLength("") == 0);
  Expect(scene::BreakLengthAt("abc") == 0);
  Expect(scene::TerminatorLength("a\nb") == 0);
  // U+2027 shares the lead bytes of LS and PS, and U+00C2 those of NEL.
  Expect(scene::BreakLengthAt("\xE2\x80\xA7") == 0);
  Expect(scene::BreakLengthAt("\xC2\x84") == 0);
  Expect(scene::TerminatorLength("\xE2\x80") == 0);
}

}  // namespace

int main() {
  TestEachSingleByteBreakIsOneByte();
  TestACarriageReturnLineFeedIsOneBreakOfTwoBytes();
  TestNextLineIsTwoBytesAndTheSeparatorsAreThree();
  TestOtherBytesAreNoBreak();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
