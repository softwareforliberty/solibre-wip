// Covers: files-app R7, R9
//
// The Trash's records on a real scratch tree: one KDL v2 file for each entry,
// written once with mode 0600 and the date as RFC 3339 in UTC, read back as an
// origin only from a regular file of at most 4 KiB with one `trashed` node,
// and never through a link.
#include <solibre/file-operations/system.h>

#include <sys/stat.h>

#include <cerrno>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"

// The counts are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace fs = std::filesystem;
using solibre::fileoperations::SysTrashRecords;
using solibre::testing::Expect;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

std::string RecordsIn(const ScratchTree &tree) {
  tree.Dir("records");
  return tree.Root() + "/records";
}

std::string ReadAll(const std::string &path) {
  std::ifstream in(path);
  return {std::istreambuf_iterator<char>(in), {}};
}

void Put(const std::string &path, const std::string &text) {
  std::ofstream(path) << text;
}

void TestAWrittenRecordIsReadBackAsItsOrigin(const ScratchTree &tree) {
  SysTrashRecords records(RecordsIn(tree));

  Expect(records.Write("a.txt", "/users/user/work/a.txt", 0).has_value());

  Expect(records.Origin("a.txt") ==
         std::optional<std::string>("/users/user/work/a.txt"));
  Expect(records.Exists("a.txt"));
  Expect(fs::exists(tree.Root() + "/records/a.txt.kdl"));
}

