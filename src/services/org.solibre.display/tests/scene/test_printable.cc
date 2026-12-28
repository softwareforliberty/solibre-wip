// Covers: toolkit-demo R30
//
// Which text a text control takes: well-formed UTF-8 with no control code
// point, and the number of code points it holds.
#include "scene/printable.h"

#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

using solibre::display::CodePoints;
using solibre::display::IsPrintable;
using solibre::display::StartsCodePoint;
using solibre::testing::Expect;

namespace {

void TestPrintableTextAndCodePointsFollowDisplayCoresRule() {
  Expect(IsPrintable("a"));
  Expect(IsPrintable("é€😀"));
  Expect(!IsPrintable(""));
  Expect(!IsPrintable("\x1f"));
  Expect(!IsPrintable("\xC2\x9F"));
  Expect(IsPrintable("\xC2\xA0"));
  Expect(CodePoints("é€😀") == 3);
  Expect(CodePoints("abc") == 3);
}

void TestACodePointStartsAtAByteThatIsNoContinuation() {
  constexpr std::string_view kText = "a€";
  Expect(StartsCodePoint(kText, 0));
  Expect(StartsCodePoint(kText, 1));
  Expect(!StartsCodePoint(kText, 2));
  Expect(StartsCodePoint(kText, kText.size()));
}

}  // namespace

int main() {
  TestPrintableTextAndCodePointsFollowDisplayCoresRule();
  TestACodePointStartsAtAByteThatIsNoContinuation();
  return check_status();
}
