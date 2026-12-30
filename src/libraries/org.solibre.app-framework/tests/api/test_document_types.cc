// Covers: text-editor R22, spreadsheet R52, app-framework R8
//
// The plain values of a document's files: a file is its device and inode, a
// failed read is an error unless said otherwise, and a document refuses a
// file as unreadable, too big or for memory.
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "solibre/app-framework/document_files.h"

// The numbers are arbitrary devices and inodes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::appframework::FileId;
using solibre::appframework::ReadFailure;
using solibre::appframework::Refusal;
using solibre::testing::Expect;

void TestAFileIdIsItsDeviceAndInode() {
  Expect(FileId{.device = 1, .inode = 2} == FileId{.device = 1, .inode = 2});
  Expect(!(FileId{.device = 1, .inode = 2} == FileId{.device = 1, .inode = 3}));
  Expect(!(FileId{.device = 1, .inode = 2} == FileId{.device = 2, .inode = 2}));
}

void TestAReadFailureIsAnErrorUnlessSaidOtherwise() {
  Expect(ReadFailure{}.kind == ReadFailure::Kind::kError);
  Expect(ReadFailure{}.error == 0);
  Expect(ReadFailure::Kind::kNotAFile != ReadFailure::Kind::kNoMemory);
}

void TestARefusalIsUnreadableTooBigOrNoMemory() {
  Expect(Refusal::kUnreadable != Refusal::kTooBig);
  Expect(Refusal::kTooBig != Refusal::kNoMemory);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAFileIdIsItsDeviceAndInode();
  TestAReadFailureIsAnErrorUnlessSaidOtherwise();
  TestARefusalIsUnreadableTooBigOrNoMemory();
  return check_status();
}
