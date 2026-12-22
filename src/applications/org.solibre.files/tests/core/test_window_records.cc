// Covers: files-app R29
//
// The remembered windows: which records Files starts from and how their
// folders are checked, the first 8 windows opened that are recorded, how the
// record follows a window's changes, and that a quit leaves it as it is.
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>
#include "core/window_records.h"

#include <string>
#include <vector>

#include <solibre/file-chooser/listing.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.file-operations/tests/support/fakes.h"
#include "core/files_app.h"
#include "core/system_ports.h"
#include "fakes.h"

// The limits are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::filechooser::Column;
using solibre::fileoperations::Kind;
using solibre::fileoperations::PlacesOf;
using solibre::fileoperations::fakes::FileSystem;
using solibre::files::WindowId;
using solibre::files::WindowRecord;
using solibre::files::WindowRecords;
using solibre::files::fakes::WindowStore;
using solibre::testing::Expect;

using Records = std::vector<WindowRecord>;

const solibre::fileoperations::Places kPlaces = PlacesOf("/users/user");
const std::string kHome = "/users/user";

WindowRecord At(const std::string &folder) {
  return {.folder = folder,
          .column = Column::kName,
          .descending = false,
          .hidden = false};
}

// Makes `files` hold the home folder and the folders named.
void Hold(FileSystem &files, const std::vector<std::string> &folders) {
  files.AddFolders(kHome);
  for (const std::string &folder : folders) {
    files.AddFolders(folder);
  }
}

void TestWithNoRecordsFilesStartsOneWindowOnTheHomeFolder() {
  WindowStore store;
  FileSystem files;
  Hold(files, {});
  WindowRecords records(store, kPlaces);

  Expect(records.Start(files) == Records{At(kHome)});
}

void TestFilesStartsAWindowForEachRecordInOrderWithItsOptions() {
  WindowStore store;
  store.records = {{.folder = "/users/user/b",
                    .column = Column::kSize,
                    .descending = true,
                    .hidden = false},
                   {.folder = "/users/user/a",
                    .column = Column::kModified,
                    .descending = false,
                    .hidden = true}};
  FileSystem files;
  Hold(files, {"/users/user/a", "/users/user/b"});
  WindowRecords records(store, kPlaces);

  Expect(records.Start(files) == store.records);
}

void TestAFolderThatIsGoneOrNotAFolderOrOutsideHomeIsTheHomeFolder() {
  WindowStore store;
  store.records = {At("/users/user/gone"),
                   At("/users/user/file"),
                   At("/etc"),
                   At("/users/user/../other"),
                   At("/users/user//a"),
                   At("/users/user2"),
                   At("relative"),
                   At(kHome)};
  FileSystem files;
  Hold(files, {});
  files.Add("/users/user/file", Kind::kDocument);
  WindowRecords records(store, kPlaces);

  const Records started = records.Start(files);

  Expect(started.size() == 8);
  for (const WindowRecord &record : started) {
    Expect(record.folder == kHome);
  }
}

void TestAFolderThatCannotBeDescribedIsTheHomeFolder() {
  WindowStore store;
  store.records = {At("/users/user/a")};
  FileSystem files;
  Hold(files, {"/users/user/a"});
  files.failing["Describe"] = 13;
  WindowRecords records(store, kPlaces);

  Expect(records.Start(files) == Records{At(kHome)});
}

void TestTheTrashsFolderMayBeRemembered() {
  WindowStore store;
  store.records = {At("/users/user/library/trash/items")};
  FileSystem files;
  Hold(files, {"/users/user/library/trash/items"});
  WindowRecords records(store, kPlaces);

  Expect(records.Start(files) == store.records);
}

void TestOnlyTheFirst8RecordsAreStarted() {
  WindowStore store;
  for (int each = 0; each < 10; ++each) {
    store.records.push_back(At(kHome));
  }
  FileSystem files;
  Hold(files, {});
  WindowRecords records(store, kPlaces);

  Expect(records.Start(files).size() == 8);
}

void TestWindowsOpenedAtStartStoreNothingWhenNothingChanged() {
  WindowStore store;
  store.records = {At("/users/user/a"), At(kHome)};
  FileSystem files;
  Hold(files, {"/users/user/a"});
  WindowRecords records(store, kPlaces);
  static_cast<void>(records.Start(files));

  Expect(records.Opened(1));
  Expect(records.Opened(2));

  Expect(store.stores == 0);
}

void TestAFolderThatWasFixedIsStoredOnceTheStartedWindowsAreOpen() {
  WindowStore store;
  store.records = {At("/users/user/gone"), At("/users/user/a")};
  FileSystem files;
  Hold(files, {"/users/user/a"});
  WindowRecords records(store, kPlaces);
  static_cast<void>(records.Start(files));

  Expect(records.Opened(1));
  Expect(store.stores == 0);
  Expect(records.Opened(2));

  Expect(store.stores == 1);
  Expect(store.records == Records{At(kHome), At("/users/user/a")});
}

void TestANewWindowIsRecordedOnTheHomeFolder() {
  WindowStore store;
  FileSystem files;
  Hold(files, {});
  WindowRecords records(store, kPlaces);
  static_cast<void>(records.Start(files));
  Expect(records.Opened(1));

  Expect(records.Opened(2));

  Expect(store.records == Records{At(kHome), At(kHome)});
}

