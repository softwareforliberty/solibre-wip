// Covers: file-tracking R19, R22, R23, R25
//
// The File menu's Open Recent submenu through the public API, over a fake
// watcher and a fake recent store: its entries newest first, then a separator
// and Clear Menu, rebuilt as the list changes; a pick opens the file.
#include <cerrno>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/documents_rig.h"
#include "protocol/app.h"
#include "solibre/app-framework/document.h"
#include "solibre/app-framework/document_files.h"

namespace {

namespace app = solibre::display::protocol::app;
using solibre::appframework::DocumentOptions;
using solibre::appframework::ReadFailure;
using solibre::appframework::testing::DocumentRig;
using solibre::testing::Expect;

using Titles = std::vector<std::string>;

const std::string kNotes = "/users/user/notes.txt";
const std::string kOther = "/users/user/other.txt";

// The numbers items are given in the order the menus are built: New, Open…,
// the Open Recent item, then its first entry.
constexpr std::uint32_t kFirstEntry = 4;

DocumentOptions Options() {
  DocumentOptions options;
  options.edit_menu = true;
  return options;
}

// The titles of the Open Recent items as last sent; a separator reads empty.
Titles RecentTitles(DocumentRig &rig) {
  Titles titles;
  for (const auto &item : rig.SubmenuItems("File", "Open Recent")) {
    titles.emplace_back(item.title);
  }
  return titles;
}

// Starts the rig with `paths` as the recent documents, each of them a file.
void StartWithRecent(DocumentRig &rig, const Titles &paths) {
  rig.recent.held = paths;
  for (const std::string &path : paths) {
    rig.files.existing.insert(path);
  }
  rig.files.contents[kNotes] = "hello";
  Expect(rig.controller.Start().has_value());
}

// Runs a turn in which `item` is picked, after `before`, and one more.
void PickThen(DocumentRig &rig, std::uint32_t item,
              std::function<void()> before = nullptr) {
  Expect(rig.Turns({{.act = std::move(before), .sent = {app::Picked{item}}},
                    {.act = nullptr, .sent = {}}}) == 1);
}

// R19, R22: the submenu lists the entries newest first, then a separator and
// Clear Menu.
void TestTheSubmenuListsTheRecentDocumentsThenClearMenu() {
  DocumentRig rig(Options());
  StartWithRecent(rig, {kNotes, kOther});
  Expect(rig.harness.Run() == 1);

  Expect(RecentTitles(rig) ==
         (Titles{"notes.txt", "other.txt", "", "Clear Menu"}));
}

// R19, R25: with nothing recent, only Clear Menu shows, disabled.
void TestAnEmptyListShowsOnlyAClearMenuThatIsDisabled() {
  DocumentRig rig(Options());

  Expect(rig.controller.Start().has_value());
  Expect(rig.harness.Run() == 1);

  Expect(RecentTitles(rig) == (Titles{"Clear Menu"}));
  Expect(!rig.SubmenuItems("File", "Open Recent").at(0).enabled);
}

// R19, R20: a file opened is shown first as soon as it opens.
void TestAnOpenedFileIsShownFirst() {
  DocumentRig rig(Options());
  rig.files.existing.insert(kNotes);
  rig.files.contents[kNotes] = "hello";
  Expect(rig.controller.Start().has_value());

  Expect(rig.Turns({{.act = nullptr, .sent = {app::Open{kNotes}}},
                    {.act = nullptr, .sent = {}}}) == 1);

  Expect(RecentTitles(rig) == (Titles{"notes.txt", "", "Clear Menu"}));
  Expect(rig.SubmenuItems("File", "Open Recent").at(2).enabled);
}

// R23: picking an entry opens its path.
void TestPickingAnEntryOpensItsFile() {
  DocumentRig rig(Options());
  StartWithRecent(rig, {kNotes});

  PickThen(rig, kFirstEntry);

  Expect(rig.WindowTitles() == (Titles{"Untitled", "notes.txt"}));
}

// R23: an entry whose file is gone shows the Open failed alert and drops.
void TestPickingAnEntryWhoseFileIsGoneDropsItAndShowsTheAlert() {
  DocumentRig rig(Options());
  StartWithRecent(rig, {kNotes, kOther});

  PickThen(rig, kFirstEntry, [&rig] {
    rig.files.existing.erase(kNotes);
    rig.files.contents.erase(kNotes);
  });

  Expect(rig.SaidTextStartingWith(
      "\xE2\x80\x9Cnotes.txt\xE2\x80\x9D can't be opened: No such file"));
  Expect(rig.recent.held == (Titles{kOther}));
  Expect(RecentTitles(rig) == (Titles{"other.txt", "", "Clear Menu"}));
}

// R23: another failure than a missing file keeps the entry, and shows the
// alert.
void TestPickingAnEntryThatCantBeReadKeepsItAndShowsTheAlert() {
  DocumentRig rig(Options());
  StartWithRecent(rig, {kNotes, kOther});

  PickThen(rig, kFirstEntry, [&rig] {
    rig.files.failures[kNotes] =
        ReadFailure{.kind = ReadFailure::Kind::kError, .error = EACCES};
  });

  Expect(rig.SaidTextStartingWith(
      "\xE2\x80\x9Cnotes.txt\xE2\x80\x9D can't be opened: Permission denied"));
  Expect(rig.recent.held == (Titles{kNotes, kOther}));
}

// R25: Clear Menu empties the list, and is then disabled.
void TestClearMenuEmptiesTheList() {
  DocumentRig rig(Options());
  StartWithRecent(rig, {kNotes});

  // With one entry, Clear Menu is the item after it.
  PickThen(rig, kFirstEntry + 1);

  Expect(rig.recent.held.empty());
  Expect(RecentTitles(rig) == (Titles{"Clear Menu"}));
  Expect(!rig.SubmenuItems("File", "Open Recent").at(0).enabled);
}

}  // namespace

int main() {
  TestPickingAnEntryOpensItsFile();
  TestPickingAnEntryWhoseFileIsGoneDropsItAndShowsTheAlert();
  TestPickingAnEntryThatCantBeReadKeepsItAndShowsTheAlert();
  TestClearMenuEmptiesTheList();
  TestTheSubmenuListsTheRecentDocumentsThenClearMenu();
  TestAnEmptyListShowsOnlyAClearMenuThatIsDisabled();
  TestAnOpenedFileIsShownFirst();
  return check_status();
}
