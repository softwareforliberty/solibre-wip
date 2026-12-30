// Covers: display-core R20, R31, scene-workers R16
//
// The core's small files: reading a settings file with a size limit, and
// replacing the frame times by writing `<name>.new` and renaming it. Over
// scratch trees.
#include "sys/files.h"

#include <fcntl.h>
#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <sys/resource.h>
#include <sys/stat.h>

#include <cerrno>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/failed_with.h"
#include "../../../../../../tests/support/cxx/open_path.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "kit/unique_fd.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::EmptyFolder;
using solibre::display::OpenFolder;
using solibre::display::ReadSmallFile;
using solibre::display::ReplaceFile;
using solibre::kit::UniqueFd;
using solibre::testing::DescriptorFlags;
using solibre::testing::FailedWith;
using solibre::testing::OpenPath;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

void Put(const ScratchTree &tree, const std::string &relative,
         const std::string &text) {
  std::ofstream(tree.Root() + "/" + relative) << text;
}

std::string Get(const ScratchTree &tree, const std::string &relative) {
  const std::ifstream file(tree.Root() + "/" + relative);
  std::ostringstream text;
  text << file.rdbuf();
  return text.str();
}

bool Exists(const ScratchTree &tree, const std::string &relative) {
  return std::filesystem::exists(tree.Root() + "/" + relative);
}

UniqueFd OpenRoot(const ScratchTree &tree) {
  return UniqueFd(OpenPath(tree.Root().c_str(), O_RDONLY | O_DIRECTORY));
}

void TestReadGivesTheFilesText(const ScratchTree &tree) {
  Put(tree, "settings", "display scale=2\n");
  const auto text = ReadSmallFile(tree.Root() + "/settings", 1024);
  CHECK(text.has_value());
  CHECK(text.has_value() && text->has_value());
  CHECK(text.has_value() && text->value_or("") == "display scale=2\n");
}

void TestReadGivesNothingForAMissingFile(const ScratchTree &tree) {
  const auto text = ReadSmallFile(tree.Root() + "/absent", 1024);
  CHECK(text.has_value());
  CHECK(text.has_value());
  CHECK(!text->has_value());
}

void TestReadGivesAnEmptyFileAsEmptyText(const ScratchTree &tree) {
  Put(tree, "empty", "");
  const auto text = ReadSmallFile(tree.Root() + "/empty", 1024);
  CHECK(text.has_value() && text->has_value());
  CHECK(text.has_value() && text->value_or("x").empty());
}

void TestReadTakesAFileExactlyAsLongAsTheLimit(const ScratchTree &tree) {
  Put(tree, "exact", std::string(100, 'a'));
  const auto text = ReadSmallFile(tree.Root() + "/exact", 100);
  CHECK(text.has_value() && text->has_value());
  CHECK(text->value_or("").size() == 100);
}

void TestReadRefusesAFileOneByteOverTheLimit(const ScratchTree &tree) {
  Put(tree, "long", std::string(101, 'a'));
  const auto text = ReadSmallFile(tree.Root() + "/long", 100);
  CHECK(FailedWith(text, EFBIG));
}

void TestReadStopsAtTheLimitOfAFileLongerThanOneRead(const ScratchTree &tree) {
  Put(tree, "huge", std::string(100000, 'a'));
  const auto text = ReadSmallFile(tree.Root() + "/huge", 5000);
  CHECK(FailedWith(text, EFBIG));
}

void TestReadGivesTheErrnoForAFolder(const ScratchTree &tree) {
  tree.Dir("folder");
  const auto text = ReadSmallFile(tree.Root() + "/folder", 1024);
  CHECK(FailedWith(text, EISDIR));
}

void TestReadGivesTheErrnoForAPathThroughAFile(const ScratchTree &tree) {
  Put(tree, "file", "x");
  const auto text = ReadSmallFile(tree.Root() + "/file/inner", 1024);
  CHECK(FailedWith(text, ENOTDIR));
}

void TestReplaceWritesTheFile(const ScratchTree &tree) {
  const UniqueFd directory = OpenRoot(tree);
  CHECK(ReplaceFile(directory.Get(), "frame-times", "partial 1\n").has_value());
  CHECK(Get(tree, "frame-times") == "partial 1\n");
}

void TestReplaceLeavesNoTemporaryFile(const ScratchTree &tree) {
  const UniqueFd directory = OpenRoot(tree);
  CHECK(ReplaceFile(directory.Get(), "frame-times", "a").has_value());
  CHECK(!Exists(tree, "frame-times.new"));
}

void TestReplaceReplacesWhatWasThere(const ScratchTree &tree) {
  Put(tree, "frame-times", "old and longer text\n");
  const UniqueFd directory = OpenRoot(tree);
  CHECK(ReplaceFile(directory.Get(), "frame-times", "new\n").has_value());
  CHECK(Get(tree, "frame-times") == "new\n");
}

