// Covers: files-whole-filesystem R11
//
// The fake folders the chooser's tests use answer `Writable` as the port says:
// a folder is writable unless the test listed it as not.
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/fakes.h"

// jscpd:ignore-start (the same case over the other library's fake)
namespace {

using solibre::filechooser::testing::FakeFolders;
using solibre::testing::Expect;

void TestAFolderIsWritableUnlessTheTestListsItAsNot() {
  FakeFolders folders;
  folders.Set("/data/open", {});
  folders.Set("/data/locked", {});
  folders.unwritable.insert("/data/locked");

  Expect(folders.Writable("/data/open"));
  Expect(!folders.Writable("/data/locked"));
}

}  // namespace
// jscpd:ignore-end

int main() {
  TestAFolderIsWritableUnlessTheTestListsItAsNot();
  return check_status();
}
