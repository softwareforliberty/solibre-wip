// Covers: display-core R2, R7
//
// The helper's folder open, file removal, error text and line output.
#include "sys/files.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <string>

#include "../../../support/check.h"
#include "../../scratch_tree.h"

namespace {

using solibre::display::ErrorText;
using solibre::display::OpenFolder;
using solibre::display::OpenProgram;
using solibre::display::PrintLine;
using solibre::display::RemoveFile;
using solibre::display::RunTreeCases;
using solibre::display::ScratchTree;

void TestOpenFolderGivesAFolder(const ScratchTree &tree) {
  tree.Dir("folder");
  const auto folder = OpenFolder(tree.Root() + "/folder");
  CHECK(folder.has_value());
  if (folder) {
    struct stat info {};
    CHECK(::fstat(folder->Get(), &info) == 0);
    CHECK(S_ISDIR(info.st_mode));
    CHECK((::fcntl(folder->Get(), F_GETFD) & FD_CLOEXEC) != 0);
  }
}

// A link is refused with ELOOP or ENOTDIR, whichever the kernel checks first.
void ExpectOpenFolderFails(const std::string &path, int error, int other = 0) {
  const auto folder = OpenFolder(path);
  CHECK(!folder.has_value());
  if (!folder) {
    const bool expected = folder.error() == error || folder.error() == other;
    CHECK(expected);
  }
}

void TestOpenFolderRefusesAFileALinkAndAMissingPath(const ScratchTree &tree) {
  tree.File("plain");
  tree.Dir("folder");
  tree.Link("link", "folder");
  ExpectOpenFolderFails(tree.Root() + "/plain", ENOTDIR);
  ExpectOpenFolderFails(tree.Root() + "/link", ELOOP, ENOTDIR);
  ExpectOpenFolderFails(tree.Root() + "/none", ENOENT);
}

void TestOpenProgramGivesAPathDescriptorThatCloses(const ScratchTree &tree) {
  tree.File("program");
  const auto program = OpenProgram(tree.Root() + "/program");
  CHECK(program.has_value());
  if (program) {
    // fcntl is variadic in its C declaration.
    // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    const int flags = ::fcntl(program->Get(), F_GETFL);
    CHECK((flags & O_PATH) != 0);
    CHECK((::fcntl(program->Get(), F_GETFD) & FD_CLOEXEC) != 0);
    // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  }
}

void TestOpenProgramGivesTheErrnoOfAPathThatIsNotThere(
    const ScratchTree &tree) {
  const auto program = OpenProgram(tree.Root() + "/none");
  CHECK(!program.has_value());
  if (!program) {
    CHECK(program.error() == ENOENT);
  }
}

void TestRemoveFileRemovesAFileAndAFileOnly(const ScratchTree &tree) {
  tree.File("plain");
  tree.Dir("folder");
  CHECK(RemoveFile(tree.Root() + "/plain").has_value());
  struct stat info {};
  CHECK(::stat((tree.Root() + "/plain").c_str(), &info) != 0);
  // A file that is not there is already as removed as it can be.
  CHECK(RemoveFile(tree.Root() + "/plain").has_value());
  CHECK(!RemoveFile(tree.Root() + "/folder").has_value());
}

void TestErrorTextSaysWhatTheErrnoMeans(
    [[maybe_unused]] const ScratchTree &tree) {
  CHECK(ErrorText(ENOENT) == "No such file or directory");
  CHECK(ErrorText(EACCES) == "Permission denied");
}

// The most the tests read back of what a call printed.
constexpr std::size_t kPrintedMax = 256;

// Points stderr at a file for the call, and reads what was written.
std::string PrintedBy(const ScratchTree &tree, const std::string &line) {
  const std::string path = tree.Root() + "/stderr";
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const int file = ::open(path.c_str(), O_CREAT | O_WRONLY | O_TRUNC, 0600);
  const int saved = ::dup(STDERR_FILENO);
  ::dup2(file, STDERR_FILENO);
  PrintLine(line);
  ::dup2(saved, STDERR_FILENO);
  ::close(saved);
  ::close(file);
  std::array<char, kPrintedMax> buffer{};
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const int reader = ::open(path.c_str(), O_RDONLY);
  const ssize_t count = ::read(reader, buffer.data(), buffer.size());
  ::close(reader);
  std::string printed(buffer.data(),
                      count > 0 ? static_cast<std::size_t>(count) : 0);
  return printed;
}

void TestPrintLineWritesTheLineAndANewline(const ScratchTree &tree) {
  CHECK(PrintedBy(tree, "seat-helper: hello") == "seat-helper: hello\n");
  CHECK(PrintedBy(tree, "") == "\n");
}

}  // namespace

int main(int argc, char **argv) {
  RunTreeCases(argc, argv,
               {TestOpenFolderGivesAFolder,
                TestOpenFolderRefusesAFileALinkAndAMissingPath,
                TestOpenProgramGivesAPathDescriptorThatCloses,
                TestOpenProgramGivesTheErrnoOfAPathThatIsNotThere,
                TestRemoveFileRemovesAFileAndAFileOnly,
                TestErrorTextSaysWhatTheErrnoMeans,
                TestPrintLineWritesTheLineAndANewline});
  return check_status();
}
