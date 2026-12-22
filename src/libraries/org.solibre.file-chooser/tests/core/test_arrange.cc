// Covers: files-app R21, R22, R24, R30
//
// The rows a window shows of a listing: folders first in every sort, each
// column's order with ties by name, reversing both parts, hidden entries left
// out unless shown, the filter, and the row of more items.
// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/file-chooser/listing.h>
#include <solibre/file-operations/ports.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/fakes.h"
// jscpd:ignore-end

// The sizes and times are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::filechooser::Arrange;
using solibre::filechooser::Arrangement;
using solibre::filechooser::Column;
using solibre::filechooser::Listing;
using solibre::filechooser::ViewOptions;
using solibre::filechooser::testing::Numbered;
using solibre::fileoperations::Entry;
using solibre::fileoperations::Kind;
using solibre::testing::Expect;

using Names = std::vector<std::string>;

Entry Make(std::string name, Kind kind = Kind::kDocument,
           std::uint64_t size = 0,
           std::optional<std::int64_t> modified = std::nullopt) {
  Entry entry;
  entry.name = std::move(name);
  entry.kind = kind;
  entry.size = size;
  entry.modified = modified;
  return entry;
}

Arrangement Shown(std::vector<Entry> entries, const ViewOptions &options,
                  bool home_folder = false) {
  return Arrange(
      std::make_shared<const Listing>(std::move(entries), home_folder),
      options);
}

// jscpd:ignore-start (the same few lines as test_listing's, in its program)
Names NamesOf(const Arrangement &shown) {
  Names names;
  for (std::size_t at = 0; at < shown.Size(); ++at) {
    names.push_back(shown.RowAt(at).name);
  }
  return names;
}
// jscpd:ignore-end

ViewOptions By(Column column, bool descending = false) {
  ViewOptions options;
  options.column = column;
  options.descending = descending;
  return options;
}

// A mix with each kind, the same in every sort test.
std::vector<Entry> Mixed() {
  return {Make("zoo", Kind::kFolder, 9000, 5),
          Make("big.txt", Kind::kDocument, 5000, 30),
          Make("art", Kind::kFolder, 1, 40),
          Make("small.png", Kind::kDocument, 10, 20),
          Make("same.txt", Kind::kDocument, 10, 20),
          Make("link", Kind::kLink, 99999, 10),
          Make("fifo", Kind::kOther, 7, 50),
          Make("none", Kind::kDocument, 77)};
}

void TestANewWindowSortsByNameAscending() {
  const ViewOptions options;

  Expect(options.column == Column::kName);
  Expect(!options.descending);
  Expect(!options.hidden);
  Expect(options.filter.empty());
}

void TestNameOrdersFoldersFirstThenTheRestEachByName() {
  const Arrangement shown = Shown(Mixed(), By(Column::kName));

  Expect(NamesOf(shown) == Names{"art", "zoo", "big.txt", "fifo", "link",
                                 "none", "same.txt", "small.png"});
}

void TestReversingReversesTheFoldersAndTheRestApart() {
  const Arrangement shown = Shown(Mixed(), By(Column::kName, true));

  Expect(NamesOf(shown) == Names{"zoo", "art", "small.png", "same.txt", "none",
                                 "link", "fifo", "big.txt"});
}

void TestKindOrdersByKindTextWithTiesByName() {
  const Arrangement shown = Shown(Mixed(), By(Column::kKind));

  // Folders first; then the kind texts Document, Image, Link, Other, Text.
  Expect(NamesOf(shown) == Names{"art", "zoo", "none", "small.png", "link",
                                 "fifo", "big.txt", "same.txt"});
}

void TestKindReversedKeepsFoldersFirst() {
  const Arrangement shown = Shown(Mixed(), By(Column::kKind, true));

  Expect(NamesOf(shown) == Names{"zoo", "art", "same.txt", "big.txt", "fifo",
                                 "link", "small.png", "none"});
}

void TestSizeOrdersDocumentsByBytesFoldersByNameAndTheRestByNameAfter() {
  const Arrangement shown = Shown(Mixed(), By(Column::kSize));

  // The folders by name whatever their size; the documents by bytes, ties by
  // name; then the link and the other entry by name.
  Expect(NamesOf(shown) == Names{"art", "zoo", "same.txt", "small.png", "none",
                                 "big.txt", "fifo", "link"});
}

void TestSizeReversedReversesBothParts() {
  const Arrangement shown = Shown(Mixed(), By(Column::kSize, true));

  Expect(NamesOf(shown) == Names{"zoo", "art", "link", "fifo", "big.txt",
                                 "none", "small.png", "same.txt"});
}

void TestModifiedOrdersByTimeWithAnUnreadTimeFirstAndTiesByName() {
  const Arrangement shown = Shown(Mixed(), By(Column::kModified));

  Expect(NamesOf(shown) == Names{"zoo", "art", "none", "link", "same.txt",
                                 "small.png", "big.txt", "fifo"});
}

