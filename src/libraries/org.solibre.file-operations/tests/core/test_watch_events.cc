// Covers: file-tracking R2, R32
//
// R2's table: what an event on a watched file means, given its link count,
// whether a file is at its last path, and whether it was modified, and the
// overflow case over facts, since a test can't overflow the queue on demand.
#include "../../core/watch_events.h"

#include <solibre/file-operations/watcher.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::fileoperations::Decide;
using solibre::fileoperations::kEventAttrib;
using solibre::fileoperations::kEventCloseWrite;
using solibre::fileoperations::kEventModify;
using solibre::fileoperations::kEventMoveSelf;
using solibre::fileoperations::kEventQueueOverflow;
using solibre::fileoperations::WatchReport;
using solibre::testing::Expect;

void TestAMoveSelfIsMoved() {
  Expect(Decide(kEventMoveSelf, {}) == WatchReport::Kind::kMoved);
}

void TestAnAttribWithNoLinksLeftIsDeletedUnlessAFileTookItsPath() {
  Expect(Decide(kEventAttrib, {.links = 0}) == WatchReport::Kind::kDeleted);
  Expect(Decide(kEventAttrib, {.links = 0, .file_at_last_path = true}) ==
         WatchReport::Kind::kChanged);
}

void TestADeletionIsReportedOnce() {
  Expect(!Decide(kEventAttrib, {.links = 0, .gone_reported = true}));
}

void TestACloseAfterAWriteIsChangedOnlyWhileTheFileHasANameLeft() {
  Expect(Decide(kEventCloseWrite, {.modified = true}) ==
         WatchReport::Kind::kChanged);
  Expect(!Decide(kEventCloseWrite, {.links = 0, .modified = true}));
}

// These pass at once: the table's other rows are the absence of a report,
// which the code's first version already gave.
void TestNothingHappensForAChangeOfAttributesAWriteOpenedAndClosedOrAModify() {
  Expect(!Decide(kEventAttrib, {.links = 1, .modified = true}));
  Expect(!Decide(kEventCloseWrite, {}));
  Expect(!Decide(kEventModify, {.modified = true}));
}

void TestAnOverflowWithADifferentPathIsMoved() {
  Expect(Decide(kEventQueueOverflow, {.path_differs = true}) ==
         WatchReport::Kind::kMoved);
}

void TestAnOverflowWithNoLinksLeftIsDeletedOrChangedOnceAsAnAttribIs() {
  Expect(Decide(kEventQueueOverflow, {.links = 0}) ==
         WatchReport::Kind::kDeleted);
  Expect(Decide(kEventQueueOverflow, {.links = 0, .file_at_last_path = true}) ==
         WatchReport::Kind::kChanged);
  Expect(!Decide(kEventQueueOverflow, {.links = 0, .gone_reported = true}));
}

void TestAnOverflowWithOnlyTheTimesDifferingIsChanged() {
  Expect(Decide(kEventQueueOverflow, {.times_differ = true}) ==
         WatchReport::Kind::kChanged);
  // Nothing differing is nothing to report; and times alone differing with no
  // overflow isn't a write.
  Expect(!Decide(kEventQueueOverflow, {}));
  Expect(!Decide(kEventAttrib, {.times_differ = true}));
}

}  // namespace

int main() {
  TestAnOverflowWithOnlyTheTimesDifferingIsChanged();
  TestAMoveSelfIsMoved();
  TestAnAttribWithNoLinksLeftIsDeletedUnlessAFileTookItsPath();
  TestADeletionIsReportedOnce();
  TestACloseAfterAWriteIsChangedOnlyWhileTheFileHasANameLeft();
  TestNothingHappensForAChangeOfAttributesAWriteOpenedAndClosedOrAModify();
  TestAnOverflowWithADifferentPathIsMoved();
  TestAnOverflowWithNoLinksLeftIsDeletedOrChangedOnceAsAnAttribIs();
  return check_status();
}
