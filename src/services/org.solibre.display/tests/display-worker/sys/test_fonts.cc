// Covers: scene-workers R28
//
// The font files as the worker holds them: mapped from the descriptors the
// core sent, by their index.
#include "text/descriptor_fonts.h"

#include <sys/mman.h>
#include <unistd.h>

#include <string>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "kit/unique_fd.h"

// The contents are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::DescriptorFonts;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;

// A memfd holding the text.
UniqueFd FileHolding(const std::string &text) {
  UniqueFd fd(::memfd_create("font", MFD_CLOEXEC));
  Expect(fd.Valid());
  Expect(::write(fd.Get(), text.data(), text.size()) ==
         static_cast<ssize_t>(text.size()));
  return fd;
}

void TestEachFileIsItsDescriptorsBytesByIndex() {
  std::vector<UniqueFd> files;
  files.push_back(FileHolding("first"));
  files.push_back(FileHolding("second file"));
  DescriptorFonts fonts(std::move(files));
  const auto first = fonts.Bytes(0);
  const auto second = fonts.Bytes(1);
  Expect(first.size() == 5);
  Expect(first.front() == 'f');
  Expect(second.size() == 11);
  Expect(second.back() == 'e');
}

void TestAFileThatCannotBeMappedOrIsPastTheEndIsEmpty() {
  std::vector<UniqueFd> files;
  files.emplace_back(-1);
  files.push_back(FileHolding(""));
  DescriptorFonts fonts(std::move(files));
  Expect(fonts.Bytes(0).empty());
  Expect(fonts.Bytes(1).empty());
  Expect(fonts.Bytes(2).empty());
}

void TestDescribeNamesTheFile() {
  const DescriptorFonts fonts({});
  Expect(fonts.Describe(2) == "font file 2 from the core");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestEachFileIsItsDescriptorsBytesByIndex();
  TestAFileThatCannotBeMappedOrIsPastTheEndIsEmpty();
  TestDescribeNamesTheFile();
  return check_status();
}
