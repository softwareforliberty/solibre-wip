// Covers: file-tracking R2 to R7, R12, R32, Q1, Q3
//
// The watcher on the real kernel, on real files in a scratch folder: a watch
// against the identity the caller read, the refusals, the descriptor and the
// reports each event of R2 makes, a safe save's swap and the paths.
#include <solibre/file-operations/watcher.h>

#include <fcntl.h>
#include <sys/poll.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <solibre/file-operations/ports.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "kit/unique_fd.h"

namespace {

using solibre::fileoperations::Identity;
using solibre::fileoperations::SysFileWatcher;
using solibre::fileoperations::WatchKey;
using solibre::fileoperations::WatchReport;
using solibre::fileoperations::WatchStart;
using solibre::testing::Expect;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

constexpr std::uint64_t kKey = 7;

// The identity of the file at `path`, as a caller reads it.
Identity IdentityOf(const std::string &path) {
  struct stat info {};
  Expect(::stat(path.c_str(), &info) == 0);
  return {.device = info.st_dev, .inode = info.st_ino};
}

// A watcher, with the test failed when it can't be made.
std::unique_ptr<SysFileWatcher> Opened() {
  auto opened = SysFileWatcher::Open();
  Expect(opened.has_value());
  return opened ? std::move(*opened) : nullptr;
}

void TestAWatchOfTheIdentityReadIsTheSameFile(const ScratchTree &tree) {
  tree.File("a.txt");
  const std::string path = tree.Root() + "/a.txt";
  auto watcher = Opened();

  const auto started = watcher->Watch(path, IdentityOf(path), kKey);

  Expect(started.has_value());
  Expect(started && *started == WatchStart::kSame);
}

void TestAWatchOfAnotherFileThanTheIdentityReadIsChangedWithNoReport(
    const ScratchTree &tree) {
  tree.File("a.txt");
  tree.File("new.txt");
  const std::string path = tree.Root() + "/a.txt";
  const Identity read = IdentityOf(path);
  // Another file takes the path after the caller read it.
  std::filesystem::rename(tree.Root() + "/new.txt", path);
  auto watcher = Opened();

  const auto started = watcher->Watch(path, read, kKey);

  Expect(started.has_value());
  Expect(started && *started == WatchStart::kChanged);
  Expect(watcher->TakeReports().empty());
}

void TestAFileThatIsNotRegularOrIsMissingIsRefusedWithTheSystemsError(
    const ScratchTree &tree) {
  tree.Fifo("pipe");
  const std::string pipe = tree.Root() + "/pipe";
  auto watcher = Opened();

  const auto fifo = watcher->Watch(pipe, IdentityOf(pipe), kKey);
  const auto missing = watcher->Watch(tree.Root() + "/none.txt", {}, kKey + 1);

  Expect(!fifo.has_value());
  Expect(!fifo && fifo.error() == EINVAL);
  Expect(!missing.has_value());
  Expect(!missing && missing.error() == ENOENT);
}

void TestTheDescriptorIsNonBlockingAndNotReadableWithNoReportWaiting(
    const ScratchTree & /*tree*/) {
  auto watcher = Opened();
  const int descriptor = watcher->Descriptor();
  pollfd waiting{.fd = descriptor, .events = POLLIN, .revents = 0};

  Expect(descriptor >= 0);
  // fcntl is variadic in its C declaration.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  Expect((::fcntl(descriptor, F_GETFL) & O_NONBLOCK) != 0);
  Expect((::fcntl(descriptor, F_GETFD) & FD_CLOEXEC) != 0);
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  Expect(::poll(&waiting, 1, 0) == 0);
  Expect(watcher->TakeReports().empty());
}

// A watcher with a watch of `path` under `kKey`.
std::unique_ptr<SysFileWatcher> Watching(const std::string &path) {
  auto watcher = Opened();
  const auto started = watcher->Watch(path, IdentityOf(path), kKey);
  Expect(started && *started == WatchStart::kSame);
  return watcher;
}

// The test fails unless `reports` is exactly one report, of `kind`, for kKey.
void ExpectOneReport(const std::vector<WatchReport> &reports,
                     WatchReport::Kind kind) {
  Expect(reports.size() == 1);
  if (reports.size() == 1) {
    Expect(reports[0].kind == kind);
    Expect(reports[0].key == kKey);
  }
}

// A file `a.txt` with a second name, `other.txt`, and a watcher of the first.
// Gives the watcher and sets `path` to the first name.
std::unique_ptr<SysFileWatcher> WatchingAFileWithTwoNames(
    const ScratchTree &tree, std::string &path) {
  tree.File("a.txt");
  path = tree.Root() + "/a.txt";
  auto watcher = Watching(path);
  std::filesystem::create_hard_link(path, tree.Root() + "/other.txt");
  return watcher;
}

void TestARenameIsMovedWithTheNewPath(const ScratchTree &tree) {
  tree.File("a.txt");
  const std::string from = tree.Root() + "/a.txt";
  const std::string to = tree.Root() + "/b.txt";
  auto watcher = Watching(from);
  std::filesystem::rename(from, to);

  const auto reports = watcher->TakeReports();

  ExpectOneReport(reports, WatchReport::Kind::kMoved);
  Expect(reports.size() == 1 && reports[0].path == to);
}

void TestARemovalIsDeletedOnce(const ScratchTree &tree) {
  tree.File("a.txt");
  const std::string path = tree.Root() + "/a.txt";
  auto watcher = Watching(path);
  std::filesystem::remove(path);

  ExpectOneReport(watcher->TakeReports(), WatchReport::Kind::kDeleted);
  Expect(watcher->TakeReports().empty());
}

// Writes `text` after the file's bytes and closes it, as another process does.
void Append(const std::string &path, const std::string &text) {
  std::ofstream(path, std::ios::app) << text;
}

void TestAWriteIsChangedOnceItsWriterCloses(const ScratchTree &tree) {
  tree.File("a.txt");
  const std::string path = tree.Root() + "/a.txt";
  auto watcher = Watching(path);
  Append(path, "more");

  ExpectOneReport(watcher->TakeReports(), WatchReport::Kind::kChanged);
  Expect(watcher->TakeReports().empty());
}

void TestAFileRenamedOverItIsChangedAndTheNewFileIsWatched(
    const ScratchTree &tree) {
  tree.File("a.txt");
  tree.File("new.txt");
  const std::string path = tree.Root() + "/a.txt";
  auto watcher = Watching(path);
  std::filesystem::rename(tree.Root() + "/new.txt", path);

  ExpectOneReport(watcher->TakeReports(), WatchReport::Kind::kChanged);
  // The new file is the one watched now: its own write is reported.
  Append(path, "more");
  ExpectOneReport(watcher->TakeReports(), WatchReport::Kind::kChanged);
}

// These pass at once: the facts and the table already give nothing for each,
// and Deleted for what takes the path and isn't a regular file.
void TestNothingIsReportedForAChmodOrAnOpenThatWritesNothing(
    const ScratchTree &tree) {
  tree.File("a.txt");
  const std::string path = tree.Root() + "/a.txt";
  auto watcher = Watching(path);

  std::filesystem::permissions(path, std::filesystem::perms::owner_read,
                               std::filesystem::perm_options::replace);
  std::ofstream(path, std::ios::app).close();

  Expect(watcher->TakeReports().empty());
}

void TestAFifoRenamedOverTheFileIsDeleted(const ScratchTree &tree) {
  tree.File("a.txt");
  tree.Fifo("pipe");
  const std::string path = tree.Root() + "/a.txt";
  auto watcher = Watching(path);
  std::filesystem::rename(tree.Root() + "/pipe", path);

  ExpectOneReport(watcher->TakeReports(), WatchReport::Kind::kDeleted);
}

// The caller's own safe save: a new file written beside the file and renamed
// over it.
void SafeSave(const ScratchTree &tree, const std::string &name) {
  tree.File("save-temp");
  std::filesystem::rename(tree.Root() + "/save-temp", tree.Root() + "/" + name);
}

void TestFollowingAfterASafeSaveReportsNothingAndWatchesTheNewFile(
    const ScratchTree &tree) {
  using solibre::fileoperations::WatchReport;
  tree.File("a.txt");
  const std::string path = tree.Root() + "/a.txt";
  auto watcher = Watching(path);
  SafeSave(tree, "a.txt");

  const auto followed = watcher->Follow(kKey, path);
  const auto swapped = watcher->TakeReports();
  Append(path, "more");
  const auto later = watcher->TakeReports();

  Expect(followed.has_value());
  Expect(swapped.empty());
  Expect(later.size() == 1);
  Expect(later.size() == 1 && later[0].kind == WatchReport::Kind::kChanged);
}

void TestASecondWatchsReportIsStillReadableAfterFollow(
    const ScratchTree &tree) {
  using solibre::fileoperations::WatchReport;
  tree.File("a.txt");
  tree.File("b.txt");
  const std::string first = tree.Root() + "/a.txt";
  const std::string second = tree.Root() + "/b.txt";
  auto watcher = Watching(first);
  Expect(watcher->Watch(second, IdentityOf(second), kKey + 1).has_value());
  Append(second, "more");
  SafeSave(tree, "a.txt");

  const auto followed = watcher->Follow(kKey, first);
  const auto reports = watcher->TakeReports();

  Expect(followed.has_value());
  Expect(reports.size() == 1);
  Expect(reports.size() == 1 && reports[0].key == kKey + 1);
  Expect(reports.size() == 1 && reports[0].kind == WatchReport::Kind::kChanged);
}

void TestAnEndedWatchReportsNothingMore(const ScratchTree &tree) {
  tree.File("a.txt");
  const std::string path = tree.Root() + "/a.txt";
  auto watcher = Watching(path);
  Append(path, "before");

  watcher->End(kKey);
  Append(path, "after");

  Expect(watcher->TakeReports().empty());
}

// Passes at once: a move to another file system is a copy and a removal, the
// removal being what the watch sees.
void TestAMoveToAnotherFileSystemIsDeleted(const ScratchTree &tree) {
  using solibre::fileoperations::WatchReport;
  tree.File("a.txt");
  const std::string path = tree.Root() + "/a.txt";
  const std::string copy =
      "/dev/shm/watcher-" + std::to_string(::getpid()) + ".txt";
  auto watcher = Watching(path);

  std::filesystem::copy_file(path, copy);
  std::filesystem::remove(path);
  const auto reports = watcher->TakeReports();
  std::filesystem::remove(copy);

  Expect(reports.size() == 1);
  Expect(reports.size() == 1 && reports[0].kind == WatchReport::Kind::kDeleted);
}

void TestTwoKeysWatchingTheSameFileBothReport(const ScratchTree &tree) {
  tree.File("a.txt");
  const std::string path = tree.Root() + "/a.txt";
  auto watcher = Watching(path);
  Expect(watcher->Watch(path, IdentityOf(path), kKey + 1).has_value());
  Append(path, "more");

  const auto reports = watcher->TakeReports();
  watcher->End(kKey);
  Append(path, "again");
  const auto after_end = watcher->TakeReports();

  Expect(reports.size() == 2);
  // Ending one leaves the other's watch of the same file.
  Expect(after_end.size() == 1);
  Expect(after_end.size() == 1 && after_end[0].key == kKey + 1);
}

void TestThePathIsWhereTheFileIsAfterARenameOfItOrOfAFolderAboveIt(
    const ScratchTree &tree) {
  tree.File("above/a.txt");
  const std::string root = tree.Root();
  auto watcher = Watching(root + "/above/a.txt");
  Expect(watcher->Path(kKey) == root + "/above/a.txt");

  // A folder above it renamed gives no event, and the path follows it.
  std::filesystem::rename(root + "/above", root + "/renamed");
  Expect(watcher->Path(kKey) == root + "/renamed/a.txt");
  Expect(watcher->TakeReports().empty());

  std::filesystem::rename(root + "/renamed/a.txt", root + "/b.txt");
  Expect(watcher->Path(kKey) == root + "/b.txt");
  Expect(!watcher->Path(kKey + 1).has_value());
}

void TestWhileOnlyAnotherNameIsLeftThePathIsTheLastOneGiven(
    const ScratchTree &tree) {
  std::string path;
  auto watcher = WatchingAFileWithTwoNames(tree, path);

  // The system's link now reads `a.txt (deleted)`: no name it gives is used.
  std::filesystem::remove(path);

  Expect(watcher->Path(kKey) == path);
  Expect(watcher->TakeReports().empty());
}

void TestAFilePlantedAtTheNameTheSystemMarksDeletedIsNeverTheAnswer(
    const ScratchTree &tree) {
  std::string path;
  auto watcher = WatchingAFileWithTwoNames(tree, path);
  std::filesystem::remove(path);

  // A file made at the name the link now reads is not the watched file.
  tree.File("a.txt (deleted)");

  Expect(watcher->Path(kKey) == path);
}

void TestAMovedWhoseLinkFailsTheCheckReportsNothingAndThePathIsTheLastOne(
    const ScratchTree &tree) {
  std::string path;
  auto watcher = WatchingAFileWithTwoNames(tree, path);
  std::filesystem::remove(path);

  // The file itself is renamed by its other name; the link still reads
  // `a.txt (deleted)`, which finds nothing.
  std::filesystem::rename(tree.Root() + "/other.txt", tree.Root() + "/c.txt");

  Expect(watcher->TakeReports().empty());
  Expect(watcher->Path(kKey) == path);
}

void TestARenameOfAnotherNameOfTheFileIsNotMoved(const ScratchTree &tree) {
  std::string path;
  auto watcher = WatchingAFileWithTwoNames(tree, path);

  std::filesystem::rename(tree.Root() + "/other.txt", tree.Root() + "/c.txt");

  // The file is where it was: no new path to report.
  Expect(watcher->TakeReports().empty());
  Expect(watcher->Path(kKey) == path);
}

// The most events the system queues for a watcher before it drops the rest.
std::size_t QueueLimit() {
  std::size_t limit = 0;
  std::ifstream("/proc/sys/fs/inotify/max_queued_events") >> limit;
  return limit;
}

// Fills the system's event queue with writes to two files, alternating so no
// two events in a row are the same one the system would merge.
void FillTheQueue(const std::string &first, const std::string &second) {
  // open is variadic in its C declaration.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  std::array<solibre::kit::UniqueFd, 2> files{
      solibre::kit::UniqueFd(::open(first.c_str(), O_WRONLY | O_APPEND)),
      solibre::kit::UniqueFd(::open(second.c_str(), O_WRONLY | O_APPEND))};
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  // A few more than the queue holds, so the system's overflow event is made.
  const std::size_t events = QueueLimit() + 16;
  for (std::size_t written = 0; written < events; ++written) {
    Expect(::write(files.at(written % 2).Get(), "x", 1) == 1);
  }
}