void TestModifiedReversedPutsTheNewestFirstAndKeepsFoldersFirst() {
  const Arrangement shown = Shown(Mixed(), By(Column::kModified, true));

  Expect(NamesOf(shown) == Names{"art", "zoo", "fifo", "big.txt", "small.png",
                                 "same.txt", "link", "none"});
}

void TestHiddenEntriesAreLeftOutUnlessShown() {
  const std::vector<Entry> entries = {Make(".dot"), Make("a"),
                                      Make(".cfg", Kind::kFolder),
                                      Make("library", Kind::kFolder)};
  ViewOptions options;

  const Arrangement left_out = Shown(entries, options, true);
  options.hidden = true;
  const Arrangement shown = Shown(entries, options, true);

  Expect(NamesOf(left_out) == Names{"a"});
  Expect(NamesOf(shown) == Names{".cfg", "library", ".dot", "a"});
}

void TestAFilterKeepsTheRowsWhoseNameContainsItWithoutAsciiCase() {
  ViewOptions options;
  options.filter = "NOTE";

  const Arrangement shown = Shown(
      {Make("notes.txt"), Make("my-Notes"), Make("other"), Make("n\xC3\x93te")},
      options);

  Expect(NamesOf(shown) == Names{"my-Notes", "notes.txt"});
}

void TestAFilterDoesNotFoldNonAsciiLetters() {
  ViewOptions options;
  options.filter = "\xC3\xA9";

  const Arrangement shown =
      Shown({Make("caf\xC3\xA9"), Make("CAF\xC3\x89")}, options);

  Expect(NamesOf(shown) == Names{"caf\xC3\xA9"});
}

void TestAFilterMatchesTheShownNameOfABadByte() {
  ViewOptions options;
  options.filter = "\xEF\xBF\xBD";

  const Arrangement shown = Shown({Make("a\xFF"), Make("plain")}, options);

  Expect(NamesOf(shown) == Names{"a\xFF"});
}

void TestAFilterAndHiddenEntriesWorkTogether() {
  ViewOptions options;
  options.filter = "a";
  options.hidden = true;

  const Arrangement shown = Shown({Make(".a"), Make("b"), Make("ab")}, options);

  Expect(NamesOf(shown) == Names{".a", "ab"});
}

void TestACutListingEndsWithTheMoreRowWhichIsNotCounted() {
  const Arrangement shown = Shown(Numbered(10001), By(Column::kName));

  Expect(shown.Count() == 10000);
  Expect(shown.Size() == 10001);
  Expect(shown.More());
  Expect(shown.RowAt(10000).more);
  Expect(shown.RowAt(10000).name == "More items not shown");
  Expect(!shown.RowAt(9999).more);
}

void TestAListingNotCutHasNoMoreRow() {
  const Arrangement shown = Shown(Numbered(3), By(Column::kName));

  Expect(shown.Count() == 3);
  Expect(shown.Size() == 3);
  Expect(!shown.More());
}

void TestTheMoreRowStaysWhateverTheFilterLeaves() {
  ViewOptions options;
  options.filter = "no-match";

  const Arrangement shown = Shown(Numbered(10001), options);

  Expect(shown.Count() == 0);
  Expect(shown.More());
  Expect(shown.Size() == 1);
}

void TestAnArrangementKeepsItsListingAndStaysTheSameWhenAnotherIsMade() {
  const auto listing = std::make_shared<const Listing>(
      std::vector<Entry>{Make("b"), Make("a")}, false);

  const Arrangement first = Arrange(listing, By(Column::kName));
  const Arrangement second = Arrange(listing, By(Column::kName, true));

  Expect(NamesOf(first) == Names{"a", "b"});
  Expect(NamesOf(second) == Names{"b", "a"});
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestANewWindowSortsByNameAscending();
  TestNameOrdersFoldersFirstThenTheRestEachByName();
  TestReversingReversesTheFoldersAndTheRestApart();
  TestKindOrdersByKindTextWithTiesByName();
  TestKindReversedKeepsFoldersFirst();
  TestSizeOrdersDocumentsByBytesFoldersByNameAndTheRestByNameAfter();
  TestSizeReversedReversesBothParts();
  TestModifiedOrdersByTimeWithAnUnreadTimeFirstAndTiesByName();
  TestModifiedReversedPutsTheNewestFirstAndKeepsFoldersFirst();
  TestHiddenEntriesAreLeftOutUnlessShown();
  TestAFilterKeepsTheRowsWhoseNameContainsItWithoutAsciiCase();
  TestAFilterDoesNotFoldNonAsciiLetters();
  TestAFilterMatchesTheShownNameOfABadByte();
  TestAFilterAndHiddenEntriesWorkTogether();
  TestACutListingEndsWithTheMoreRowWhichIsNotCounted();
  TestAListingNotCutHasNoMoreRow();
  TestTheMoreRowStaysWhateverTheFilterLeaves();
  TestAnArrangementKeepsItsListingAndStaysTheSameWhenAnotherIsMade();
  return check_status();
}
