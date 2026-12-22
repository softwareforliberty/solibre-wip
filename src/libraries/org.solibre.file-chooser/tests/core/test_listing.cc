// Covers: desktop R54; files-app R22, R23, R25
//
// What a folder's listing shows: the entries left out, their order, their kinds
// and sizes as text, the 10,000 cap, and the names as Files shows them; and the
// kinds, icons and dates of an entry.
// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <solibre/file-chooser/listing.h>
#include "../support/fakes.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/file-operations/entry_texts.h>
#include <solibre/file-operations/ports.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
// jscpd:ignore-end

// The sizes, counts and byte values are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::filechooser::Arrange;
using solibre::filechooser::Arrangement;
using solibre::filechooser::Listing;
using solibre::filechooser::Row;
using solibre::filechooser::ViewOptions;
using solibre::filechooser::testing::Numbered;
using solibre::fileoperations::Entry;
using solibre::fileoperations::EntryKind;
using solibre::fileoperations::Kind;
using solibre::testing::Expect;

constexpr const char *kReplacement = "\xEF\xBF\xBD";
constexpr const char *kDash = "\xE2\x80\x94";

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

// Kinds and icons by extension (R25), the Kinds table.
std::string KindOfName(const std::string &name) {
  return RowAt(Arranged({Make(name)}), 0).kind_text;
}
EntryKind IconOfName(const std::string &name) {
  return RowAt(Arranged({Make(name)}), 0).icon;
}

void TestARegularFilesKindAndIconComeFromItsExtension() {
  Expect(KindOfName("a.txt") == "Text");
  Expect(IconOfName("a.txt") == EntryKind::kText);
  Expect(KindOfName("main.cc") == "Text");
  Expect(KindOfName("run.sh") == "Text");
  Expect(KindOfName("a.png") == "Image");
  Expect(IconOfName("a.png") == EntryKind::kImage);
  Expect(KindOfName("a.pdf") == "PDF");
  Expect(IconOfName("a.pdf") == EntryKind::kPdf);
  Expect(KindOfName("a.flac") == "Audio");
  Expect(IconOfName("a.flac") == EntryKind::kAudio);
  Expect(KindOfName("a.webm") == "Video");
  Expect(IconOfName("a.webm") == EntryKind::kVideo);
  Expect(KindOfName("a.7z") == "Archive");
  Expect(IconOfName("a.7z") == EntryKind::kArchive);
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
    Expect(IconOfName(name) == EntryKind::kDocument);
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
  Expect(RowAt(shown, 0).icon == EntryKind::kFolder);
  Expect(RowAt(shown, 1).kind_text == "Link");
  Expect(RowAt(shown, 1).icon == EntryKind::kLink);
  Expect(RowAt(shown, 2).kind_text == "Other");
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
  TestARegularFilesKindAndIconComeFromItsExtension();
  TestExtensionsAreComparedWithoutCaseAndByTheLastDot();
  TestAFileWithNoListedExtensionStaysADocument();
  TestOnlyARegularFilesKindComesFromItsExtension();
  TestARowShowsItsModifiedTimeOrADashWhenItCantBeRead();
  TestAListingKeepsHiddenEntriesAndTellsThemApart();
  TestLibraryIsHiddenOnlyInTheHomeFolder();
  TestAListingTellsWhetherItWasCut();
  TestAnEmptyNameIsNotKept();
  return check_status();
}