void TestAnOverflowChecksEveryWatchAgain(const ScratchTree &tree) {
  using solibre::fileoperations::WatchReport;
  const std::string root = tree.Root();
  const std::vector<std::string> names = {
      "flood-a.txt", "flood-b.txt", "moved.txt", "gone.txt",
      "edited.txt",  "still.txt",   "seen.txt"};
  auto watcher = Opened();
  WatchKey key = kKey;
  for (const std::string &name : names) {
    tree.File(name);
    std::string path = root;
    path += '/';
    path += name;
    Expect(watcher->Watch(path, IdentityOf(path), key++).has_value());
  }

  // A change already reported isn't one again after an overflow.
  Append(root + "/seen.txt", "more");
  Expect(watcher->TakeReports().size() == 1);

  // Everything after the queue fills is lost, whatever it was.
  FillTheQueue(root + "/flood-a.txt", root + "/flood-b.txt");
  std::filesystem::rename(root + "/moved.txt", root + "/moved-now.txt");
  std::filesystem::remove(root + "/gone.txt");
  Append(root + "/edited.txt", "more");
  std::map<WatchKey, WatchReport> reported;
  for (const WatchReport &report : watcher->TakeReports()) {
    Expect(!reported.contains(report.key));
    reported[report.key] = report;
  }

  // Each watch was checked again, and reports what differs from its start.
  Expect(reported.size() == 5);
  Expect(reported[kKey].kind == WatchReport::Kind::kChanged);
  Expect(reported[kKey + 1].kind == WatchReport::Kind::kChanged);
  Expect(reported[kKey + 2].kind == WatchReport::Kind::kMoved);
  Expect(reported[kKey + 2].path == root + "/moved-now.txt");
  Expect(reported[kKey + 3].kind == WatchReport::Kind::kDeleted);
  Expect(reported[kKey + 4].kind == WatchReport::Kind::kChanged);
  Expect(!reported.contains(kKey + 5));
  Expect(!reported.contains(kKey + 6));
}

