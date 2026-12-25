// Covers: file-tracking R1, R30, R32
//
// The fake watcher the apps' core tests use behaves as the port says: reports
// come out once, paths are the test's, a refusal is once, and an ended watch
// is none.
#include <cerrno>
#include <string>

#include <solibre/file-operations/watcher.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/fake_watcher.h"

namespace {

using solibre::fileoperations::WatchReport;
using solibre::fileoperations::WatchStart;
using solibre::fileoperations::fakes::FakeFileWatcher;
using solibre::testing::Expect;

constexpr solibre::fileoperations::WatchKey kKey = 3;

void TestQueuedReportsComeOutOnce() {
  FakeFileWatcher watcher;
  watcher.queued.push_back(
      {.key = kKey, .kind = WatchReport::Kind::kDeleted, .path = {}});

  const auto first = watcher.TakeReports();

  Expect(first.size() == 1);
  Expect(first.size() == 1 && first[0].key == kKey);
  Expect(watcher.TakeReports().empty());
}

void TestAWatchGivesItsStartAndItsPathUntilItEnds() {
  FakeFileWatcher watcher;
  watcher.start = WatchStart::kChanged;

  const auto started = watcher.Watch("/a/b.txt", {}, kKey);

  Expect(started && *started == WatchStart::kChanged);
  Expect(watcher.Path(kKey) == "/a/b.txt");
  watcher.paths[kKey] = "/a/c.txt";
  Expect(watcher.Path(kKey) == "/a/c.txt");
  watcher.End(kKey);
  Expect(!watcher.Path(kKey).has_value());
  Expect(watcher.ended.size() == 1);
}

void TestARefusalIsGivenOnce() {
  FakeFileWatcher watcher;
  watcher.refusing = EACCES;

  const auto refused = watcher.Watch("/a/b.txt", {}, kKey);
  const auto accepted = watcher.Watch("/a/b.txt", {}, kKey);

  Expect(!refused && refused.error() == EACCES);
  Expect(accepted.has_value());
  Expect(watcher.watched.size() == 1);
}

void TestFollowMovesAWatchAndNotesIt() {
  FakeFileWatcher watcher;
  Expect(!watcher.Follow(kKey, "/a/b.txt").has_value());
  Expect(watcher.Watch("/a/b.txt", {}, kKey).has_value());

  Expect(watcher.Follow(kKey, "/a/c.txt").has_value());

  Expect(watcher.Path(kKey) == "/a/c.txt");
  Expect(watcher.followed.size() == 1);
}

}  // namespace

int main() {
  TestQueuedReportsComeOutOnce();
  TestAWatchGivesItsStartAndItsPathUntilItEnds();
  TestARefusalIsGivenOnce();
  TestFollowMovesAWatchAndNotesIt();
  return check_status();
}
