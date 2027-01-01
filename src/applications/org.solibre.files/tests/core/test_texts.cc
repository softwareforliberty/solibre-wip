// Covers: files-app R5, R10, R26, R28, Messages; file-libraries R6;
// files-whole-filesystem R4, R6
//
// Each line of text Files' cores give: the rules and failures of Messages, the
// status bar, the Properties window's title and rows, and the Empty Trash
// window's text.
// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include "core/texts.h"

#include <cerrno>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include <solibre/file-chooser/go_to.h>
#include <solibre/file-operations/entry_names.h>
#include <solibre/file-operations/failure.h>
#include <solibre/file-operations/ports.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/pins.h"
// jscpd:ignore-end

// The sizes, times and modes are the spec's own examples.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::filechooser::GoToReason;
using solibre::fileoperations::Entry;
using solibre::fileoperations::Kind;
using solibre::fileoperations::NameRule;
using solibre::fileoperations::Reason;
using solibre::files::EmptyTrashText;
using solibre::files::FailureLine;
using solibre::files::GoToLine;
using solibre::files::PermissionsText;
using solibre::files::PinTooLong;
using solibre::files::PinTooLongLine;
using solibre::files::PropertiesRows;
using solibre::files::PropertiesTitle;
using solibre::files::PropertyRow;
using solibre::files::RuleLine;
using solibre::files::StatusSelection;
using solibre::files::StatusText;
using solibre::testing::Expect;

using Rows = std::vector<PropertyRow>;

std::string Line(Reason reason, const std::string &name, int error = 0,
                 std::size_t count = 0) {
  return FailureLine(
      {.reason = reason, .name = name, .error = error, .count = count});
}

void TestEachNameRuleHasItsLineInMessagesOrder() {
  Expect(RuleLine(NameRule::kEmpty, "") == "A name can't be empty");
  Expect(RuleLine(NameRule::kSlash, "") == "A name can't contain /");
  Expect(RuleLine(NameRule::kDot, "") == "A name can't be . or ..");
  Expect(RuleLine(NameRule::kTooLong, "") == "A name can be at most 255 bytes");
  Expect(RuleLine(NameRule::kTaken, "notes.txt") ==
         "notes.txt is already taken");
}

void TestTheOperationsFailuresNameTheirVerbAndTheCause() {
  Expect(Line(Reason::kMakeFolder, "a", EACCES) ==
         "Couldn't make the folder a: Permission denied");
  Expect(Line(Reason::kRename, "a", ENOENT) ==
         "Couldn't rename a: No such file or directory");
  Expect(Line(Reason::kMoveToTrash, "a", EXDEV) ==
         "Couldn't move to the Trash a: Invalid cross-device link");
  Expect(Line(Reason::kPutBack, "a", EACCES) ==
         "Couldn't put back a: Permission denied");
  Expect(Line(Reason::kDuplicate, "a", ENOSPC) ==
         "Couldn't duplicate a: No space left on device");
}

void TestTheRefusalsHaveTheirOwnLines() {
  Expect(Line(Reason::kPutBackNoFolder, "a") ==
         "Couldn't put back a: its folder is gone");
  Expect(Line(Reason::kPutBackTaken, "a") ==
         "Couldn't put back a: a is already there");
  Expect(Line(Reason::kTooBig, "a") ==
         "Couldn't duplicate a: it's over 64 MB or 1,000 items");
  Expect(Line(Reason::kSpecialFile, "a") ==
         "Couldn't duplicate a: it holds a special file");
  Expect(Line(Reason::kUndoChanged, "a") == "Couldn't undo: a has changed");
}

void TestGoToFolderRefusalsHaveTheirOwnLines() {
  // Covers: files-whole-filesystem R6
  Expect(GoToLine({.reason = GoToReason::kNotPath, .path = "a"}) ==
         "Type a path that starts with / or ~");
  Expect(GoToLine({.reason = GoToReason::kOutsideHome, .path = ""}) ==
         "Type a path that starts with / or ~");
  Expect(GoToLine({.reason = GoToReason::kNoFolder, .path = "/users/user/x"}) ==
         "There's no folder at /users/user/x");
  Expect(GoToLine({.reason = GoToReason::kTrash, .path = ""}) ==
         "The Trash can't be shown here");
}

void TestAPinPathThatIsTooLongNamesTheFolder() {
  Expect(PinTooLongLine(PinTooLong{.name = "a"}) ==
         "Couldn't add a to the sidebar: its path is too long");
}

void TestEmptyTrashCountsTheItemsItCouldNotDelete() {
  Expect(Line(Reason::kEmptyTrash, "", 0, 1) ==
         "Couldn't delete 1 item in the Trash");
  Expect(Line(Reason::kEmptyTrash, "", 0, 3) ==
         "Couldn't delete 3 items in the Trash");
}