void TestReplaceOverwritesAStaleTemporaryFile(const ScratchTree &tree) {
  Put(tree, "frame-times.new", "stale text that is longer than the new text");
  const UniqueFd directory = OpenRoot(tree);
  CHECK(ReplaceFile(directory.Get(), "frame-times", "fresh").has_value());
  CHECK(Get(tree, "frame-times") == "fresh");
  CHECK(!Exists(tree, "frame-times.new"));
}

void TestReplaceWritesTextLongerThanOnePipeBuffer(const ScratchTree &tree) {
  const std::string text(200000, 'z');
  const UniqueFd directory = OpenRoot(tree);
  CHECK(ReplaceFile(directory.Get(), "big", text).has_value());
  CHECK(Get(tree, "big") == text);
}

void TestReplaceGivesTheErrnoForADescriptorThatIsNoFolder(
    const ScratchTree &tree) {
  Put(tree, "plain", "x");
  const UniqueFd plain(OpenPath((tree.Root() + "/plain").c_str(), O_RDONLY));
  const auto result = ReplaceFile(plain.Get(), "frame-times", "a");
  CHECK(FailedWith(result, ENOTDIR));
}

void TestReplaceGivesTheErrnoForANameThatIsAFolder(const ScratchTree &tree) {
  tree.Dir("frame-times");
  const UniqueFd directory = OpenRoot(tree);
  const auto result = ReplaceFile(directory.Get(), "frame-times", "a");
  CHECK(!result.has_value());
  CHECK(!Exists(tree, "frame-times.new"));
}

void TestReplaceRefusesANameWithASlash(const ScratchTree &tree) {
  tree.Dir("inner");
  const UniqueFd directory = OpenRoot(tree);
  const auto result = ReplaceFile(directory.Get(), "inner/times", "a");
  CHECK(FailedWith(result, EINVAL));
  CHECK(!Exists(tree, "inner/times.new"));
}

// The retry on an interrupted call runs for a call that failed with EINTR, not
// for an errno an earlier failure left behind.
void TestAStaleInterruptedErrnoIsNoReasonToTryAgain(const ScratchTree &tree) {
  Put(tree, "settings", "display scale=2\n");
  errno = EINTR;
  const auto text = ReadSmallFile(tree.Root() + "/settings", 1024);
  CHECK(text.has_value() && text->value_or("") == "display scale=2\n");
  const UniqueFd directory = OpenRoot(tree);
  errno = EINTR;
  CHECK(ReplaceFile(directory.Get(), "frame-times", "a").has_value());
  CHECK(Get(tree, "frame-times") == "a");
}

// The file takes the mode of the Runtime folder table, whatever the umask
// leaves, and a link at the temporary name is refused, not followed.
void TestReplaceMakesTheFileWithModeZeroSixFourFour(const ScratchTree &tree) {
  const mode_t before = ::umask(0);
  const UniqueFd directory = OpenRoot(tree);
  CHECK(ReplaceFile(directory.Get(), "frame-times", "a").has_value());
  ::umask(before);
  struct stat info {};
  CHECK(::lstat((tree.Root() + "/frame-times").c_str(), &info) == 0);
  CHECK((info.st_mode & 07777U) == 0644);
}

void TestReplaceRefusesALinkAtTheTemporaryNameAndKeepsItsTarget(
    const ScratchTree &tree) {
  Put(tree, "target", "kept");
  tree.Link("frame-times.new", "target");
  const UniqueFd directory = OpenRoot(tree);
  const auto result = ReplaceFile(directory.Get(), "frame-times", "new");
  CHECK(FailedWith(result, ELOOP));
  CHECK(Get(tree, "target") == "kept");
  CHECK(!Exists(tree, "frame-times"));
}

// A write that fails, here past the process's file size limit, gives its
// errno and leaves no temporary file.
void TestAWriteThatFailsGivesItsErrnoAndLeavesNoFile(const ScratchTree &tree) {
  const auto ignored = signal(SIGXFSZ, SIG_IGN);
  rlimit before{};
  CHECK(::getrlimit(RLIMIT_FSIZE, &before) == 0);
  const rlimit small{.rlim_cur = 10, .rlim_max = before.rlim_max};
  CHECK(::setrlimit(RLIMIT_FSIZE, &small) == 0);
  const UniqueFd directory = OpenRoot(tree);
  const auto result =
      ReplaceFile(directory.Get(), "frame-times", std::string(100, 'x'));
  CHECK(::setrlimit(RLIMIT_FSIZE, &before) == 0);
  signal(SIGXFSZ, ignored);
  CHECK(FailedWith(result, EFBIG));
  CHECK(!Exists(tree, "frame-times.new"));
  CHECK(!Exists(tree, "frame-times"));
}

