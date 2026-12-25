// Covers: file-tracking R11
//
// Where the Save window of a document whose file is gone starts: the file's
// last name in the folder it last had.
#include "../../core/save_start.h"

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::appframework::detail::SaveStart;
using solibre::appframework::detail::SaveStartOf;
using solibre::testing::Expect;

void TestTheStartIsTheLastNameInTheLastFolder() {
  const SaveStart start = SaveStartOf("/users/user/documents/notes.txt", "x");

  Expect(start.folder == "/users/user/documents");
  Expect(start.name == "notes.txt");
}

void TestAFileAtTheRootStartsInTheRoot() {
  const SaveStart start = SaveStartOf("/notes.txt", "x");

  Expect(start.folder == "/");
  Expect(start.name == "notes.txt");
}

void TestANameThatIsNotValidUtf8GivesTheUntitledName() {
  const SaveStart start = SaveStartOf("/users/user/bad-\xFF", "Untitled");

  Expect(start.folder == "/users/user");
  Expect(start.name == "Untitled");
}

void TestAPathWithNoFolderStartsInNone() {
  const SaveStart start = SaveStartOf("notes.txt", "x");

  Expect(start.folder.empty());
  Expect(start.name == "notes.txt");
}

}  // namespace

int main() {
  TestAFileAtTheRootStartsInTheRoot();
  TestANameThatIsNotValidUtf8GivesTheUntitledName();
  TestAPathWithNoFolderStartsInNone();
  TestTheStartIsTheLastNameInTheLastFolder();
  return check_status();
}
