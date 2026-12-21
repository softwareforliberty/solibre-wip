// Covers: text-editor R18, R31
//
// Files' bundle folder, whose icons Text Editor's and Spreadsheet's Save and
// Open windows show.
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "browse/sys/bundle_folder.h"

namespace {

using solibre::files::FilesBundleFolder;
using solibre::testing::Expect;

void TestFilesBundleFolderIsFilesAppInTheCurrentApplications() {
  Expect(FilesBundleFolder() == "/system/current/applications/files.app");
}

}  // namespace

int main() {
  TestFilesBundleFolderIsFilesAppInTheCurrentApplications();
  return check_status();
}
