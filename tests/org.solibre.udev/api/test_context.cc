// Covers: gui-toolchain R17, R18, R27
//
// The context functions, through libudev.h: making a context with fake roots
// and with the hierarchy's, and counting and freeing its references.
#include <cerrno>
#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <system_error>
#include <vector>

#include <solibre/paths.h>

#include "../../support/check.h"
#include "../fake_tree.h"
#include "api/handles.h"
#include "libudev.h"

namespace {

namespace fs = std::filesystem;

using solibre::udev::MakeContext;
using solibre::udev::Tree;

void TestAContextOverAFolderIsMade(const Tree &tree) {
  udev *context = MakeContext(tree.Root(), "/dev");
  CHECK(context != nullptr);
  CHECK(udev_unref(context) == nullptr);
}

void TestAContextOverAMissingFolderIsNotMade(const Tree &tree) {
  errno = 0;
  CHECK(MakeContext(tree.Root() + "/none", "/dev") == nullptr);
  CHECK(errno == ENOENT);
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
  errno = 0;
  CHECK(udev_new() == nullptr);
  CHECK(errno == ENOENT);
}

}  // namespace

int main(int argc, char *argv[]) {
  const std::span<char *> arguments(argv, static_cast<std::size_t>(argc));
  const std::string scratch =
      arguments.size() > 1 ? arguments[1] : fs::temp_directory_path().string();
  std::error_code error;
  fs::create_directories(scratch, error);
  TestNoContextHasNoReferences();
  TestNewReadsTheHierarchysKernelFolder();
  const std::vector<void (*)(const Tree &)> cases = {
      TestAContextOverAFolderIsMade,
      TestAContextOverAMissingFolderIsNotMade,
      TestARefGivesTheSameContextAndTheLastUnrefFreesIt,
  };
  for (const auto test_case : cases) {
    const Tree tree(scratch);
    test_case(tree);
  }
  return check_status();
}
