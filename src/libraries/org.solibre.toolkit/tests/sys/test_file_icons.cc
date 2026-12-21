// Covers: desktop R37; file-libraries R31, R32
//
// The icon files an app reads from its bundle: regular files only, opened
// with no link followed and no wait, and at most 40 KiB.
#include "sys/file_icons.h"

#include <cerrno>
#include <cstddef>
#include <fstream>
#include <ios>
#include <span>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "core/icons.h"

// The sizes are the Icon files' limit and arbitrary values in them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::testing::ScratchTree;
using solibre::toolkit::detail::FileIcons;
using solibre::toolkit::detail::kMaxIconBytes;

// Writes `size` bytes of `fill` to the file.
void Write(const ScratchTree &tree, const std::string &relative,
           std::size_t size, char fill) {
  tree.File(relative);
  std::ofstream file(tree.Root() + "/" + relative,
                     std::ios::binary | std::ios::trunc);
  const std::string bytes(size, fill);
  file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

// Covers: desktop R37: a regular file is read whole.
void TestARegularFileIsReadWhole(const std::string &scratch) {
  const ScratchTree tree(scratch);
  Write(tree, "icons/app-1x.pam", 1000, 'a');
  Write(tree, "icons/empty.pam", 0, 'a');
  FileIcons files;

  const auto bytes = files.Read(tree.Root() + "/icons/app-1x.pam");
  const auto none = files.Read(tree.Root() + "/icons/empty.pam");

  Expect(bytes.has_value() && bytes->size() == 1000);
  Expect(bytes.has_value() && bytes->front() == 'a');
  Expect(none.has_value() && none->empty());
}

// Covers: desktop R37: up to 40 KiB, and no more.
void TestAFileOverFortyKibIsRefused(const std::string &scratch) {
  const ScratchTree tree(scratch);
  Write(tree, "exact.pam", kMaxIconBytes, 'x');
  Write(tree, "over.pam", kMaxIconBytes + 1, 'x');
  FileIcons files;

  const auto exact = files.Read(tree.Root() + "/exact.pam");
  Expect(exact.has_value() && exact->size() == kMaxIconBytes);
  Expect(!files.Read(tree.Root() + "/over.pam").has_value());
}

// Covers: desktop R37: a path that isn't a regular file is refused with
// no link followed and no wait: a link, a folder, a missing path and a FIFO,
// which would hold a read until something wrote to it.
void TestAnythingButARegularFileIsRefusedWithoutWaiting(
    const std::string &scratch) {
  const ScratchTree tree(scratch);
  Write(tree, "real.pam", 10, 'r');
  tree.Link("link.pam", tree.Root() + "/real.pam");
  tree.Dir("folder.pam");
  tree.Fifo("fifo.pam");
  FileIcons files;

  Expect(files.Read(tree.Root() + "/real.pam").has_value());
  Expect(!files.Read(tree.Root() + "/link.pam").has_value());
  Expect(!files.Read(tree.Root() + "/folder.pam").has_value());
  Expect(!files.Read(tree.Root() + "/fifo.pam").has_value());
  Expect(!files.Read(tree.Root() + "/missing.pam").has_value());
}

// Covers: desktop R37: an `errno` left by an earlier interrupted call is not
// an interrupted read, and the file is read whole.
void TestAStaleInterruptedErrnoIsNotAnInterruptedRead(
    const std::string &scratch) {
  const ScratchTree tree(scratch);
  Write(tree, "icons/app-1x.pam", 1000, 'a');
  FileIcons files;

  errno = EINTR;
  const auto bytes = files.Read(tree.Root() + "/icons/app-1x.pam");

  Expect(bytes.has_value() && bytes->size() == 1000);
}

// Covers: toolkit-parts R29: the generic app icon is in the toolkit's bundle
// folder of the running system, the library's folder of its ABI major.
void TestTheGenericFolderIsTheToolkitsBundleFolder() {
  FileIcons files;

  Expect(files.GenericFolder() ==
         "/system/current/libraries/org.solibre.toolkit/0");
}

// Covers: file-libraries R31, R32: the theme and the default theme are both
// the default icon theme's folder of the running system.
void TestTheThemeIsTheDefaultThemesFolder() {
  FileIcons files;

  Expect(files.ThemeFolder() == "/system/current/icons/org.solibre.icons");
  Expect(files.DefaultThemeFolder() == files.ThemeFolder());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  const std::span<char *> args(argv, static_cast<std::size_t>(argc));
  const std::string scratch = args.size() > 1 ? args[1] : "/tmp";
  TestARegularFileIsReadWhole(scratch);
  TestAFileOverFortyKibIsRefused(scratch);
  TestAStaleInterruptedErrnoIsNotAnInterruptedRead(scratch);
  TestAnythingButARegularFileIsRefusedWithoutWaiting(scratch);
  TestTheGenericFolderIsTheToolkitsBundleFolder();
  TestTheThemeIsTheDefaultThemesFolder();
  return check_status();
}
