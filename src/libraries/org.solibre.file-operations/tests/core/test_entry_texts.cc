// Covers: files-app R22, R25, R27; file-libraries R16
//
// The texts of an entry that every caller shows the same way: its kind and the
// text of it, a folder's count of entries, sizes and dates, and names as valid
// UTF-8 cut to fit a title.
#include <solibre/file-operations/entry_texts.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <string>

#include <solibre/file-operations/ports.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The sizes, counts and byte values are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::fileoperations::CountText;
using solibre::fileoperations::DateText;
using solibre::fileoperations::DisplayName;
using solibre::fileoperations::Entry;
using solibre::fileoperations::EntryKind;
using solibre::fileoperations::EntryKindOf;
using solibre::fileoperations::Kind;
using solibre::fileoperations::KindText;
using solibre::fileoperations::LongDateText;
using solibre::fileoperations::Printable;
using solibre::fileoperations::SizeText;
using solibre::testing::Expect;

constexpr const char *kReplacement = "\xEF\xBF\xBD";
constexpr const char *kEllipsis = "\xE2\x80\xA6";
constexpr const char *kDash = "\xE2\x80\x94";
constexpr const char *kEuro = "\xE2\x82\xAC";

std::string Repeated(const std::string &text, std::size_t count) {
  std::string result;
  for (std::size_t each = 0; each < count; ++each) {
    result += text;
  }
  return result;
}

using Count = std::expected<std::size_t, int>;

void TestACountIsItemsWithOneItemInTheSingular() {
  Expect(CountText(Count{0}) == "0 items");
  Expect(CountText(Count{1}) == "1 item");
  Expect(CountText(Count{2}) == "2 items");
  Expect(CountText(Count{10000}) == "10000 items");
}

void TestACountPastTheCapIsTheCapAndAPlus() {
  Expect(CountText(Count{10001}) == "10,000+ items");
}

void TestACountThatCannotBeReadIsADash() {
  Expect(CountText(std::unexpected(13)) == kDash);
}

void TestAnEntrysKindComesFromItsKindAndForADocumentItsExtension() {
  Expect(EntryKindOf(Entry{.name = "d", .kind = Kind::kFolder}) ==
         EntryKind::kFolder);
  Expect(EntryKindOf(Entry{.name = "l", .kind = Kind::kLink}) ==
         EntryKind::kLink);
  Expect(EntryKindOf(Entry{.name = "o", .kind = Kind::kOther}) ==
         EntryKind::kOther);
  Expect(EntryKindOf(Entry{.name = "a", .kind = Kind::kDocument}) ==
         EntryKind::kDocument);
  Expect(EntryKindOf(Entry{.name = "a.TXT", .kind = Kind::kDocument}) ==
         EntryKind::kText);
  Expect(EntryKindOf(Entry{.name = "a.png", .kind = Kind::kDocument}) ==
         EntryKind::kImage);
  Expect(EntryKindOf(Entry{.name = "d.txt", .kind = Kind::kFolder}) ==
         EntryKind::kFolder);
}

void TestEachKindHasItsText() {
  Expect(KindText(EntryKind::kFolder) == "Folder");
  Expect(KindText(EntryKind::kDocument) == "Document");
  Expect(KindText(EntryKind::kLink) == "Link");
  Expect(KindText(EntryKind::kOther) == "Other");
  Expect(KindText(EntryKind::kText) == "Text");
  Expect(KindText(EntryKind::kImage) == "Image");
  Expect(KindText(EntryKind::kPdf) == "PDF");
  Expect(KindText(EntryKind::kAudio) == "Audio");
  Expect(KindText(EntryKind::kVideo) == "Video");
  Expect(KindText(EntryKind::kArchive) == "Archive");
}

void TestASizeBelow1000ReadsInBytes() {
  Expect(SizeText(0) == "0 bytes");
  Expect(SizeText(1) == "1 byte");
  Expect(SizeText(2) == "2 bytes");
  Expect(SizeText(999) == "999 bytes");
}

void TestASizeFrom1000IsOneDecimalOfTheFirstUnitBelow1000() {
  Expect(SizeText(1000) == "1.0 KB");
  Expect(SizeText(1500) == "1.5 KB");
  Expect(SizeText(1000000) == "1.0 MB");
  Expect(SizeText(2500000) == "2.5 MB");
  Expect(SizeText(1000000000) == "1.0 GB");
  Expect(SizeText(1000000000000) == "1.0 TB");
}

void TestARoundedSizeThatReaches1000MovesUpAUnit() {
  Expect(SizeText(999949) == "999.9 KB");
  Expect(SizeText(999950) == "1.0 MB");
  Expect(SizeText(999999) == "1.0 MB");
  Expect(SizeText(999999999) == "1.0 GB");
}

void TestATenthRoundsHalfUp() {
  Expect(SizeText(1049) == "1.0 KB");
  Expect(SizeText(1050) == "1.1 KB");
  Expect(SizeText(1149) == "1.1 KB");
  Expect(SizeText(1150) == "1.2 KB");
}

