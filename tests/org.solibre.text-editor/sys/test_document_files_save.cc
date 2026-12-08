// Covers: text-editor R24, R25
//
// Saving a document to a real folder: a new file of mode 0600, a replaced
// file keeping its mode, a temporary file named for the target with six
// random characters that never outlives the save, a failure leaving the old
// file, and the check that a name is taken.
#include <sys/stat.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "../../support/cxx/scratch_tree.h"
#include "core/editor_ports.h"
#include "sys/document_files.h"

// The modes are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace fs = std::filesystem;
using solibre::testing::Expect;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;
using solibre::texteditor::ChunkSink;
using solibre::texteditor::FileId;
using solibre::texteditor::SysDocumentFiles;
using solibre::texteditor::TextChunks;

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

// A text given as these chunks, in order.
TextChunks Chunks(std::vector<std::string> parts) {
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

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestANewFileHoldsTheChunksInOrderWithMode0600,
       TestAnEmptyTextMakesAnEmptyFile, TestANewFileNeverReplacesOneThatIsThere,
       TestAReplacedFileKeepsItsModeAndTakesTheText,
       TestReplacingAFileThatWentAwayMakesAFileOfMode0600,
       TestReplacingASymlinkReplacesTheLinkNotItsTarget,
       TestAFailureLeavesTheOldFileAndNoTemporary,
       TestAMissingFolderGivesItsErrno,
       TestTheTemporaryIsDotNameDotSixCharactersWhileWriting,
       TestTwoSavesNameTheirTemporariesDifferently,
       TestExistsTellsAnythingNamedInTheFolder});
  return check_status();
}
