// Covers: files-app R27, R28
//
// What the Properties window shows of an entry: its title and rows, and a
// folder's count read as the folder list reads it.
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>
#include "core/properties.h"

#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.file-chooser/tests/support/fakes.h"
#include "../../../../libraries/org.solibre.file-operations/tests/support/fakes.h"

// The sizes and the errno are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace fakes = solibre::fileoperations::fakes;
using solibre::filechooser::testing::Document;
using solibre::filechooser::testing::FakeFolders;
using solibre::filechooser::testing::Folder;
using solibre::filechooser::testing::kHome;
using solibre::filechooser::testing::Numbered;
using solibre::fileoperations::Kind;
using solibre::fileoperations::PlacesOf;
using solibre::files::PropertiesOf;
using solibre::files::PropertiesView;
using solibre::testing::Expect;

// The properties of the entry at `path`, empty when it has none.
PropertiesView ViewOf(fakes::FileSystem &disk, FakeFolders &folders,
                      const std::string &path, bool hidden,
                      const std::optional<std::string> &kind_text) {
  const auto view =
      PropertiesOf(PlacesOf(kHome), disk, folders, path, hidden, kind_text);
  Expect(view.has_value());
  return view.value_or(PropertiesView{});
}

// The `Size` row of the properties of the folder at `path`.
std::string SizeOf(fakes::FileSystem &disk, FakeFolders &folders,
                   const std::string &path, bool hidden) {
  return ViewOf(disk, folders, path, hidden, std::nullopt).rows.at(2).value;
}

void TestADocumentHasItsTitleAndRows() {
  fakes::FileSystem disk;
  FakeFolders folders;
  disk.Add(kHome + "/a.txt", Kind::kDocument, 5);

  const PropertiesView view =
      ViewOf(disk, folders, kHome + "/a.txt", false, "Text");

  Expect(view.title == "a.txt Properties");
  Expect(view.rows.at(0).value == kHome + "/a.txt");
  Expect(view.rows.at(1).value == "Text");
  Expect(view.rows.at(2).value == "5 bytes (5 bytes)");
}

void TestAnEntryThatCantBeDescribedHasNoProperties() {
  fakes::FileSystem disk;
  FakeFolders folders;

  Expect(!PropertiesOf(PlacesOf(kHome), disk, folders, kHome + "/gone", false,
                       std::nullopt));
}

void TestAFoldersKindFallsBackToFolderAndItsSizeIsItsCount() {
  fakes::FileSystem disk;
  FakeFolders folders;
  disk.AddFolders(kHome + "/docs");
  folders.Set(kHome + "/docs", {Document("a", 1), Document("b", 1)});

  const PropertiesView view =
      ViewOf(disk, folders, kHome + "/docs", false, std::nullopt);

  Expect(view.rows.at(1).value == "Folder");
  Expect(view.rows.at(2).value == "2 items");
}

void TestAFolderThatCantBeReadCountsAsADash() {
  fakes::FileSystem disk;
  FakeFolders folders;
  disk.AddFolders(kHome + "/docs");
  folders.Fail(kHome + "/docs", 13);

  Expect(SizeOf(disk, folders, kHome + "/docs", false) == "\xE2\x80\x94");
}

void TestTheHomeFoldersCountLeavesOutLibraryUnlessHiddenEntriesShow() {
  fakes::FileSystem disk;
  FakeFolders folders;
  disk.AddFolders(kHome + "/library");
  folders.Set(kHome, {Folder("library"), Document("a", 1)});

  Expect(SizeOf(disk, folders, kHome, false) == "1 item");
  Expect(SizeOf(disk, folders, kHome, true) == "2 items");
}

// Covers: files-app R27: the count of the home folder at the cap, and of one
// whose listing lacks `library`.
void TestTheHomeFoldersCountAtTheCapAndWithNoLibraryRow() {
  fakes::FileSystem disk;
  FakeFolders folders;
  disk.AddFolders(kHome + "/library");
  std::vector<solibre::fileoperations::Entry> entries = Numbered(9999);
  entries.push_back(Folder("library"));
  folders.Set(kHome, entries);

  Expect(SizeOf(disk, folders, kHome, false) == "9999 items");
  entries.push_back(Document("one more", 1));
  folders.Set(kHome, entries);
  Expect(SizeOf(disk, folders, kHome, false) == "10,000+ items");
  folders.Set(kHome, {});
  Expect(SizeOf(disk, folders, kHome, false) == "0 items");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestADocumentHasItsTitleAndRows();
  TestAnEntryThatCantBeDescribedHasNoProperties();
  TestAFoldersKindFallsBackToFolderAndItsSizeIsItsCount();
  TestAFolderThatCantBeReadCountsAsADash();
  TestTheHomeFoldersCountLeavesOutLibraryUnlessHiddenEntriesShow();
  TestTheHomeFoldersCountAtTheCapAndWithNoLibraryRow();
  return check_status();
}
