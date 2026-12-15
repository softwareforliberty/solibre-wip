// Covers: spreadsheet R26, R52, text-editor R22
// jscpd:ignore-start (a copy of Text Editor's code, until the shared-file-parts
// adoption run makes Text Editor use this one)
//
// Reading a document from a real folder: a regular file's bytes and identity,
// a symlink, a FIFO, a directory and a device as not a file, a file too large
// to hold, and any other failure's errno.
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <fstream>
#include <ios>
#include <limits>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "solibre/toolkit/document_files.h"
#include "solibre/toolkit/types.h"
#include "sys/system_document_files.h"
#include "sys/system_file_calls.h"

// The sizes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;
using solibre::toolkit::FileBytes;
using solibre::toolkit::ReadFailure;
using solibre::toolkit::detail::FileCalls;
using solibre::toolkit::detail::SysDocumentFiles;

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

// What the replaced system calls do: the numbers they count, and what they
// give in place of the system's. A case sets what it needs; `Reset` clears it.
struct Fake {
  int reads = 0;
  int reallocs = 0;
  // The size `fstat` says, when not negative.
  std::int64_t size = -1;
  // The first read is cut by this errno, when not 0.
  int interrupt = 0;
  // A read gives this errno, when not 0, instead of any byte.
  int failure = 0;
  // A read says it filled all the room, writing nothing; at the end it gives
  // 0 with this errno left in `errno`.
  bool pretend = false;
  int stale = 0;
  bool no_growth = false;
};

// The replaced calls are plain functions, so what they count is global.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
Fake fake;

void Reset() { fake = Fake(); }

ssize_t FakeRead(int descriptor, void *room, std::size_t size) {
  ++fake.reads;
  if (fake.failure != 0) {
    errno = fake.failure;
    return -1;
  }
  if (fake.interrupt != 0 && fake.reads == 1) {
    errno = fake.interrupt;
    return -1;
  }
  if (fake.pretend) {
    return static_cast<ssize_t>(size);
  }
  const ssize_t got = ::read(descriptor, room, size);
  if (got == 0 && fake.stale != 0) {
    errno = fake.stale;
  }
  return got;
}

int FakeFstat(int descriptor, struct stat *info) {
  const int result = ::fstat(descriptor, info);
  if (result == 0 && fake.size >= 0) {
    info->st_size = static_cast<off_t>(fake.size);
  }
  return result;
}

// The calls stand for `malloc` and `realloc`, whose blocks the code frees.
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
void *FakeRealloc(void *block, std::size_t size) {
  ++fake.reallocs;
  return fake.no_growth ? nullptr : std::realloc(block, size);
}

// A block that never holds what the room says, for a read that writes nothing.
void *FakeMalloc(std::size_t /*size*/) { return std::malloc(16); }
void *KeepingRealloc(void *block, std::size_t /*size*/) {
  ++fake.reallocs;
  return block;
}

// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)

SysDocumentFiles FilesWith(FileCalls calls) {
  return SysDocumentFiles(std::numeric_limits<std::ptrdiff_t>::max(), calls);
}

// Reads a.txt in the tree, through `calls`.
Result ReadA(const ScratchTree &tree, const FileCalls &calls) {
  SysDocumentFiles files = FilesWith(calls);
  return files.Read(tree.Root() + "/a.txt");
}

void TestAnInterruptedReadIsTriedAgain(const ScratchTree &tree) {
  Reset();
  Write(tree.Root() + "/a.txt", "hello");
  fake.interrupt = EINTR;
  FileCalls calls;
  calls.read = FakeRead;

  Result result = ReadA(tree, calls);

  Expect(Held(result) == "hello");
  Expect(fake.reads == 3);
}

void TestAReadThatEndsWithAnOldInterruptInErrnoEnds(const ScratchTree &tree) {
  Reset();
  Write(tree.Root() + "/a.txt", "hello");
  fake.stale = EINTR;
  FileCalls calls;
  calls.read = FakeRead;

  Result result = ReadA(tree, calls);

  Expect(Held(result) == "hello");
  Expect(fake.reads == 2);
}

void TestAReadThatFailsGivesItsErrno(const ScratchTree &tree) {
  Reset();
  Write(tree.Root() + "/a.txt", "hello");
  fake.failure = EIO;
  FileCalls calls;
  calls.read = FakeRead;

  const Result result = ReadA(tree, calls);

  Expect(KindOf(result) == ReadFailure::Kind::kError);
  Expect(!result && result.error().error == EIO);
}