void TestAnOverflowReportsBothAMoveAndAWriteAndFollowsAFileRenamedOver(
    const ScratchTree &tree) {
  using solibre::fileoperations::WatchReport;
  const std::string root = tree.Root();
  for (const char *name :
       {"flood-a.txt", "flood-b.txt", "both.txt", "over.txt", "newer.txt"}) {
    tree.File(name);
  }
  auto watcher = Opened();
  WatchKey key = kKey;
  for (const char *name :
       {"flood-a.txt", "flood-b.txt", "both.txt", "over.txt"}) {
    std::string path = root;
    path += '/';
    path += name;
    Expect(watcher->Watch(path, IdentityOf(path), key++).has_value());
  }

  FillTheQueue(root + "/flood-a.txt", root + "/flood-b.txt");
  Append(root + "/both.txt", "more");
  std::filesystem::rename(root + "/both.txt", root + "/both-now.txt");
  std::filesystem::rename(root + "/newer.txt", root + "/over.txt");
  std::vector<WatchReport> both;
  std::vector<WatchReport> over;
  for (const WatchReport &report : watcher->TakeReports()) {
    if (report.key == kKey + 2) {
      both.push_back(report);
    } else if (report.key == kKey + 3) {
      over.push_back(report);
    }
  }
  Append(root + "/over.txt", "again");
  const auto later = watcher->TakeReports();

  // A move and a write lost together both show.
  Expect(both.size() == 2);
  Expect(both.size() == 2 && both[0].kind == WatchReport::Kind::kMoved);
  Expect(both.size() == 2 && both[0].path == root + "/both-now.txt");
  Expect(both.size() == 2 && both[1].kind == WatchReport::Kind::kChanged);
  // A file renamed over the watched one, lost, is Changed and then watched.
  Expect(over.size() == 1);
  Expect(over.size() == 1 && over[0].kind == WatchReport::Kind::kChanged);
  Expect(later.size() == 1);
  Expect(later.size() == 1 && later[0].key == kKey + 3);
}

