// Covers: file-tracking R27
//
// The edition id and the app id that make the state folder's path: what is
// safe to put in it and what is not.
#include "../../core/state_names.h"

#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The counts are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::appframework::detail::IsAppId;
using solibre::appframework::detail::IsEditionId;
using solibre::testing::Expect;

void TestAnEditionIsLettersDigitsAndHyphens() {
  Expect(IsEditionId("desktop"));
  Expect(IsEditionId("minimal-2"));
  Expect(IsEditionId("0"));
}

void TestAnEditionOfOneToSixtyFourCharactersIsValid() {
  Expect(IsEditionId(std::string(64, 'a')));
  Expect(!IsEditionId(std::string(65, 'a')));
  Expect(!IsEditionId(""));
}

void TestAnEditionWithAnyOtherCharacterIsNotValid() {
  Expect(!IsEditionId("Desktop"));
  Expect(!IsEditionId("desk top"));
  Expect(!IsEditionId("a/b"));
  Expect(!IsEditionId("a.b"));
  Expect(!IsEditionId(".."));
}

void TestAnAppIdNamesOneFolder() { Expect(IsAppId("org.solibre.text-editor")); }

void TestAnAppIdWithASlashOrALeadingDotOrNothingIsNotValid() {
  Expect(!IsAppId(""));
  Expect(!IsAppId("a/b"));
  Expect(!IsAppId("/a"));
  Expect(!IsAppId(".hidden"));
  Expect(!IsAppId(".."));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnEditionIsLettersDigitsAndHyphens();
  TestAnEditionOfOneToSixtyFourCharactersIsValid();
  TestAnEditionWithAnyOtherCharacterIsNotValid();
  TestAnAppIdNamesOneFolder();
  TestAnAppIdWithASlashOrALeadingDotOrNothingIsNotValid();
  return check_status();
}