void TestOpenFolderGivesAFolderThatReplaceFileAccepts(const ScratchTree &tree) {
  const auto folder = OpenFolder(tree.Root());
  CHECK(folder.has_value());
  CHECK(ReplaceFile(folder->Get(), "frame-times", "a").has_value());
  CHECK(Get(tree, "frame-times") == "a");
}

void TestOpenFolderGivesTheErrnoForAFileAndForAMissingPath(
    const ScratchTree &tree) {
  Put(tree, "file", "x");
  CHECK(FailedWith(OpenFolder(tree.Root() + "/file"), ENOTDIR));
  CHECK(FailedWith(OpenFolder(tree.Root() + "/absent"), ENOENT));
}

void TestOpenFolderGivesTheDescriptorCloseOnExec(const ScratchTree &tree) {
  const auto folder = OpenFolder(tree.Root());
  CHECK(folder.has_value());
  CHECK((DescriptorFlags(folder->Get()) & FD_CLOEXEC) != 0);
}

std::size_t EntriesIn(const ScratchTree &tree, const std::string &relative) {
  std::size_t count = 0;
  for (const auto &entry :
       std::filesystem::directory_iterator(tree.Root() + "/" + relative)) {
    static_cast<void>(entry);
    ++count;
  }
  return count;
}

void TestEmptyRemovesEveryEntryAndKeepsTheFolder(const ScratchTree &tree) {
  tree.File("workers/101");
  tree.File("workers/102");
  tree.Fifo("workers/103");
  tree.Link("workers/104", "/nowhere");
  tree.Dir("workers/105");
  const auto folder = OpenFolder(tree.Root() + "/workers");
  CHECK(folder.has_value());
  CHECK(EmptyFolder(folder->Get()).has_value());
  CHECK(EntriesIn(tree, "workers") == 0);
  // It is still the same folder, and can be emptied again.
  CHECK(EmptyFolder(folder->Get()).has_value());
}

void TestEmptyFollowsNoLinkOutOfTheFolder(const ScratchTree &tree) {
  tree.File("other/keep");
  tree.Link("workers/link", tree.Root() + "/other");
  const auto folder = OpenFolder(tree.Root() + "/workers");
  CHECK(folder.has_value());
  CHECK(EmptyFolder(folder->Get()).has_value());
  CHECK(EntriesIn(tree, "other") == 1);
}

void TestEmptyGivesTheErrnoOfAFolderItCannotEmpty(const ScratchTree &tree) {
  tree.File("workers/sub/inner");
  const auto folder = OpenFolder(tree.Root() + "/workers");
  CHECK(folder.has_value());
  CHECK(FailedWith(EmptyFolder(folder->Get()), ENOTEMPTY));
}

void TestEmptyGivesTheErrnoOfADescriptorThatIsNoFolder(
    const ScratchTree &tree) {
  tree.File("file");
  const UniqueFd file(OpenPath((tree.Root() + "/file").c_str(), O_RDONLY));
  CHECK(FailedWith(EmptyFolder(file.Get()), ENOTDIR));
  CHECK(FailedWith(EmptyFolder(-1), EBADF));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(argc, argv,
               {TestReadGivesTheFilesText,
                TestReadGivesNothingForAMissingFile,
                TestReadGivesAnEmptyFileAsEmptyText,
                TestReadTakesAFileExactlyAsLongAsTheLimit,
                TestReadRefusesAFileOneByteOverTheLimit,
                TestReadStopsAtTheLimitOfAFileLongerThanOneRead,
                TestReadGivesTheErrnoForAFolder,
                TestReadGivesTheErrnoForAPathThroughAFile,
                TestAStaleInterruptedErrnoIsNoReasonToTryAgain,
                TestReplaceMakesTheFileWithModeZeroSixFourFour,
                TestReplaceRefusesALinkAtTheTemporaryNameAndKeepsItsTarget,
                TestAWriteThatFailsGivesItsErrnoAndLeavesNoFile,
                TestReplaceWritesTheFile,
                TestReplaceLeavesNoTemporaryFile,
                TestReplaceReplacesWhatWasThere,
                TestReplaceOverwritesAStaleTemporaryFile,
                TestReplaceWritesTextLongerThanOnePipeBuffer,
                TestReplaceGivesTheErrnoForADescriptorThatIsNoFolder,
                TestReplaceGivesTheErrnoForANameThatIsAFolder,
                TestReplaceRefusesANameWithASlash,
                TestOpenFolderGivesAFolderThatReplaceFileAccepts,
                TestOpenFolderGivesTheErrnoForAFileAndForAMissingPath,
                TestOpenFolderGivesTheDescriptorCloseOnExec,
                TestEmptyRemovesEveryEntryAndKeepsTheFolder,
                TestEmptyFollowsNoLinkOutOfTheFolder,
                TestEmptyGivesTheErrnoOfAFolderItCannotEmpty,
                TestEmptyGivesTheErrnoOfADescriptorThatIsNoFolder});
  return check_status();
}