void TestTerabytesHaveNoUnitAboveThemEvenForTheLargestSize() {
  Expect(SizeText(1000000000000000) == "1000.0 TB");
  Expect(SizeText(std::numeric_limits<std::uint64_t>::max()) ==
         "18446744.1 TB");
}

void TestAValidNameIsShownAsItIs() {
  const std::string name = std::string("\xC3\xA9") + kEuro + "\xF0\x9F\x98\x80";

  Expect(Printable("plain.txt") == "plain.txt");
  Expect(Printable(name) == name);
  Expect(Printable("").empty());
}

void TestEachByteOutsideValidUtf8IsOneReplacement() {
  const std::string one = kReplacement;

  // A lone byte, a continuation with no start, and a start with none after it.
  Expect(Printable("\xFF") == one);
  Expect(Printable("\x80") == one);
  Expect(Printable("a\xC3") == "a" + one);
  // A cut three-byte character is two bad bytes.
  Expect(Printable("\xE2\x82") == one + one);
  // The overlong forms of NUL and of `/`.
  Expect(Printable("\xC0\x80") == one + one);
  Expect(Printable("\xC0\xAF") == one + one);
  // A surrogate, and a code point past U+10FFFF.
  Expect(Printable("\xED\xA0\x80") == Repeated(one, 3));
  Expect(Printable("\xF4\x90\x80\x80") == Repeated(one, 4));
  // A bad byte does not take the good character after it.
  Expect(Printable("\xE2\xE2\x82\xAC") == one + kEuro);
}

void TestANameOf128BytesIsNotCut() {
  const std::string name(128, 'a');

  Expect(DisplayName(name) == name);
}

void TestANameOver128BytesIsCutWithin125BytesAndEndsInAnEllipsis() {
  const std::string name(129, 'a');

  Expect(DisplayName(name) == std::string(125, 'a') + kEllipsis);
  Expect(DisplayName(name).size() == 128);
}

void TestTheCutIsAtACharacterBoundary() {
  // A three-byte character over bytes 124 to 126 does not fit in 125 bytes.
  const std::string over = std::string(124, 'a') + kEuro + "bbbb";
  Expect(DisplayName(over) == std::string(124, 'a') + kEllipsis);
  // One that ends at byte 125 stays whole.
  const std::string fits = std::string(122, 'a') + kEuro + "bbbbbbb";
  Expect(DisplayName(fits) == std::string(122, 'a') + kEuro + kEllipsis);
}

void TestANameThatBecomesOver128BytesAfterReplacementIsCutAfterIt() {
  // 43 bad bytes are 43 bytes raw and 129 once each is U+FFFD: 41 of them
  // fit in 125 bytes.
  const std::string shown = DisplayName(std::string(43, '\xFF'));

  Expect(shown == Repeated(kReplacement, 41) + kEllipsis);
  Expect(shown.size() == 126);
}

void TestANameThatIs128BytesAfterReplacementIsNotCut() {
  // 42 bad bytes are 126 bytes once replaced.
  const std::string shown = DisplayName(std::string(42, '\xFF'));

  Expect(shown == Repeated(kReplacement, 42));
}

void TestADateIsInUtcToTheMinute() {
  Expect(DateText(1797240605) == "2026-12-14 09:30");
  Expect(DateText(0) == "1970-01-01 00:00");
  Expect(DateText(1709251199) == "2024-02-29 23:59");
  Expect(DateText(-1) == "1969-12-31 23:59");
}

void TestALongDateAddsSecondsAndUtc() {
  Expect(LongDateText(1797240605) == "2026-12-14 09:30:05 UTC");
  Expect(LongDateText(-1) == "1969-12-31 23:59:59 UTC");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestACountIsItemsWithOneItemInTheSingular();
  TestACountPastTheCapIsTheCapAndAPlus();
  TestACountThatCannotBeReadIsADash();
  TestAnEntrysKindComesFromItsKindAndForADocumentItsExtension();
  TestEachKindHasItsText();
  TestASizeBelow1000ReadsInBytes();
  TestASizeFrom1000IsOneDecimalOfTheFirstUnitBelow1000();
  TestARoundedSizeThatReaches1000MovesUpAUnit();
  TestATenthRoundsHalfUp();
  TestTerabytesHaveNoUnitAboveThemEvenForTheLargestSize();
  TestAValidNameIsShownAsItIs();
  TestEachByteOutsideValidUtf8IsOneReplacement();
  TestANameOf128BytesIsNotCut();
  TestANameOver128BytesIsCutWithin125BytesAndEndsInAnEllipsis();
  TestTheCutIsAtACharacterBoundary();
  TestANameThatBecomesOver128BytesAfterReplacementIsCutAfterIt();
  TestANameThatIs128BytesAfterReplacementIsNotCut();
  TestADateIsInUtcToTheMinute();
  TestALongDateAddsSecondsAndUtc();
  return check_status();
}
