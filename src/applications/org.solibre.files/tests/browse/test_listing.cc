// Covers: desktop R54; files-app R22, R23, R25
//
// What a folder's listing shows: the entries left out, their order, their kinds
// and sizes as text, the 10,000 cap, and the names as Files shows them; and the
// kinds, icons and dates of an entry.
#include "../render/fakes.h"
#include "browse/core/listing.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "browse/core/files_ports.h"

// The sizes, counts and byte values are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::files::Arrange;
using solibre::files::Arrangement;
using solibre::files::DateText;
using solibre::files::DisplayName;
using solibre::files::Entry;
using solibre::files::Kind;
using solibre::files::Listing;
using solibre::files::LongDateText;
using solibre::files::Printable;
using solibre::files::Row;
using solibre::files::SizeText;
using solibre::files::ViewOptions;
using solibre::files::testing::Numbered;
using solibre::testing::Expect;

constexpr const char *kReplacement = "\xEF\xBF\xBD";
constexpr const char *kEllipsis = "\xE2\x80\xA6";
constexpr const char *kDash = "\xE2\x80\x94";
constexpr const char *kEuro = "\xE2\x82\xAC";

Entry Make(std::string name, Kind kind = Kind::kDocument,
           std::uint64_t size = 0) {
  return {.name = std::move(name), .kind = kind, .size = size};
}

// The entries as a window shows them with no setting changed: hidden entries
// left out, sorted by name.
Arrangement Arranged(std::vector<Entry> entries, bool home_folder = false) {
  return Arrange(
      std::make_shared<const Listing>(std::move(entries), home_folder),
      ViewOptions{});
}

// The row at `at`, or a blank one past the end, so a list that is too short
// fails the checks on it rather than ending the test.
Row RowAt(const Arrangement &shown, std::size_t at) {
  return at < shown.Size() ? shown.RowAt(at) : Row{};
}

using Names = std::vector<std::string>;

Names NamesOf(const Arrangement &shown) {
  Names names;
  for (std::size_t at = 0; at < shown.Size(); ++at) {
    names.push_back(shown.RowAt(at).name);
  }
  return names;
}