void TestAFileOfTheSizeItSaysIsReadWithoutGrowing(const ScratchTree &tree) {
  Reset();
  Write(tree.Root() + "/a.txt", std::string(100, 'x'));
  FileCalls calls;
  calls.realloc = FakeRealloc;

  Result result = ReadA(tree, calls);

  Expect(Held(result) == std::string(100, 'x'));
  Expect(fake.reallocs == 0);
}

void TestAFileThatGrewAfterItsSizeWasTakenIsGivenWhole(
    const ScratchTree &tree) {
  Reset();
  Write(tree.Root() + "/a.txt", std::string(100, 'x'));
  fake.size = 3;
  FileCalls calls;
  calls.fstat = FakeFstat;
  calls.realloc = FakeRealloc;

  Result result = ReadA(tree, calls);

  Expect(Held(result) == std::string(100, 'x'));
  // From 4 bytes to 8, 16, 32, 64 and 128.
  Expect(fake.reallocs == 5);
}

void TestAGrowthThatFailsIsNoMemory(const ScratchTree &tree) {
  Reset();
  Write(tree.Root() + "/a.txt", std::string(100, 'x'));
  fake.size = 3;
  fake.no_growth = true;
  FileCalls calls;
  calls.fstat = FakeFstat;
  calls.realloc = FakeRealloc;

  const Result result = ReadA(tree, calls);

  Expect(KindOf(result) == ReadFailure::Kind::kNoMemory);
}

void TestAFileTooLongToDoubleIsNoMemory(const ScratchTree &tree) {
  Reset();
  Write(tree.Root() + "/a.txt", "x");
  constexpr auto kMost = std::numeric_limits<std::ptrdiff_t>::max();
  fake.pretend = true;
  FileCalls calls;
  calls.fstat = FakeFstat;
  calls.read = FakeRead;
  calls.malloc = FakeMalloc;
  calls.realloc = KeepingRealloc;

  // A capacity of half the most: it doubles once, then cannot.
  fake.size = kMost / 2 - 1;
  SysDocumentFiles half = FilesWith(calls);
  Expect(KindOf(half.Read(tree.Root() + "/a.txt")) ==
         ReadFailure::Kind::kNoMemory);
  Expect(fake.reallocs == 1);

  // One more than half: it cannot double at all.
  Reset();
  fake.pretend = true;
  fake.size = kMost / 2;
  SysDocumentFiles over = FilesWith(calls);
  Expect(KindOf(over.Read(tree.Root() + "/a.txt")) ==
         ReadFailure::Kind::kNoMemory);
  Expect(fake.reallocs == 0);
}

void TestAFileOpenedAtDescriptor0IsRead(const ScratchTree &tree) {
  Write(tree.Root() + "/a.txt", "hello");
  const int saved = ::dup(0);
  ::close(0);
  SysDocumentFiles files;

  Result result = files.Read(tree.Root() + "/a.txt");

  ::dup2(saved, 0);
  ::close(saved);
  Expect(Held(result) == "hello");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(argc, argv,
               {TestARegularFileGivesItsBytesAndIdentity,
                TestAnEmptyFileGivesNoBytes,
                TestAFileLargerThanOneReadIsGivenWhole,
                TestASymlinkIsNotAFile,
                TestADanglingSymlinkIsNotAFile,
                TestAFifoIsNotAFileAndIsNotWaitedOn,
                TestAFolderIsNotAFile,
                TestADeviceIsNotAFile,
                TestAFileLargerThanTheLimitIsNoMemory,
                TestAFileOfExactlyTheLimitIsGiven,
                TestAMissingFileGivesItsErrno,
                TestAPathThroughAFileGivesItsErrno,
                TestAnInterruptedReadIsTriedAgain,
                TestAReadThatEndsWithAnOldInterruptInErrnoEnds,
                TestAReadThatFailsGivesItsErrno,
                TestAFileOfTheSizeItSaysIsReadWithoutGrowing,
                TestAFileThatGrewAfterItsSizeWasTakenIsGivenWhole,
                TestAGrowthThatFailsIsNoMemory,
                TestAFileTooLongToDoubleIsNoMemory,
                TestAFileOpenedAtDescriptor0IsRead});
  return check_status();
}
// jscpd:ignore-end
