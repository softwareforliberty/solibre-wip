// Covers: files-app R15, Q1; file-libraries R6
//
// Go to Folder: the text a folder is shown as, how typed text is parsed, and
// the folder it gives once resolved, with each refusal.
#include <solibre/file-chooser/go_to.h>
#include <solibre/file-chooser/reach.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>

#include <cerrno>
#include <expected>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../org.solibre.file-operations/tests/support/fakes.h"
#include "../support/fakes.h"

namespace {

using solibre::filechooser::GoTo;
using solibre::filechooser::GoToReason;
using solibre::filechooser::GoToRefusal;
using solibre::filechooser::Reach;
using solibre::filechooser::ShownText;
using solibre::filechooser::testing::kHomeOnly;
using solibre::filechooser::testing::kHomeWithTrash;
using solibre::filechooser::testing::kWholeWithTrash;
using solibre::fileoperations::Kind;
using solibre::fileoperations::PlacesOf;
using solibre::testing::Expect;

const solibre::fileoperations::Places kPlaces = PlacesOf("/users/user");

void Fill(solibre::fileoperations::fakes::FileSystem &files) {
  files.AddFolders("/users/user/documents/projects");
  files.AddFolders("/users/user/library/trash/items");
  files.AddFolders("/etc");
  files.Add("/users/user/notes.txt", Kind::kDocument);
  files.Add("/users/user/to-etc", Kind::kLink);
  files.resolved["/users/user/to-etc"] = "/etc";
  files.Add("/users/user/to-projects", Kind::kLink);
  files.resolved["/users/user/to-projects"] = "/users/user/documents/projects";
}

std::expected<std::string, GoToRefusal> Went(
    solibre::fileoperations::fakes::FileSystem &files, const std::string &text,
    Reach reach = kHomeWithTrash) {
  solibre::fileoperations::fakes::FolderSource folders(files);
  return GoTo(text, folders, kPlaces, reach);
}

GoToRefusal Outside() {
  return {.reason = GoToReason::kOutsideHome, .path = {}};
}

GoToRefusal NotPath() { return {.reason = GoToReason::kNotPath, .path = {}}; }

GoToRefusal NoFolder(const std::string &path) {
  return {.reason = GoToReason::kNoFolder, .path = path};
}

void TestTheHomeFolderIsShownAsATilde() {
  Expect(ShownText(kPlaces, "/users/user") == "~");
}

void TestAFolderBelowHomeIsShownAfterATilde() {
  Expect(ShownText(kPlaces, "/users/user/documents") == "~/documents");
  Expect(ShownText(kPlaces, "/users/user/a b/c") == "~/a b/c");
}

void TestTheTrashIsShownAsItsItemsFolder() {
  Expect(ShownText(kPlaces, "/users/user/library/trash/items") ==
         "~/library/trash/items");
  Expect(ShownText(kPlaces, "/users/user/library/trash/items/p") ==
         "~/library/trash/items/p");
}

void TestATildeIsTheHomeFolder() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);

  const auto went = Went(files, "~");

  Expect(went.has_value());
  Expect(*went == "/users/user");
}

void TestATildePathIsBelowTheHomeFolder() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);

  Expect(Went(files, "~/documents/projects") ==
         std::string("/users/user/documents/projects"));
}

void TestAnAbsolutePathIsTakenAsItIs() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);

  Expect(Went(files, "/users/user/documents") ==
         std::string("/users/user/documents"));
}

void TestATrailingSlashIsIgnored() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);

  Expect(Went(files, "~/documents/") == std::string("/users/user/documents"));
  Expect(Went(files, "~/") == std::string("/users/user"));
  Expect(Went(files, "/users/user/") == std::string("/users/user"));
}

void TestTheTrashsItemsFolderCanBeGoneTo() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);

  Expect(Went(files, "~/library/trash/items") ==
         std::string("/users/user/library/trash/items"));
}

