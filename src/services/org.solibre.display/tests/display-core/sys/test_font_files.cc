// Covers: scene-workers R28
//
// The font files of a theme, opened once: their bytes for the core's own text
// layer, and the same descriptors, read-only and in `FontFiles` order, for the
// workers (R28). Over files in a scratch tree.
#include "sys/font_files.h"

#include <fcntl.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <span>
#include <string>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../../../../../tests/support/cxx/open_path.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "drawing/theme.h"
#include "kit/unique_fd.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::FontFileSet;
using solibre::display::FontRef;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::testing::ScratchTree;

void Put(const ScratchTree &tree, const std::string &name,
         const std::string &text) {
  std::ofstream(tree.Root() + "/" + name) << text;
}

// The file of a font reference, in the scratch tree.
FontFileSet::PathOf In(const ScratchTree &tree) {
  return [root = tree.Root()](const FontRef &ref) {
    return root + "/" + ref.bundle + "-" + ref.file;
  };
}

std::string Text(std::span<const std::uint8_t> bytes) {
  return {bytes.begin(), bytes.end()};
}

// The two font files of the tests' folder, opened as a set.
auto OpenTwoFiles(const ScratchTree &tree) {
  Put(tree, "a-One.ttf", "first font");
  Put(tree, "b-Two.ttf", "second");
  return FontFileSet::Open(
      {{.bundle = "a", .file = "One.ttf"}, {.bundle = "b", .file = "Two.ttf"}},
      In(tree));
}

void TestEachFileIsOpenedAndMappedInTheOrderGiven(const ScratchTree &tree) {
  auto set = OpenTwoFiles(tree);
  Expect(set.has_value());
  if (!set.has_value()) {
    return;
  }
  Expect(Text((*set)->Bytes(0)) == "first font");
  Expect(Text((*set)->Bytes(1)) == "second");
  Expect((*set)->Describe(1) == tree.Root() + "/b-Two.ttf");
}

void TestTheDescriptorsAreTheSameFilesReadOnlyAndCloseOnExec(
    const ScratchTree &tree) {
  auto set = OpenTwoFiles(tree);
  Expect(set.has_value());
  if (!set.has_value()) {
    return;
  }
  const std::vector<UniqueFd> fds = (*set)->TakeDescriptors();
  Expect(fds.size() == 2);
  std::array<char, 16> text{};
  Expect(::pread(fds.at(1).Get(), text.data(), text.size(), 0) == 6);
  Expect(std::string(text.data(), 6) == "second");
  Expect(::write(fds.at(0).Get(), "x", 1) == -1);
  Expect((solibre::testing::DescriptorFlags(fds.at(0).Get()) & FD_CLOEXEC) !=
         0);
  // The mapping stays valid once the descriptors are gone to the workers.
  Expect(Text((*set)->Bytes(0)) == "first font");
}

void TestTheDescriptorsAreGivenOnce(const ScratchTree &tree) {
  Put(tree, "a-One.ttf", "x");
  auto set = FontFileSet::Open({{.bundle = "a", .file = "One.ttf"}}, In(tree));
  Expect(set.has_value());
  if (!set.has_value()) {
    return;
  }
  Expect((*set)->TakeDescriptors().size() == 1);
  Expect((*set)->TakeDescriptors().empty());
}

void TestAFileThatIsNotThereIsTheOneThatFailedWithItsErrno(
    const ScratchTree &tree) {
  Put(tree, "a-One.ttf", "x");
  const auto set = FontFileSet::Open(
      {{.bundle = "a", .file = "One.ttf"}, {.bundle = "b", .file = "Gone.ttf"}},
      In(tree));
  Expect(!set.has_value());
  if (set.has_value()) {
    return;
  }
  Expect(set.error().index == 1);
  Expect(set.error().path == tree.Root() + "/b-Gone.ttf");
  Expect(set.error().error == ENOENT);
}

void TestAnEmptyFileIsRefused(const ScratchTree &tree) {
  Put(tree, "a-One.ttf", "");
  const auto set =
      FontFileSet::Open({{.bundle = "a", .file = "One.ttf"}}, In(tree));
  Expect(!set.has_value());
  Expect(!set.has_value() && set.error().index == 0);
}

void TestNoFilesIsAnEmptySet(const ScratchTree &tree) {
  const auto set = FontFileSet::Open({}, In(tree));
  Expect(set.has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  solibre::testing::RunTreeCases(
      argc, argv,
      {TestEachFileIsOpenedAndMappedInTheOrderGiven,
       TestTheDescriptorsAreTheSameFilesReadOnlyAndCloseOnExec,
       TestTheDescriptorsAreGivenOnce,
       TestAFileThatIsNotThereIsTheOneThatFailedWithItsErrno,
       TestAnEmptyFileIsRefused, TestNoFilesIsAnEmptySet});
  return check_status();
}
