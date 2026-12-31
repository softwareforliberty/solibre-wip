// Covers: files-whole-filesystem R11
//
// The fake folder source the apps' core tests use answers `Writable` as the
// port says: a folder is writable unless the test listed it as not.
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/fakes.h"

namespace {

using solibre::fileoperations::fakes::FileSystem;
using solibre::fileoperations::fakes::FolderSource;
using solibre::testing::Expect;

void TestAFolderIsWritableUnlessTheTestListsItAsNot() {
  FileSystem files;
  files.AddFolders("/data/open");
  files.AddFolders("/data/locked");
  FolderSource folders(files);
  folders.unwritable.insert("/data/locked");

  Expect(folders.Writable("/data/open"));
  Expect(!folders.Writable("/data/locked"));
}

}  // namespace

int main() {
  TestAFolderIsWritableUnlessTheTestListsItAsNot();
  return check_status();
}