void TestTheRecordIsKdlWithTheDateInRfc3339Utc(const ScratchTree &tree) {
  SysTrashRecords records(RecordsIn(tree));

  Expect(records.Write("a", "/users/user/a", 1'700'000'000).has_value());

  const std::string text = ReadAll(tree.Root() + "/records/a.kdl");
  Expect(text.contains("trashed"));
  Expect(text.contains("origin=\"/users/user/a\""));
  Expect(text.contains("date=\"2023-11-14T22:13:20Z\""));
}

void TestAnOriginWithQuotesAndSpacesSurvives(const ScratchTree &tree) {
  SysTrashRecords records(RecordsIn(tree));
  const std::string origin = R"(/users/user/a "quoted" \ name)";

  Expect(records.Write("n", origin, 0).has_value());

  Expect(records.Origin("n") == std::optional<std::string>(origin));
}

void TestARecordIsWrittenWithMode0600(const ScratchTree &tree) {
  SysTrashRecords records(RecordsIn(tree));
  const mode_t before = ::umask(0);

  Expect(records.Write("a", "/users/user/a", 0).has_value());

  struct stat info {};
  Expect(::stat((tree.Root() + "/records/a.kdl").c_str(), &info) == 0);
  Expect((info.st_mode & 0777) == 0600);
  ::umask(before);
}

void TestARecordIsNeverReplaced(const ScratchTree &tree) {
  SysTrashRecords records(RecordsIn(tree));
  Expect(records.Write("a", "/users/user/first", 0).has_value());

  const auto again = records.Write("a", "/users/user/second", 0);

  Expect(!again && again.error() == EEXIST);
  Expect(records.Origin("a") ==
         std::optional<std::string>("/users/user/first"));
}

void TestRemoveDeletesTheRecordAndSaysWhenItIsGone(const ScratchTree &tree) {
  SysTrashRecords records(RecordsIn(tree));
  Expect(records.Write("a", "/users/user/a", 0).has_value());

  Expect(records.Remove("a").has_value());

  Expect(!records.Exists("a") && !records.Origin("a").has_value());
  const auto again = records.Remove("a");
  Expect(!again && again.error() == ENOENT);
}

void TestAMissingRecordHasNoOrigin(const ScratchTree &tree) {
  SysTrashRecords records(RecordsIn(tree));

  Expect(!records.Origin("nothing").has_value());
  Expect(!records.Exists("nothing"));
}

void TestAFolderThatDoesNotExistHasNoRecordsAndFailsAWrite(
    const ScratchTree &tree) {
  SysTrashRecords records(tree.Root() + "/none");

  Expect(!records.Origin("a").has_value());
  const auto written = records.Write("a", "/users/user/a", 0);
  Expect(!written && written.error() == ENOENT);
}

void TestARecordThatIsNotValidKdlOrNotOneTrashedNodeHasNoOrigin(
    const ScratchTree &tree) {
  SysTrashRecords records(RecordsIn(tree));
  const std::string folder = tree.Root() + "/records/";
  Put(folder + "garbage.kdl", "trashed origin=\"/a");
  Put(folder + "other.kdl", "moved origin=\"/users/user/a\"\n");
  Put(folder + "two.kdl",
      "trashed origin=\"/users/user/a\"\ntrashed origin=\"/users/user/b\"\n");
  Put(folder + "number.kdl", "trashed origin=5\n");
  Put(folder + "none.kdl", "trashed date=\"x\"\n");
  Put(folder + "empty.kdl", "");

  Expect(!records.Origin("garbage").has_value());
  Expect(!records.Origin("other").has_value());
  Expect(!records.Origin("two").has_value());
  Expect(!records.Origin("number").has_value());
  Expect(!records.Origin("none").has_value());
  Expect(!records.Origin("empty").has_value());
}

void TestARecordOfMoreThan4KiBHasNoOrigin(const ScratchTree &tree) {
  SysTrashRecords records(RecordsIn(tree));
  const std::string folder = tree.Root() + "/records/";
  const std::string head = "trashed origin=\"/users/user/";
  Put(folder + "big.kdl", head + std::string(4096, 'a') + "\"\n");
  Put(folder + "edge.kdl",
      head + std::string(4096 - head.size() - 2, 'a') + "\"\n");

  Expect(!records.Origin("big").has_value());
  Expect(records.Origin("edge").has_value());
}

void TestALinkOrAFolderInPlaceOfARecordIsNotRead(const ScratchTree &tree) {
  SysTrashRecords records(RecordsIn(tree));
  Put(tree.Root() + "/elsewhere", "trashed origin=\"/users/user/a\"\n");
  tree.Link("records/linked.kdl", tree.Root() + "/elsewhere");
  tree.Dir("records/dir.kdl");

  Expect(!records.Origin("linked").has_value());
  Expect(!records.Origin("dir").has_value());
  Expect(records.Exists("linked"));
}

// Covers: files-app R9: a FIFO in a record's place has no origin and is not
// waited on.
void TestAFifoInPlaceOfARecordIsNotWaitedOn(const ScratchTree &tree) {
  SysTrashRecords records(RecordsIn(tree));
  Expect(::mkfifo((tree.Root() + "/records/fifo.kdl").c_str(), 0600) == 0);

  Expect(!records.Origin("fifo").has_value());
}

void TestAnEntryNameThatReachesOutOfTheFolderIsRefused(
    const ScratchTree &tree) {
  SysTrashRecords records(RecordsIn(tree));
  Put(tree.Root() + "/outside.kdl", "trashed origin=\"/users/user/a\"\n");

  Expect(!records.Origin("../outside").has_value());
  Expect(!records.Exists("../outside"));
  Expect(!records.Write("../x", "/users/user/a", 0).has_value());
  Expect(!records.Remove("../outside").has_value());
  Expect(fs::exists(tree.Root() + "/outside.kdl"));
  Expect(!fs::exists(tree.Root() + "/x.kdl"));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(argc, argv,
               {TestAWrittenRecordIsReadBackAsItsOrigin,
                TestTheRecordIsKdlWithTheDateInRfc3339Utc,
                TestAnOriginWithQuotesAndSpacesSurvives,
                TestARecordIsWrittenWithMode0600, TestARecordIsNeverReplaced,
                TestRemoveDeletesTheRecordAndSaysWhenItIsGone,
                TestAMissingRecordHasNoOrigin,
                TestAFolderThatDoesNotExistHasNoRecordsAndFailsAWrite,
                TestARecordThatIsNotValidKdlOrNotOneTrashedNodeHasNoOrigin,
                TestARecordOfMoreThan4KiBHasNoOrigin,
                TestALinkOrAFolderInPlaceOfARecordIsNotRead,
                TestAFifoInPlaceOfARecordIsNotWaitedOn,
                TestAnEntryNameThatReachesOutOfTheFolderIsRefused});
  return check_status();
}
