// Covers: text-editor R20, R25, spreadsheet R52
//
// A name as a title shows it: each byte that isn't valid UTF-8 as U+FFFD, and
// a name over 128 bytes cut at a character boundary within 125 bytes and ended
// with `…`.
#include "core/display_name.h"

#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The sizes are the spec's own: a name over 128 bytes is cut at 125.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::appframework::detail::DisplayName;
using solibre::appframework::detail::Printable;
using solibre::testing::Expect;

const std::string kReplacement = "\xEF\xBF\xBD";
const std::string kEllipsis = "\xE2\x80\xA6";

void TestAValidNameIsShownAsItIs() {
  Expect(Printable("caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80") ==
         "caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80");
  Expect(DisplayName("notes.txt") == "notes.txt");
}

void TestEachBadByteIsAReplacement() {
  Expect(Printable("a\xFF"
                   "b") == "a" + kReplacement + "b");
  Expect(Printable("a\xC3") == "a" + kReplacement);
  Expect(Printable("\xC0\x80") == kReplacement + kReplacement);
  Expect(Printable("\xED\xA0\x80") ==
         kReplacement + kReplacement + kReplacement);
}

void TestANameOf128BytesIsKeptAndOf129IsCut() {
  Expect(DisplayName(std::string(128, 'a')) == std::string(128, 'a'));
  Expect(DisplayName(std::string(129, 'a')) ==
         std::string(125, 'a') + kEllipsis);
}

void TestACutNeverSplitsACharacter() {
  // 124 bytes, then a two-byte character that straddles the cut at 125.
  const std::string name = std::string(124, 'a') + "\xC3\xA9" + "bbbbbb";
  Expect(DisplayName(name) == std::string(124, 'a') + kEllipsis);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAValidNameIsShownAsItIs();
  TestEachBadByteIsAReplacement();
  TestANameOf128BytesIsKeptAndOf129IsCut();
  TestACutNeverSplitsACharacter();
  return check_status();
}