// Waits on the watcher's descriptor, as an event loop does, for at most a
// second (Q1); true when a report was readable by then.
bool ReportsWithinASecond(SysFileWatcher &watcher) {
  pollfd waiting{.fd = watcher.Descriptor(), .events = POLLIN, .revents = 0};
  return ::poll(&waiting, 1, 1000) == 1;
}

void TestARenameARemovalAndAWriteEachReportWithinASecond(
    const ScratchTree &tree) {
  for (const char *name : {"renamed.txt", "removed.txt", "written.txt"}) {
    tree.File(name);
  }
  const std::string root = tree.Root();
  auto watcher = Opened();
  WatchKey key = kKey;
  for (const char *name : {"renamed.txt", "removed.txt", "written.txt"}) {
    std::string path = root;
    path += '/';
    path += name;
    Expect(watcher->Watch(path, IdentityOf(path), key++).has_value());
  }

  std::filesystem::rename(root + "/renamed.txt", root + "/renamed-now.txt");
  Expect(ReportsWithinASecond(*watcher));
  Expect(watcher->TakeReports().size() == 1);
  std::filesystem::remove(root + "/removed.txt");
  Expect(ReportsWithinASecond(*watcher));
  Expect(watcher->TakeReports().size() == 1);
  Append(root + "/written.txt", "more");
  Expect(ReportsWithinASecond(*watcher));
  Expect(watcher->TakeReports().size() == 1);
}