void TestOnlyTheFirst8WindowsOpenedAreRecorded() {
  WindowStore store;
  FileSystem files;
  Hold(files, {});
  WindowRecords records(store, kPlaces);
  static_cast<void>(records.Start(files));

  for (WindowId window = 1; window <= 8; ++window) {
    Expect(records.Opened(window));
  }
  Expect(!records.Opened(9));
  records.Closed(1);
  Expect(!records.Opened(10));

  Expect(store.records.size() == 7);
  records.Changed(9, At("/users/user/a"));
  Expect(store.records.size() == 7);
}

// jscpd:ignore-start (each case starts the records as the others do)
void TestARecordFollowsItsWindowsChanges() {
  WindowStore store;
  FileSystem files;
  Hold(files, {});
  WindowRecords records(store, kPlaces);
  static_cast<void>(records.Start(files));
  Expect(records.Opened(1));
  Expect(records.Opened(2));
  const WindowRecord changed = {.folder = "/users/user/a",
                                .column = Column::kKind,
                                .descending = true,
                                .hidden = true};

  records.Changed(2, changed);

  Expect(store.records == Records{At(kHome), changed});
}
// jscpd:ignore-end

void TestAChangeThatLeavesTheRecordAsItWasStoresNothing() {
  WindowStore store;
  FileSystem files;
  Hold(files, {});
  WindowRecords records(store, kPlaces);
  static_cast<void>(records.Start(files));
  Expect(records.Opened(1));
  const int stored = store.stores;

  records.Changed(1, At(kHome));

  Expect(store.stores == stored);
}

// jscpd:ignore-start (each case starts the records as the others do)
void TestAPathOver1024BytesOrNotUtf8IsRecordedAsTheHomeFolder() {
  WindowStore store;
  FileSystem files;
  Hold(files, {});
  WindowRecords records(store, kPlaces);
  static_cast<void>(records.Start(files));
  Expect(records.Opened(1));
  Expect(records.Opened(2));

  records.Changed(1, At("/users/user/" + std::string(1013, 'a')));
  records.Changed(2, At("/users/user/bad\xff"));

  Expect(store.records == Records{At(kHome), At(kHome)});
}
// jscpd:ignore-end

void TestAPathOfExactly1024BytesIsRecorded() {
  WindowStore store;
  FileSystem files;
  Hold(files, {});
  WindowRecords records(store, kPlaces);
  static_cast<void>(records.Start(files));
  Expect(records.Opened(1));
  const std::string longest = "/users/user/" + std::string(1012, 'a');
  Expect(longest.size() == 1024);

  records.Changed(1, At(longest));

  Expect(store.records == Records{At(longest)});
}

// jscpd:ignore-start (each case starts the records as the others do)
void TestAWindowTheUserClosesLeavesTheRecord() {
  WindowStore store;
  FileSystem files;
  Hold(files, {});
  WindowRecords records(store, kPlaces);
  static_cast<void>(records.Start(files));
  Expect(records.Opened(1));
  Expect(records.Opened(2));
  records.Changed(2, At("/users/user/a"));

  records.Closed(1);

  Expect(store.records == Records{At("/users/user/a")});
}
// jscpd:ignore-end

// jscpd:ignore-start (each case starts the records as the others do)
void TestAQuitLeavesTheRecordsAsTheyAre() {
  WindowStore store;
  FileSystem files;
  Hold(files, {});
  WindowRecords records(store, kPlaces);
  static_cast<void>(records.Start(files));
  Expect(records.Opened(1));
  Expect(records.Opened(2));
  const int stored = store.stores;

  records.Stop();
  records.Closed(1);
  records.Closed(2);

  Expect(store.stores == stored);
  Expect(store.records.size() == 2);
}
// jscpd:ignore-end

void TestAWindowThatIsNotRecordedIsIgnored() {
  WindowStore store;
  FileSystem files;
  Hold(files, {});
  WindowRecords records(store, kPlaces);
  static_cast<void>(records.Start(files));

  records.Changed(7, At("/users/user/a"));
  records.Closed(7);

  Expect(store.stores == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestWithNoRecordsFilesStartsOneWindowOnTheHomeFolder();
  TestFilesStartsAWindowForEachRecordInOrderWithItsOptions();
  TestAFolderThatIsGoneOrNotAFolderOrOutsideHomeIsTheHomeFolder();
  TestAFolderThatCannotBeDescribedIsTheHomeFolder();
  TestTheTrashsFolderMayBeRemembered();
  TestOnlyTheFirst8RecordsAreStarted();
  TestWindowsOpenedAtStartStoreNothingWhenNothingChanged();
  TestAFolderThatWasFixedIsStoredOnceTheStartedWindowsAreOpen();
  TestANewWindowIsRecordedOnTheHomeFolder();
  TestOnlyTheFirst8WindowsOpenedAreRecorded();
  TestARecordFollowsItsWindowsChanges();
  TestAChangeThatLeavesTheRecordAsItWasStoresNothing();
  TestAPathOver1024BytesOrNotUtf8IsRecordedAsTheHomeFolder();
  TestAPathOfExactly1024BytesIsRecorded();
  TestAWindowTheUserClosesLeavesTheRecord();
  TestAQuitLeavesTheRecordsAsTheyAre();
  TestAWindowThatIsNotRecordedIsIgnored();
  return check_status();
}
