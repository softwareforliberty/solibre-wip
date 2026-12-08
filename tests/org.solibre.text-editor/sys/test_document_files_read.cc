// Covers: text-editor R22
//
// Reading a document from a real folder: a regular file's bytes and identity,
// a symlink, a FIFO, a directory and a device as not a file, a file too large
// to hold, and any other failure's errno.
#include <sys/stat.h>

#include <cerrno>
#include <expected>
#include <fstream>
#include <ios>
#include <string>

#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "../../support/cxx/scratch_tree.h"
#include "core/editor_ports.h"
#include "sys/document_files.h"

// The sizes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;
using solibre::texteditor::FileBytes;
using solibre::texteditor::ReadFailure;
using solibre::texteditor::SysDocumentFiles;

using Result = std::expected<FileBytes, ReadFailure>;

void Write(const std::string &path, const std::string &bytes) {
  std::ofstream(path, std::ios::binary) << bytes;
}

std::string Held(Result &result) {
  Expect(result.has_value());
  if (!result) {
    return {};
  }
  const auto bytes = result->Bytes();
  return {bytes.begin(), bytes.end()};
}

ReadFailure::Kind KindOf(const Result &result) {
  Expect(!result.has_value());
  return result ? ReadFailure::Kind::kError : result.error().kind;
}

void TestARegularFileGivesItsBytesAndIdentity(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/a.txt";
  const std::string bytes("one\r\ntwo\0three", 14);
  Write(path, bytes);
  SysDocumentFiles files;

  Result result = files.Read(path);

  Expect(Held(result) == bytes);
  struct stat info {};
  Expect(::stat(path.c_str(), &info) == 0);
  Expect(result && result->file.device == info.st_dev);
  Expect(result && result->file.inode == info.st_ino);
}

void TestAnEmptyFileGivesNoBytes(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/empty.txt";
  Write(path, "");
  SysDocumentFiles files;

  const Result result = files.Read(path);

  Expect(result.has_value());
  Expect(result && result->size == 0);
}

void TestAFileLargerThanOneReadIsGivenWhole(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/big.txt";
  const std::string bytes(3 * 1024 * 1024 + 7, 'q');
  Write(path, bytes);
  SysDocumentFiles files;

  Result result = files.Read(path);

  Expect(Held(result) == bytes);
}

void TestASymlinkIsNotAFile(const ScratchTree &tree) {
  Write(tree.Root() + "/real.txt", "hello");
  tree.Link("link.txt", "real.txt");
  SysDocumentFiles files;

  const Result result = files.Read(tree.Root() + "/link.txt");

  Expect(KindOf(result) == ReadFailure::Kind::kNotAFile);
}

void TestADanglingSymlinkIsNotAFile(const ScratchTree &tree) {
  tree.Link("dangling.txt", "nowhere");
  SysDocumentFiles files;

  const Result result = files.Read(tree.Root() + "/dangling.txt");

  Expect(KindOf(result) == ReadFailure::Kind::kNotAFile);
}

void TestAFifoIsNotAFileAndIsNotWaitedOn(const ScratchTree &tree) {
  tree.Fifo("pipe");
  SysDocumentFiles files;

  const Result result = files.Read(tree.Root() + "/pipe");

  Expect(KindOf(result) == ReadFailure::Kind::kNotAFile);
}

void TestAFolderIsNotAFile(const ScratchTree &tree) {
  tree.Dir("folder");
  SysDocumentFiles files;

  const Result result = files.Read(tree.Root() + "/folder");

  Expect(KindOf(result) == ReadFailure::Kind::kNotAFile);
}

void TestADeviceIsNotAFile(const ScratchTree &tree) {
  static_cast<void>(tree);
  SysDocumentFiles files;

  const Result result = files.Read("/dev/null");

  Expect(KindOf(result) == ReadFailure::Kind::kNotAFile);
}

void TestAFileLargerThanTheLimitIsNoMemory(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/big.txt";
  Write(path, std::string(100, 'x'));
  SysDocumentFiles files(99);

  const Result result = files.Read(path);

  Expect(KindOf(result) == ReadFailure::Kind::kNoMemory);
}

void TestAFileOfExactlyTheLimitIsGiven(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/exact.txt";
  Write(path, std::string(100, 'x'));
  SysDocumentFiles files(100);

  Result result = files.Read(path);

  Expect(Held(result) == std::string(100, 'x'));
}

void TestAMissingFileGivesItsErrno(const ScratchTree &tree) {
  SysDocumentFiles files;

  const Result result = files.Read(tree.Root() + "/missing.txt");

  Expect(KindOf(result) == ReadFailure::Kind::kError);
  Expect(!result && result.error().error == ENOENT);
}

void TestAPathThroughAFileGivesItsErrno(const ScratchTree &tree) {
  Write(tree.Root() + "/a.txt", "x");
  SysDocumentFiles files;

  const Result result = files.Read(tree.Root() + "/a.txt/below");

  Expect(KindOf(result) == ReadFailure::Kind::kError);
  Expect(!result && result.error().error == ENOTDIR);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestARegularFileGivesItsBytesAndIdentity, TestAnEmptyFileGivesNoBytes,
       TestAFileLargerThanOneReadIsGivenWhole, TestASymlinkIsNotAFile,
       TestADanglingSymlinkIsNotAFile, TestAFifoIsNotAFileAndIsNotWaitedOn,
       TestAFolderIsNotAFile, TestADeviceIsNotAFile,
       TestAFileLargerThanTheLimitIsNoMemory, TestAFileOfExactlyTheLimitIsGiven,
       TestAMissingFileGivesItsErrno, TestAPathThroughAFileGivesItsErrno});
  return check_status();
}