// The descriptors this process holds now (Q3); the listing's own is counted
// each time alike.
std::size_t OpenDescriptors() {
  return static_cast<std::size_t>(
      std::distance(std::filesystem::directory_iterator("/proc/self/fd"),
                    std::filesystem::directory_iterator()));
}

// Passes at once: the descriptors were already as Q3 says; the test is the
// evidence a leak or a second descriptor per watch would break.
void TestAWatcherHoldsOneDescriptorAndOneMoreForEachWatch(
    const ScratchTree &tree) {
  tree.File("a.txt");
  tree.File("b.txt");
  const std::string first = tree.Root() + "/a.txt";
  const std::string second = tree.Root() + "/b.txt";
  const std::size_t before = OpenDescriptors();

  auto watcher = Opened();
  const std::size_t opened = OpenDescriptors();
  Expect(watcher->Watch(first, IdentityOf(first), kKey).has_value());
  const std::size_t watching = OpenDescriptors();
  Expect(watcher->Watch(second, IdentityOf(second), kKey + 1).has_value());
  const std::size_t two = OpenDescriptors();
  SafeSave(tree, "a.txt");
  Expect(watcher->Follow(kKey, first).has_value());
  const std::size_t followed = OpenDescriptors();
  watcher->End(kKey);
  watcher->End(kKey + 1);
  const std::size_t ended = OpenDescriptors();
  watcher.reset();
  const std::size_t closed = OpenDescriptors();

  Expect(opened == before + 1);
  Expect(watching == opened + 1);
  Expect(two == watching + 1);
  Expect(followed == two);
  Expect(ended == opened);
  Expect(closed == before);
}

}  // namespace

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestAWatcherHoldsOneDescriptorAndOneMoreForEachWatch,
       TestARenameARemovalAndAWriteEachReportWithinASecond,
       TestAnOverflowReportsBothAMoveAndAWriteAndFollowsAFileRenamedOver,
       TestAnOverflowChecksEveryWatchAgain,
       TestAMovedWhoseLinkFailsTheCheckReportsNothingAndThePathIsTheLastOne,
       TestARenameOfAnotherNameOfTheFileIsNotMoved,
       TestAFilePlantedAtTheNameTheSystemMarksDeletedIsNeverTheAnswer,
       TestWhileOnlyAnotherNameIsLeftThePathIsTheLastOneGiven,
       TestThePathIsWhereTheFileIsAfterARenameOfItOrOfAFolderAboveIt,
       TestAMoveToAnotherFileSystemIsDeleted,
       TestTwoKeysWatchingTheSameFileBothReport,
       TestAnEndedWatchReportsNothingMore,
       TestFollowingAfterASafeSaveReportsNothingAndWatchesTheNewFile,
       TestASecondWatchsReportIsStillReadableAfterFollow,
       TestAFileRenamedOverItIsChangedAndTheNewFileIsWatched,
       TestNothingIsReportedForAChmodOrAnOpenThatWritesNothing,
       TestAFifoRenamedOverTheFileIsDeleted,
       TestAWriteIsChangedOnceItsWriterCloses,
       TestARemovalIsDeletedOnce,
       TestARenameIsMovedWithTheNewPath,
       TestTheDescriptorIsNonBlockingAndNotReadableWithNoReportWaiting,
       TestAWatchOfTheIdentityReadIsTheSameFile,
       TestAWatchOfAnotherFileThanTheIdentityReadIsChangedWithNoReport,
       TestAFileThatIsNotRegularOrIsMissingIsRefusedWithTheSystemsError});
  return check_status();
}