void TestEmptyOrRelativeTextIsNoPath() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);

  for (const std::string &text :
       {"", "documents", "~documents", "./a", "//", " ~"}) {
    Expect(Went(files, text) == std::unexpected(NotPath()));
    Expect(Went(files, text, kWholeWithTrash) == std::unexpected(NotPath()));
  }
}

// Covers: files-whole-filesystem R6, R3, R2: at the whole extent Go to Folder
// takes `/`, a path outside the home folder, and a link out of home; the
// folder is given by its resolved path outside the home folder and below
// `places.home` inside it; text that isn't a path, a file and a missing path
// are refused as before. At the home extent what is outside stays refused.
void TestTheWholeExtentGoesToTheRootAndToPathsOutsideHome() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);
  files.Add("/", Kind::kFolder);
  files.AddFolders("/system/current");
  const std::string root(1, '/');

  Expect(Went(files, root, kWholeWithTrash) == root);
  Expect(Went(files, "/system/", kWholeWithTrash) == std::string("/system"));
  Expect(Went(files, "//", kWholeWithTrash) == std::unexpected(NotPath()));
  Expect(Went(files, "~", kWholeWithTrash) == std::string("/users/user"));
  Expect(Went(files, "~/documents", kWholeWithTrash) ==
         std::string("/users/user/documents"));
  Expect(Went(files, "/etc", kWholeWithTrash) == std::string("/etc"));
  Expect(Went(files, "/a/../b", kWholeWithTrash) == std::unexpected(NotPath()));
  Expect(Went(files, "~/to-etc", kWholeWithTrash) == std::string("/etc"));
  Expect(Went(files, "~/notes.txt", kWholeWithTrash) ==
         std::unexpected(NoFolder("/users/user/notes.txt")));
  Expect(Went(files, "/gone", kWholeWithTrash) ==
         std::unexpected(NoFolder("/gone")));
}

void TestALinkOutsideHomeThatLeadsIntoHomeIsGivenBelowTheHomeFolder() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);
  files.Add("/", Kind::kFolder);
  files.Add("/shortcut", Kind::kLink);
  files.resolved["/shortcut"] = "/users/user/documents/projects";

  Expect(Went(files, "/shortcut", kWholeWithTrash) ==
         std::string("/users/user/documents/projects"));
}

void TestTheHomeExtentRefusesTheRootAndWhatIsOutsideHome() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);
  files.Add("/", Kind::kFolder);
  const std::string root(1, '/');

  Expect(Went(files, root) == std::unexpected(Outside()));
  Expect(Went(files, "/etc") == std::unexpected(Outside()));
}

void TestAPathOutsideHomeIsShownAsItself() {
  const std::string root(1, '/');

  Expect(ShownText(kPlaces, "/etc/x") == "/etc/x");
  Expect(ShownText(kPlaces, root) == root);
  Expect(ShownText(kPlaces, "/users/userx") == "/users/userx");
}

void TestAPathOutsideTheHomeFolderIsRefused() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);

  Expect(Went(files, "/etc") == std::unexpected(Outside()));
  Expect(Went(files, "/users") == std::unexpected(Outside()));
  Expect(Went(files, "/users/user2") == std::unexpected(Outside()));
}

void TestADotOrDotDotOrEmptySegmentIsRefused() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);

  for (const std::string &text :
       {"~/..", "~/documents/../notes.txt", "~/./documents", "/users/user/..",
        "~//documents", "/users/user//documents", "~/documents/projects/.."}) {
    Expect(Went(files, text) == std::unexpected(NotPath()));
  }
}

void TestAPathThatIsNotAFolderOrIsGoneIsNoFolder() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);

  Expect(Went(files, "~/notes.txt") ==
         std::unexpected(NoFolder("/users/user/notes.txt")));
  Expect(Went(files, "~/gone") ==
         std::unexpected(NoFolder("/users/user/gone")));
}

void TestALinkIsFollowedToTheFolderItLeadsTo() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);

  Expect(Went(files, "~/to-projects") ==
         std::string("/users/user/documents/projects"));
}

