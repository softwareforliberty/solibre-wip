// Covers: files-app R15, Q1
//
// Go to Folder: the text a folder is shown as, how typed text is parsed, and
// the folder it gives once resolved, with each refusal.
#include "core/go_to.h"

#include <cerrno>
#include <expected>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "browse/core/files_ports.h"
#include "browse/core/places.h"
#include "core/failure.h"
#include "fakes.h"

namespace {

using solibre::files::Failure;
using solibre::files::GoTo;
using solibre::files::Kind;
using solibre::files::PlacesOf;
using solibre::files::Reason;
using solibre::files::ShownText;
using solibre::files::fakes::FileSystem;
using solibre::testing::Expect;

const solibre::files::Places kPlaces = PlacesOf("/users/user");

void Fill(FileSystem &files) {
  files.AddFolders("/users/user/documents/projects");
  files.AddFolders("/users/user/library/trash/items");
  files.Add("/users/user/notes.txt", Kind::kDocument);
  files.Add("/users/user/to-etc", Kind::kLink);
  files.resolved["/users/user/to-etc"] = "/etc";
  files.Add("/users/user/to-projects", Kind::kLink);
  files.resolved["/users/user/to-projects"] = "/users/user/documents/projects";
}

std::expected<std::string, Failure> Went(FileSystem &files,
                                         const std::string &text) {
  return GoTo(text, files, kPlaces);
}

Failure Outside() { return {.reason = Reason::kOutsideHome, .name = {}}; }

Failure NoFolder(const std::string &path) {
  return {.reason = Reason::kNoFolder, .name = path};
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
  FileSystem files;
  Fill(files);

  const auto went = Went(files, "~");

  Expect(went.has_value());
  Expect(*went == "/users/user");
}

void TestATildePathIsBelowTheHomeFolder() {
  FileSystem files;
  Fill(files);

  Expect(Went(files, "~/documents/projects") ==
         std::string("/users/user/documents/projects"));
}

void TestAnAbsolutePathIsTakenAsItIs() {
  FileSystem files;
  Fill(files);

  Expect(Went(files, "/users/user/documents") ==
         std::string("/users/user/documents"));
}

void TestATrailingSlashIsIgnored() {
  FileSystem files;
  Fill(files);

  Expect(Went(files, "~/documents/") == std::string("/users/user/documents"));
  Expect(Went(files, "~/") == std::string("/users/user"));
  Expect(Went(files, "/users/user/") == std::string("/users/user"));
}

void TestTheTrashsItemsFolderCanBeGoneTo() {
  FileSystem files;
  Fill(files);

  Expect(Went(files, "~/library/trash/items") ==
         std::string("/users/user/library/trash/items"));
}

void TestEmptyOrRelativeTextIsOutsideTheHomeFolder() {
  FileSystem files;
  Fill(files);

  for (const std::string &text :
       {"", "documents", "~documents", "./a", "/", "//", " ~"}) {
    Expect(Went(files, text) == std::unexpected(Outside()));
  }
}

void TestAPathOutsideTheHomeFolderIsRefused() {
  FileSystem files;
  Fill(files);

  Expect(Went(files, "/etc") == std::unexpected(Outside()));
  Expect(Went(files, "/users") == std::unexpected(Outside()));
  Expect(Went(files, "/users/user2") == std::unexpected(Outside()));
}

void TestADotOrDotDotOrEmptySegmentIsRefused() {
  FileSystem files;
  Fill(files);

  for (const std::string &text :
       {"~/..", "~/documents/../notes.txt", "~/./documents", "/users/user/..",
        "~//documents", "/users/user//documents", "~/documents/projects/.."}) {
    Expect(Went(files, text) == std::unexpected(Outside()));
  }
}

void TestAPathThatIsNotAFolderOrIsGoneIsNoFolder() {
  FileSystem files;
  Fill(files);

  Expect(Went(files, "~/notes.txt") ==
         std::unexpected(NoFolder("/users/user/notes.txt")));
  Expect(Went(files, "~/gone") ==
         std::unexpected(NoFolder("/users/user/gone")));
}

void TestALinkIsFollowedToTheFolderItLeadsTo() {
  FileSystem files;
  Fill(files);

  Expect(Went(files, "~/to-projects") ==
         std::string("/users/user/documents/projects"));
}

void TestALinkThatLeadsOutsideTheHomeFolderIsRefused() {
  FileSystem files;
  Fill(files);

  Expect(Went(files, "~/to-etc") == std::unexpected(Outside()));
}

void TestAPathThatCannotBeResolvedOrDescribedIsNoFolder() {
  FileSystem files;
  Fill(files);
  files.failing["Resolve:/users/user/documents"] = EACCES;
  Expect(Went(files, "~/documents") ==
         std::unexpected(NoFolder("/users/user/documents")));

  files.failing["Describe"] = EACCES;
  Expect(Went(files, "~/documents") ==
         std::unexpected(NoFolder("/users/user/documents")));
}

void TestAHomeFolderThatIsItselfAPathOfLinksStillContainsItsFolders() {
  FileSystem files;
  Fill(files);
  files.resolved["/users/user"] = "/real/home";
  files.resolved["/users/user/documents"] = "/real/home/documents";
  files.nodes["/real/home/documents"] = files.nodes.at("/users/user/documents");

  const auto went = Went(files, "~/documents");

  Expect(went.has_value());
  Expect(*went == "/users/user/documents");
}

void TestAHomeFolderThatCannotBeResolvedIsTakenAsItIs() {
  FileSystem files;
  Fill(files);
  files.failing["Resolve:/users/user"] = EACCES;

  Expect(Went(files, "~/documents") == std::string("/users/user/documents"));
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
  TestEmptyOrRelativeTextIsOutsideTheHomeFolder();
  TestAPathOutsideTheHomeFolderIsRefused();
  TestADotOrDotDotOrEmptySegmentIsRefused();
  TestAPathThatIsNotAFolderOrIsGoneIsNoFolder();
  TestALinkIsFollowedToTheFolderItLeadsTo();
  TestALinkThatLeadsOutsideTheHomeFolderIsRefused();
  TestAPathThatCannotBeResolvedOrDescribedIsNoFolder();
  TestAHomeFolderThatIsItselfAPathOfLinksStillContainsItsFolders();
  TestAHomeFolderThatCannotBeResolvedIsTakenAsItIs();
  return check_status();
}