std::string Repeated(const std::string &text, std::size_t count) {
  std::string result;
  for (std::size_t each = 0; each < count; ++each) {
    result += text;
  }
  return result;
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

void TestDotNamesAreLeftOut() {
  const Arrangement listing =
      Arranged({Make(".hidden"), Make("shown"), Make("."), Make(".."),
                Make(".config", Kind::kFolder)});

  Expect(NamesOf(listing) == Names{"shown"});
}

void TestAnEmptyNameIsLeftOut() {
  const Arrangement listing = Arranged({Make(""), Make("a")});

  Expect(NamesOf(listing) == Names{"a"});
}

void TestFoldersComeFirstThenTheRestEachByName() {
  const Arrangement listing =
      Arranged({Make("b.txt"), Make("zoo", Kind::kFolder), Make("a.txt"),
                Make("art", Kind::kFolder), Make("link", Kind::kLink),
                Make("fifo", Kind::kOther)});

  Expect(NamesOf(listing) ==
         Names{"art", "zoo", "a.txt", "b.txt", "fifo", "link"});
}

void TestNamesCompareByCodePointAfterLoweringAsciiLetters() {
  const Arrangement listing =
      Arranged({Make("b"), Make("A"), Make("a"), Make("B"), Make("\xC3\xA9"),
                Make("z"), Make("_x"), Make("1")});

  // `_` (0x5F) sorts before a lowered letter; `é` is above every ASCII name.
  Expect(NamesOf(listing) ==
         Names{"1", "_x", "A", "a", "B", "b", "z", "\xC3\xA9"});
}

void TestAKindIsTold() {
  const Arrangement listing =
      Arranged({Make("d", Kind::kFolder), Make("f", Kind::kDocument, 1500),
                Make("l", Kind::kLink, 7), Make("o", Kind::kOther, 9)});

  Expect(RowAt(listing, 0).kind_text == "Folder");
  Expect(RowAt(listing, 0).kind == Kind::kFolder);
  Expect(RowAt(listing, 1).kind_text == "Document");
  Expect(RowAt(listing, 2).kind_text == "Link");
  Expect(RowAt(listing, 3).kind_text == "Other");
}

void TestOnlyADocumentShowsItsSize() {
  const Arrangement listing = Arranged(
      {Make("d", Kind::kFolder, 4096), Make("f", Kind::kDocument, 1500),
       Make("l", Kind::kLink, 7), Make("o", Kind::kOther, 9)});

  Expect(RowAt(listing, 0).size_text == kDash);
  Expect(RowAt(listing, 1).size_text == "1.5 KB");
  Expect(RowAt(listing, 2).size_text == kDash);
  Expect(RowAt(listing, 3).size_text == kDash);
}

void TestARowOfARealEntryIsNotTheMoreRow() {
  const Arrangement listing = Arranged({Make("a")});

  Expect(listing.Size() == 1);
  Expect(!RowAt(listing, 0).more);
}

void TestExactly10000EntriesShowAllAndNoMoreRow() {
  const Arrangement listing = Arranged(Numbered(10000));

  Expect(listing.Size() == 10000);
  Expect(!RowAt(listing, 9999).more);
}

void TestMoreThan10000EntriesShow10000AndTheMoreRow() {
  const Arrangement listing = Arranged(Numbered(10001));

  Expect(listing.Size() == 10001);
  Expect(!RowAt(listing, 9999).more);
  Expect(RowAt(listing, 10000).name == "More items not shown");
  Expect(RowAt(listing, 10000).shown == "More items not shown");
  Expect(RowAt(listing, 10000).more);
  Expect(RowAt(listing, 10000).kind_text.empty());
  Expect(RowAt(listing, 10000).size_text.empty());
}

void TestTheCapCountsDotNamesAndTakesTheFirst10000InTheSourcesOrder() {
  // The file system's order: five dot names, then 9,995 others, then `last`,
  // which is the 10,001st and so is not shown.
  std::vector<Entry> entries;
  entries.reserve(10001);
  for (int each = 0; each < 5; ++each) {
    entries.push_back(Make(".d" + std::to_string(each)));
  }
  for (std::size_t each = 0; each < 9995; ++each) {
    entries.push_back(Make("f" + std::to_string(each)));
  }
  entries.push_back(Make("last"));

  const Arrangement listing = Arranged(std::move(entries));

  Expect(listing.Size() == 9995 + 1);
  Expect(RowAt(listing, 9995).more);
  for (std::size_t at = 0; at < listing.Size(); ++at) {
    Expect(listing.RowAt(at).name != "last");
  }
}

void TestAFolderOfOnlyDotNamesBeyondTheCapShowsJustTheMoreRow() {
  std::vector<Entry> entries;
  entries.reserve(10001);
  for (std::size_t each = 0; each < 10001; ++each) {
    entries.push_back(Make(".d" + std::to_string(each)));
  }

  const Arrangement listing = Arranged(std::move(entries));

  Expect(listing.Size() == 1);
  Expect(RowAt(listing, 0).more);
}

void TestARowKeepsTheEntrysOwnNameAndShowsItAsValidUtf8() {
  const std::string bad =
      "a\xFF"
      "b";

  const Arrangement listing = Arranged({Make(bad)});

  Expect(RowAt(listing, 0).name == bad);
  Expect(RowAt(listing, 0).shown == std::string("a") + kReplacement + "b");
}

void TestARowsNameIsNotCutOnlyReplaced() {
  const std::string name(200, 'a');

  const Arrangement listing = Arranged({Make(name)});

  Expect(RowAt(listing, 0).shown == name);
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

// Kinds and icons by extension (R25), the Kinds table.
std::string KindOfName(const std::string &name) {
  return RowAt(Arranged({Make(name)}), 0).kind_text;
}
std::string IconOfName(const std::string &name) {
  return RowAt(Arranged({Make(name)}), 0).icon;
}

void TestARegularFilesKindAndIconComeFromItsExtension() {
  Expect(KindOfName("a.txt") == "Text");
  Expect(IconOfName("a.txt") == "text");
  Expect(KindOfName("main.cc") == "Text");
  Expect(KindOfName("run.sh") == "Text");
  Expect(KindOfName("a.png") == "Image");
  Expect(IconOfName("a.png") == "image");
  Expect(KindOfName("a.pdf") == "PDF");
  Expect(IconOfName("a.pdf") == "pdf");
  Expect(KindOfName("a.flac") == "Audio");
  Expect(IconOfName("a.flac") == "audio");
  Expect(KindOfName("a.webm") == "Video");
  Expect(IconOfName("a.webm") == "video");
  Expect(KindOfName("a.7z") == "Archive");
  Expect(IconOfName("a.7z") == "archive");
}

void TestExtensionsAreComparedWithoutCaseAndByTheLastDot() {
  Expect(KindOfName("A.TXT") == "Text");
  Expect(KindOfName("photo.JpG") == "Image");
  Expect(KindOfName("backup.tar.gz") == "Archive");
  Expect(KindOfName("notes.txt.png") == "Image");
}

void TestAFileWithNoListedExtensionStaysADocument() {
  for (const char *name : {"README", "a.", "a.unknown", "a.txtx"}) {
    Expect(KindOfName(name) == "Document");
    Expect(IconOfName(name) == "document");
  }
  // A name's first dot starts no extension.
  const Listing hidden({Make(".txt")}, false);
  Expect(hidden.Rows().at(0).kind_text == "Document");
}

void TestOnlyARegularFilesKindComesFromItsExtension() {
  const Arrangement shown =
      Arranged({Make("d.txt", Kind::kFolder), Make("l.txt", Kind::kLink),
                Make("o.txt", Kind::kOther)});

  Expect(RowAt(shown, 0).kind_text == "Folder");
  Expect(RowAt(shown, 0).icon == "folder");
  Expect(RowAt(shown, 1).kind_text == "Link");
  Expect(RowAt(shown, 1).icon == "document");
  Expect(RowAt(shown, 2).kind_text == "Other");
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

void TestARowShowsItsModifiedTimeOrADashWhenItCantBeRead() {
  Entry read = Make("read");
  read.modified = 1797240605;

  const Arrangement shown = Arranged({read, Make("unread")});

  Expect(RowAt(shown, 0).modified_text == "2026-12-14 09:30");
  Expect(RowAt(shown, 1).modified_text == kDash);
}

void TestAListingKeepsHiddenEntriesAndTellsThemApart() {
  const Listing listing({Make(".dot"), Make("shown"), Make("library"),
                         Make(".config", Kind::kFolder)},
                        false);

  Expect(listing.Rows().size() == 4);
  for (const Row &row : listing.Rows()) {
    Expect(row.hidden == row.name.starts_with("."));
  }
}

void TestLibraryIsHiddenOnlyInTheHomeFolder() {
  const Listing home({Make("library", Kind::kFolder), Make("other")}, true);
  const Listing elsewhere({Make("library", Kind::kFolder)}, false);

  Expect(home.Rows().at(0).hidden);
  Expect(!home.Rows().at(1).hidden);
  Expect(!elsewhere.Rows().at(0).hidden);
}

void TestAListingTellsWhetherItWasCut() {
  Expect(!Listing(Numbered(10000), false).More());
  Expect(Listing(Numbered(10001), false).More());
  Expect(Listing(Numbered(10001), false).Rows().size() == 10000);
}

void TestAnEmptyNameIsNotKept() {
  Expect(Listing({Make(""), Make("a")}, false).Rows().size() == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestASizeBelow1000ReadsInBytes();
  TestASizeFrom1000IsOneDecimalOfTheFirstUnitBelow1000();
  TestARoundedSizeThatReaches1000MovesUpAUnit();
  TestATenthRoundsHalfUp();
  TestTerabytesHaveNoUnitAboveThemEvenForTheLargestSize();
  TestDotNamesAreLeftOut();
  TestAnEmptyNameIsLeftOut();
  TestFoldersComeFirstThenTheRestEachByName();
  TestNamesCompareByCodePointAfterLoweringAsciiLetters();
  TestAKindIsTold();
  TestOnlyADocumentShowsItsSize();
  TestARowOfARealEntryIsNotTheMoreRow();
  TestExactly10000EntriesShowAllAndNoMoreRow();
  TestMoreThan10000EntriesShow10000AndTheMoreRow();
  TestTheCapCountsDotNamesAndTakesTheFirst10000InTheSourcesOrder();
  TestAFolderOfOnlyDotNamesBeyondTheCapShowsJustTheMoreRow();
  TestARowKeepsTheEntrysOwnNameAndShowsItAsValidUtf8();
  TestARowsNameIsNotCutOnlyReplaced();
  TestAValidNameIsShownAsItIs();
  TestEachByteOutsideValidUtf8IsOneReplacement();
  TestANameOf128BytesIsNotCut();
  TestANameOver128BytesIsCutWithin125BytesAndEndsInAnEllipsis();
  TestTheCutIsAtACharacterBoundary();
  TestANameThatBecomesOver128BytesAfterReplacementIsCutAfterIt();
  TestANameThatIs128BytesAfterReplacementIsNotCut();
  TestARegularFilesKindAndIconComeFromItsExtension();
  TestExtensionsAreComparedWithoutCaseAndByTheLastDot();
  TestAFileWithNoListedExtensionStaysADocument();
  TestOnlyARegularFilesKindComesFromItsExtension();
  TestADateIsInUtcToTheMinute();
  TestALongDateAddsSecondsAndUtc();
  TestARowShowsItsModifiedTimeOrADashWhenItCantBeRead();
  TestAListingKeepsHiddenEntriesAndTellsThemApart();
  TestLibraryIsHiddenOnlyInTheHomeFolder();
  TestAListingTellsWhetherItWasCut();
  TestAnEmptyNameIsNotKept();
  return check_status();
}
