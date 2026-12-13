// Covers: gui-toolchain R17, R18, R27
//
// The context functions, through libudev.h: making a context with fake roots
// and with the hierarchy's, and counting and freeing its references.
#include <cerrno>
#include <filesystem>

#include <solibre/paths.h>

#include "../../../../../tests/support/check.h"
#include "../api_support.h"
#include "../fake_tree.h"
#include "api/handles.h"
#include "libudev.h"

namespace {

namespace fs = std::filesystem;

using solibre::udev::MakeContext;
using solibre::udev::NullSetsErrno;
using solibre::udev::Tree;

void TestAContextOverAFolderIsMade(const Tree &tree) {
  udev *context = MakeContext(tree.Root(), "/dev");
  CHECK(context != nullptr);
  CHECK(udev_unref(context) == nullptr);
}

void TestAContextOverAMissingFolderIsNotMade(const Tree &tree) {
  CHECK(NullSetsErrno([&] {
          return MakeContext(tree.Root() + "/none", "/dev");
        }) == ENOENT);
}

void TestARefGivesTheSameContextAndTheLastUnrefFreesIt(const Tree &tree) {
  udev *context = MakeContext(tree.Root(), "/dev");
  CHECK(udev_ref(context) == context);
  CHECK(udev_unref(context) == context);
  CHECK(udev_unref(context) == nullptr);
}

void TestNoContextHasNoReferences() {
  CHECK(udev_ref(nullptr) == nullptr);
  CHECK(udev_unref(nullptr) == nullptr);
}

void TestNewReadsTheHierarchysKernelFolder() {
  if (fs::exists(SOLIBRE_PATH_VIRTUAL_KERNEL)) {
    return;  // a machine with the hierarchy: its sysfs is there
  }
  CHECK(NullSetsErrno([&] { return udev_new(); }) == ENOENT);
}

}  // namespace

int main(int argc, char *argv[]) {
  TestNoContextHasNoReferences();
  TestNewReadsTheHierarchysKernelFolder();
  solibre::udev::RunTreeCases(
      argc, argv,
      {
          TestAContextOverAFolderIsMade,
          TestAContextOverAMissingFolderIsNotMade,
          TestARefGivesTheSameContextAndTheLastUnrefFreesIt,
      });
  return check_status();
}