void TestTheStatusBarGivesTheCountAndTheSizeOfTheDocuments() {
  Expect(StatusText(0, 0, std::nullopt) == "0 items, 0 bytes");
  Expect(StatusText(1, 1, std::nullopt) == "1 item, 1 byte");
  Expect(StatusText(12, 1234, std::nullopt) == "12 items, 1.2 KB");
}

void TestTheStatusBarAddsTheSelectedEntry() {
  const StatusSelection selected{.name = "notes.txt", .size_text = "5 bytes"};

  Expect(StatusText(3, 2000, selected) ==
         "3 items, 2.0 KB \xe2\x80\x94 notes.txt, 5 bytes");
}

void TestTheModeIsGivenAsLettersAndOctal() {
  Expect(PermissionsText(0750) == "rwxr-x--- (750)");
  Expect(PermissionsText(0644) == "rw-r--r-- (644)");
  Expect(PermissionsText(0) == "--------- (0)");
  Expect(PermissionsText(0777) == "rwxrwxrwx (777)");
  Expect(PermissionsText(04755) == "rwxr-xr-x (755)");
}

void TestThePropertiesTitleNamesTheEntry() {
  Expect(PropertiesTitle("/users/user/notes.txt") == "notes.txt Properties");
  Expect(PropertiesTitle("/users/user/bad\xff") ==
         "bad\xef\xbf\xbd Properties");
}

// Covers: files-whole-filesystem R4
void TestTheComputersPropertiesTitleNamesTheComputer() {
  Expect(PropertiesTitle("/") == "Computer Properties");
}

void TestADocumentsPropertiesGiveItsSizeInBytesToo() {
  const Entry entry{.name = "notes.txt",
                    .kind = Kind::kDocument,
                    .size = 1234,
                    .modified = 0,
                    .mode = 0644};

  const Rows rows = PropertiesRows("/users/user/notes.txt", entry, "Text", "");

  const Rows expected{{.label = "Path", .value = "/users/user/notes.txt"},
                      {.label = "Kind", .value = "Text"},
                      {.label = "Size", .value = "1.2 KB (1234 bytes)"},
                      {.label = "Modified", .value = "1970-01-01 00:00:00 UTC"},
                      {.label = "Permissions", .value = "rw-r--r-- (644)"}};
  Expect(rows == expected);
}

void TestAFoldersPropertiesGiveItsCount() {
  const Entry entry{.name = "docs",
                    .kind = Kind::kFolder,
                    .size = 4096,
                    .modified = 86400,
                    .mode = 0750};

  const Rows rows =
      PropertiesRows("/users/user/docs", entry, "Folder", "3 items");

  Expect(rows.at(2).value == "3 items");
  Expect(rows.at(3).value == "1970-01-02 00:00:00 UTC");
  Expect(rows.at(4).value == "rwxr-x--- (750)");
}

void TestOtherEntriesHaveNoSizeAndAnUnreadTimeIsADash() {
  const Entry entry{.name = "link",
                    .kind = Kind::kLink,
                    .size = 5,
                    .modified = std::nullopt,
                    .mode = 0777};

  const Rows rows = PropertiesRows("/users/user/link", entry, "Link", "");

  Expect(rows.at(2).value == "\xe2\x80\x94");
  Expect(rows.at(3).value == "\xe2\x80\x94");
}

void TestThePathShowsABadByteAsTheReplacementCharacter() {
  const Entry entry{.name = "bad"};

  const Rows rows =
      PropertiesRows("/users/user/bad\xff", entry, "Document", "");

  Expect(rows.at(0).value == "/users/user/bad\xef\xbf\xbd");
}

void TestTheEmptyTrashTextCountsTheItems() {
  Expect(EmptyTrashText(1) ==
         "Delete the 1 item in the Trash for good? This can't be undone.");
  Expect(EmptyTrashText(42) ==
         "Delete the 42 items in the Trash for good? This can't be undone.");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEachNameRuleHasItsLineInMessagesOrder();
  TestTheOperationsFailuresNameTheirVerbAndTheCause();
  TestTheRefusalsHaveTheirOwnLines();
  TestGoToFolderRefusalsHaveTheirOwnLines();
  TestAPinPathThatIsTooLongNamesTheFolder();
  TestEmptyTrashCountsTheItemsItCouldNotDelete();
  TestTheStatusBarGivesTheCountAndTheSizeOfTheDocuments();
  TestTheStatusBarAddsTheSelectedEntry();
  TestTheModeIsGivenAsLettersAndOctal();
  TestThePropertiesTitleNamesTheEntry();
  TestTheComputersPropertiesTitleNamesTheComputer();
  TestADocumentsPropertiesGiveItsSizeInBytesToo();
  TestAFoldersPropertiesGiveItsCount();
  TestOtherEntriesHaveNoSizeAndAnUnreadTimeIsADash();
  TestThePathShowsABadByteAsTheReplacementCharacter();
  TestTheEmptyTrashTextCountsTheItems();
  return check_status();
}
