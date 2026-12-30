// Covers: text-editor R24, R25
//
// Saving a document to a real folder: a new file of mode 0600, a replaced
// file keeping its mode, a temporary file named for the target with six
// random characters that never outlives the save, a failure leaving the old
// file, and the check that a name is taken.
#include <fcntl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "solibre/app-framework/document_files.h"
#include "sys/system_document_files.h"
#include "sys/system_file_calls.h"

// The modes are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (the two tests name the same scratch-tree helpers)
namespace fs = std::filesystem;
using solibre::appframework::ChunkSink;
using solibre::appframework::FileId;
using solibre::appframework::detail::FileCalls;
using solibre::appframework::detail::SysDocumentFiles;
using solibre::testing::Expect;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;
// jscpd:ignore-end

using Result = std::expected<FileId, int>;

std::string Contents(const std::string &path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void Write(const std::string &path, const std::string &bytes) {
  std::ofstream(path, std::ios::binary) << bytes;
}

mode_t ModeOf(const std::string &path) {
  struct stat info {};
  Expect(::stat(path.c_str(), &info) == 0);
  return info.st_mode & 07777;
}

// Bytes given as these chunks, in order.
solibre::appframework::Chunks Chunks(std::vector<std::string> parts) {
  return [parts = std::move(parts)](const ChunkSink &sink) {
    for (const std::string &part : parts) {
      sink(part);
    }
  };
}

std::vector<std::string> NamesIn(const ScratchTree &tree) {
  std::vector<std::string> names;
  for (const auto &entry : fs::directory_iterator(tree.Root())) {
    names.push_back(entry.path().filename().string());
  }
  std::ranges::sort(names);
  return names;
}

void TestANewFileHoldsTheChunksInOrderWithMode0600(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/new.txt";
  SysDocumentFiles files;

  const Result result = files.Save(path, Chunks({"one\n", "two\n", ""}), false);

  Expect(result.has_value());
  Expect(Contents(path) == "one\ntwo\n");
  Expect(ModeOf(path) == 0600);
  struct stat info {};
  Expect(::stat(path.c_str(), &info) == 0);
  Expect(result && result->device == info.st_dev);
  Expect(result && result->inode == info.st_ino);
  Expect(NamesIn(tree) == std::vector<std::string>{"new.txt"});
}

void TestAnEmptyTextMakesAnEmptyFile(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/empty.txt";
  SysDocumentFiles files;

  const Result result = files.Save(path, Chunks({}), false);

  Expect(result.has_value());
  Expect(Contents(path).empty());
  Expect(fs::exists(path));
}

void TestANewFileNeverReplacesOneThatIsThere(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/there.txt";
  Write(path, "old");
  SysDocumentFiles files;

  const Result result = files.Save(path, Chunks({"new"}), false);

  Expect(!result && result.error() == EEXIST);
  Expect(Contents(path) == "old");
  Expect(NamesIn(tree) == std::vector<std::string>{"there.txt"});
}

void TestAReplacedFileKeepsItsModeAndTakesTheText(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/doc.txt";
  Write(path, "old");
  fs::permissions(path, fs::perms::owner_read | fs::perms::owner_write |
                            fs::perms::group_read);
  SysDocumentFiles files;

  const Result result = files.Save(path, Chunks({"new ", "text"}), true);

  Expect(result.has_value());
  Expect(Contents(path) == "new text");
  Expect(ModeOf(path) == 0640);
  Expect(NamesIn(tree) == std::vector<std::string>{"doc.txt"});
}

// Covers: text-editor R24: the permission bits are kept, the set-ID and
// sticky bits are not.
void TestAReplacedFileDoesNotKeepItsSetIdBits(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/doc.txt";
  Write(path, "old");
  fs::permissions(path, fs::perms::owner_all | fs::perms::group_read |
                            fs::perms::group_exec | fs::perms::others_read |
                            fs::perms::others_exec | fs::perms::set_uid |
                            fs::perms::set_gid | fs::perms::sticky_bit);
  SysDocumentFiles files;

  Expect(files.Save(path, Chunks({"new"}), true).has_value());

  Expect(ModeOf(path) == 0755);
}

void TestReplacingAFileThatWentAwayMakesAFileOfMode0600(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/gone.txt";
  SysDocumentFiles files;

  const Result result = files.Save(path, Chunks({"text"}), true);

  Expect(result.has_value());
  Expect(Contents(path) == "text");
  Expect(ModeOf(path) == 0600);
}

void TestReplacingASymlinkReplacesTheLinkNotItsTarget(const ScratchTree &tree) {
  Write(tree.Root() + "/target.txt", "target");
  tree.Link("link.txt", "target.txt");
  SysDocumentFiles files;

  const Result result =
      files.Save(tree.Root() + "/link.txt", Chunks({"x"}), true);

  Expect(result.has_value());
  Expect(Contents(tree.Root() + "/target.txt") == "target");
  Expect(fs::is_regular_file(fs::symlink_status(tree.Root() + "/link.txt")));
  Expect(Contents(tree.Root() + "/link.txt") == "x");
}

void TestAFailureLeavesTheOldFileAndNoTemporary(const ScratchTree &tree) {
  // A folder can't be replaced by a file: the rename fails after the write.
  tree.Dir("name");
  tree.File("name/inside");
  SysDocumentFiles files;

  const Result result = files.Save(tree.Root() + "/name", Chunks({"x"}), true);

  Expect(!result.has_value());
  Expect(fs::is_directory(tree.Root() + "/name"));
  Expect(fs::exists(tree.Root() + "/name/inside"));
  Expect(NamesIn(tree) == std::vector<std::string>{"name"});
}

void TestAMissingFolderGivesItsErrno(const ScratchTree &tree) {
  SysDocumentFiles files;

  const Result result =
      files.Save(tree.Root() + "/missing/a.txt", Chunks({"x"}), false);

  Expect(!result && result.error() == ENOENT);
}

void TestTheTemporaryIsDotNameDotSixCharactersWhileWriting(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/doc.txt";
  std::vector<std::string> during;
  SysDocumentFiles files;

  const Result result = files.Save(
      path,
      [&](const ChunkSink &sink) {
        during = NamesIn(tree);
        sink("x");
      },
      false);

  Expect(result.has_value());
  Expect(during.size() == 1);
  const std::string temporary = during.empty() ? std::string() : during[0];
  Expect(temporary.size() == std::string_view(".doc.txt.").size() + 6);
  Expect(temporary.starts_with(".doc.txt."));
}

void TestTwoSavesNameTheirTemporariesDifferently(const ScratchTree &tree) {
  std::vector<std::string> seen;
  SysDocumentFiles files;
  const auto note = [&](const ChunkSink &sink) {
    seen.push_back(NamesIn(tree).front());
    sink("x");
  };

  Expect(files.Save(tree.Root() + "/a.txt", note, false).has_value());
  fs::remove(tree.Root() + "/a.txt");
  Expect(files.Save(tree.Root() + "/a.txt", note, false).has_value());

  Expect(seen.size() == 2);
  Expect(seen.size() == 2 && seen[0] != seen[1]);
}

void TestExistsTellsAnythingNamedInTheFolder(const ScratchTree &tree) {
  Write(tree.Root() + "/file.txt", "x");
  tree.Dir("folder");
  tree.Link("dangling", "nowhere");
  SysDocumentFiles files;

  Expect(files.Exists(tree.Root(), "file.txt"));
  Expect(files.Exists(tree.Root(), "folder"));
  Expect(files.Exists(tree.Root(), "dangling"));
  Expect(!files.Exists(tree.Root(), "missing.txt"));
  Expect(!files.Exists(tree.Root() + "/missing", "file.txt"));
}

// What the first `write` does.
enum class WriteKind : std::uint8_t {
  kSystem,
  kInterrupted,
  kZero,
  kShortWithOldInterrupt,
  kFails,
};

// What the replaced system calls do, which a case sets and `Reset` clears. They
// are plain functions, so what they count is global.
struct Fake {
  // The `write` calls so far, and what the first does: kSystem passes the
  // call to the system.
  int writes = 0;
  WriteKind first_write = WriteKind::kSystem;
  // `fsync` fails on the call with this number (from 1), with `EIO`.
  int fsync_fails_at = 0;
  int fsyncs = 0;
  // The bytes `getrandom` gives, when not empty, and how many it says.
  std::string entropy;
  std::size_t entropy_given = 0;
  // `create` says EEXIST this many times, then makes the file; 0 makes it.
  int taken = 0;
  int creates = 0;
  // `create` gives descriptor 0 for the file it makes.
  bool at_zero = false;
};

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
Fake fake;

void Reset() { fake = Fake(); }

ssize_t FakeWrite(int file, const void *bytes, std::size_t size) {
  ++fake.writes;
  const WriteKind kind =
      fake.writes == 1 ? fake.first_write : WriteKind::kSystem;
  switch (kind) {
    case WriteKind::kInterrupted:
      errno = EINTR;
      return -1;
    case WriteKind::kZero:
      errno = 0;
      return 0;
    case WriteKind::kShortWithOldInterrupt: {
      // Half the bytes, which is a success, with a stale `EINTR` behind it.
      const ssize_t put = ::write(file, bytes, (size + 1) / 2);
      errno = EINTR;
      return put;
    }
    case WriteKind::kFails:
      errno = ENOSPC;
      return -1;
    case WriteKind::kSystem:
      break;
  }
  return ::write(file, bytes, size);
}

int FakeFsync(int file) {
  ++fake.fsyncs;
  if (fake.fsyncs == fake.fsync_fails_at) {
    errno = EIO;
    return -1;
  }
  return ::fsync(file);
}

ssize_t FakeRandom(void *bytes, std::size_t size, unsigned int /*flags*/) {
  if (fake.entropy.empty()) {
    return ::getrandom(bytes, size, 0);
  }
  const std::size_t given = std::min(fake.entropy_given, size);
  std::memcpy(bytes, fake.entropy.data(), given);
  return static_cast<ssize_t>(given);
}

int FakeCreate(int folder, const char *name, int flags, mode_t mode) {
  ++fake.creates;
  if (fake.creates <= fake.taken) {
    errno = EEXIST;
    return -1;
  }
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const int file = ::openat(folder, name, flags, mode);
  if (file < 0 || !fake.at_zero) {
    return file;
  }
  ::dup2(file, 0);
  ::close(file);
  return 0;
}

SysDocumentFiles FilesWith(FileCalls calls) {
  return SysDocumentFiles(std::numeric_limits<std::ptrdiff_t>::max(), calls);
}

// Saves "hello" to a.txt in the tree, through `calls`.
Result SaveHello(const ScratchTree &tree, const FileCalls &calls) {
  SysDocumentFiles files = FilesWith(calls);
  return files.Save(tree.Root() + "/a.txt", Chunks({"hello"}), false);
}

void TestAWriteThatIsInterruptedIsTriedAgain(const ScratchTree &tree) {
  Reset();
  fake.first_write = WriteKind::kInterrupted;
  FileCalls calls;
  calls.write = FakeWrite;

  const Result result = SaveHello(tree, calls);

  Expect(result.has_value());
  Expect(Contents(tree.Root() + "/a.txt") == "hello");
  Expect(fake.writes == 2);
}

// A `write` of 0 for a non-empty chunk would loop for ever if it were tried
// again: it is `EIO`, and the save leaves nothing behind.
void TestAWriteOfNothingIsAnIoError(const ScratchTree &tree) {
  Reset();
  fake.first_write = WriteKind::kZero;
  FileCalls calls;
  calls.write = FakeWrite;

  const Result result = SaveHello(tree, calls);

  Expect(!result && result.error() == EIO);
  Expect(!std::filesystem::exists(tree.Root() + "/a.txt"));
  Expect(fake.writes == 1);
}

void TestAShortWriteGoesOnFromWhereItEnded(const ScratchTree &tree) {
  Reset();
  fake.first_write = WriteKind::kShortWithOldInterrupt;
  FileCalls calls;
  calls.write = FakeWrite;

  const Result result = SaveHello(tree, calls);

  Expect(result.has_value());
  Expect(Contents(tree.Root() + "/a.txt") == "hello");
}

void TestAWriteThatFailsGivesItsErrnoAndLeavesNothing(const ScratchTree &tree) {
  Reset();
  fake.first_write = WriteKind::kFails;
  FileCalls calls;
  calls.write = FakeWrite;
  SysDocumentFiles files = FilesWith(calls);

  const Result result =
      files.Save(tree.Root() + "/a.txt", Chunks({"one", "two"}), false);

  Expect(!result && result.error() == ENOSPC);
  Expect(NamesIn(tree).empty());
  // The chunk after the failure is dropped.
  Expect(fake.writes == 1);
}

void TestAFlushThatFailsGivesItsErrnoAndLeavesNothing(const ScratchTree &tree) {
  Reset();
  fake.fsync_fails_at = 1;
  FileCalls calls;
  calls.fsync = FakeFsync;

  const Result result = SaveHello(tree, calls);

  Expect(!result && result.error() == EIO);
  Expect(NamesIn(tree).empty());
}

void TestAFolderFlushThatFailsDoesNotUndoTheSave(const ScratchTree &tree) {
  Reset();
  fake.fsync_fails_at = 2;
  FileCalls calls;
  calls.fsync = FakeFsync;

  const Result result = SaveHello(tree, calls);

  Expect(result.has_value());
  Expect(Contents(tree.Root() + "/a.txt") == "hello");
  Expect(fake.fsyncs == 2);
}

void TestTheTemporaryTakesItsCharactersFromTheEntropyBytes(
    const ScratchTree &tree) {
  Reset();
  fake.entropy = std::string("\x00\x01\x3D\x3E\xFF\xC8", 6);
  fake.entropy_given = 6;
  FileCalls calls;
  calls.getrandom = FakeRandom;
  SysDocumentFiles files = FilesWith(calls);
  std::vector<std::string> during;

  const Result result = files.Save(
      tree.Root() + "/doc.txt",
      [&](const ChunkSink &sink) {
        during = NamesIn(tree);
        sink("x");
      },
      false);

  Expect(result.has_value());
  // Each byte modulo the 62 characters: 0, 1, 61, 0, 7 and 14.
  Expect(during == std::vector<std::string>{".doc.txt.01z07E"});
}

void TestARandomSourceThatGivesTooFewBytesIsAnIoError(const ScratchTree &tree) {
  Reset();
  fake.entropy = "abc";
  fake.entropy_given = 3;
  FileCalls calls;
  calls.getrandom = FakeRandom;

  const Result result = SaveHello(tree, calls);

  Expect(!result && result.error() == EIO);
  Expect(NamesIn(tree).empty());
}

void TestATakenTemporaryNameIsDrawnAgainSixteenTimesAtMost(
    const ScratchTree &tree) {
  Reset();
  fake.taken = 1000;
  FileCalls calls;
  calls.create = FakeCreate;

  const Result result = SaveHello(tree, calls);

  Expect(!result && result.error() == EEXIST);
  Expect(fake.creates == 16);

  Reset();
  fake.taken = 15;
  Expect(SaveHello(tree, calls).has_value());
  Expect(fake.creates == 16);
}

// Runs `body` with descriptor 0 closed, as it was after.
template <typename Body>
void WithoutStdin(const Body &body) {
  const int saved = ::dup(0);
  ::close(0);
  body();
  ::dup2(saved, 0);
  ::close(saved);
}

void TestAFolderOpenedAtDescriptor0IsUsed(const ScratchTree &tree) {
  Write(tree.Root() + "/there.txt", "x");
  SysDocumentFiles files;
  Result result = std::unexpected(0);
  bool exists = false;

  WithoutStdin([&] {
    result = files.Save(tree.Root() + "/a.txt", Chunks({"hello"}), false);
  });
  WithoutStdin([&] { exists = files.Exists(tree.Root(), "there.txt"); });

  Expect(result.has_value());
  Expect(Contents(tree.Root() + "/a.txt") == "hello");
  Expect(exists);
}

void TestATemporaryFileAtDescriptor0IsUsed(const ScratchTree &tree) {
  Reset();
  fake.at_zero = true;
  FileCalls calls;
  calls.create = FakeCreate;
  const int saved = ::dup(0);

  const Result result = SaveHello(tree, calls);

  ::dup2(saved, 0);
  ::close(saved);
  Expect(result.has_value());
  Expect(Contents(tree.Root() + "/a.txt") == "hello");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(argc, argv,
               {TestANewFileHoldsTheChunksInOrderWithMode0600,
                TestAnEmptyTextMakesAnEmptyFile,
                TestANewFileNeverReplacesOneThatIsThere,
                TestAReplacedFileKeepsItsModeAndTakesTheText,
                TestAReplacedFileDoesNotKeepItsSetIdBits,
                TestReplacingAFileThatWentAwayMakesAFileOfMode0600,
                TestReplacingASymlinkReplacesTheLinkNotItsTarget,
                TestAFailureLeavesTheOldFileAndNoTemporary,
                TestAMissingFolderGivesItsErrno,
                TestTheTemporaryIsDotNameDotSixCharactersWhileWriting,
                TestTwoSavesNameTheirTemporariesDifferently,
                TestExistsTellsAnythingNamedInTheFolder,
                TestAWriteThatIsInterruptedIsTriedAgain,
                TestAWriteOfNothingIsAnIoError,
                TestAShortWriteGoesOnFromWhereItEnded,
                TestAWriteThatFailsGivesItsErrnoAndLeavesNothing,
                TestAFlushThatFailsGivesItsErrnoAndLeavesNothing,
                TestAFolderFlushThatFailsDoesNotUndoTheSave,
                TestTheTemporaryTakesItsCharactersFromTheEntropyBytes,
                TestARandomSourceThatGivesTooFewBytesIsAnIoError,
                TestATakenTemporaryNameIsDrawnAgainSixteenTimesAtMost,
                TestAFolderOpenedAtDescriptor0IsUsed,
                TestATemporaryFileAtDescriptor0IsUsed});
  return check_status();
}