void TestALinkThatLeadsOutsideTheHomeFolderIsRefused() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);

  Expect(Went(files, "~/to-etc") == std::unexpected(Outside()));
}

void TestAPathThatCannotBeResolvedIsNoFolder() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);
  files.failing["Resolve:/users/user/documents"] = EACCES;
  Expect(Went(files, "~/documents") ==
         std::unexpected(NoFolder("/users/user/documents")));
}

void TestAHomeFolderThatIsItselfAPathOfLinksStillContainsItsFolders() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);
  files.resolved["/users/user"] = "/real/home";
  files.resolved["/users/user/documents"] = "/real/home/documents";
  files.nodes["/real/home"] = files.nodes.at("/users/user");
  files.nodes["/real/home/documents"] = files.nodes.at("/users/user/documents");

  const auto went = Went(files, "~/documents");

  Expect(went.has_value());
  Expect(*went == "/users/user/documents");
}

void TestAHomeFolderThatCannotBeResolvedIsTakenAsItIs() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);
  files.failing["Resolve:/users/user"] = EACCES;

  Expect(Went(files, "~/documents") == std::string("/users/user/documents"));
}

// Covers: file-libraries R6: without the Trash reach a path at or below the
// Trash folder, typed or reached through a link, is refused as the Trash; with
// it, it is the folder.
void TestAPathAtOrBelowTheTrashIsRefusedWithoutTheTrashReach() {
  solibre::fileoperations::fakes::FileSystem files;
  Fill(files);
  files.AddFolders("/users/user/library/trash/items/f");
  files.Add("/users/user/to-trash", Kind::kLink);
  files.resolved["/users/user/to-trash"] = "/users/user/library/trash/items";
  solibre::fileoperations::fakes::FolderSource folders(files);
  const GoToRefusal trash{.reason = GoToReason::kTrash, .path = {}};

  for (const char *text : {"~/library/trash", "~/library/trash/items",
                           "~/library/trash/items/f", "~/to-trash"}) {
    const auto without = GoTo(text, folders, kPlaces, kHomeOnly);
    Expect(!without.has_value() && without.error() == trash);
    Expect(GoTo(text, folders, kPlaces, kHomeWithTrash).has_value());
  }
  Expect(GoTo("~/library", folders, kPlaces, kHomeOnly).has_value());
}

}  // namespace

int main() {
  TestTheHomeFolderIsShownAsATilde();
  TestAFolderBelowHomeIsShownAfterATilde();
  TestTheTrashIsShownAsItsItemsFolder();
  TestATildeIsTheHomeFolder();
  TestATildePathIsBelowTheHomeFolder();
  TestAnAbsolutePathIsTakenAsItIs();
  TestATrailingSlashIsIgnored();
  TestTheTrashsItemsFolderCanBeGoneTo();
  TestEmptyOrRelativeTextIsNoPath();
  TestTheWholeExtentGoesToTheRootAndToPathsOutsideHome();
  TestALinkOutsideHomeThatLeadsIntoHomeIsGivenBelowTheHomeFolder();
  TestTheHomeExtentRefusesTheRootAndWhatIsOutsideHome();
  TestAPathOutsideHomeIsShownAsItself();
  TestAPathOutsideTheHomeFolderIsRefused();
  TestADotOrDotDotOrEmptySegmentIsRefused();
  TestAPathThatIsNotAFolderOrIsGoneIsNoFolder();
  TestALinkIsFollowedToTheFolderItLeadsTo();
  TestALinkThatLeadsOutsideTheHomeFolderIsRefused();
  TestAPathThatCannotBeResolvedIsNoFolder();
  TestAHomeFolderThatIsItselfAPathOfLinksStillContainsItsFolders();
  TestAHomeFolderThatCannotBeResolvedIsTakenAsItIs();
  TestAPathAtOrBelowTheTrashIsRefusedWithoutTheTrashReach();
  return check_status();
}
