// Covers: desktop R52, R53, Messages (Files' lines)
//
// Files' whole run over a fake platform: the line each failure says, the
// window it opens, and the status, as the demo's run is tested.
#include "run_files.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/run_cases.h"
#include "../core/fakes.h"
#include "browse/core/places.h"
#include "fakes.h"
#include "files_main.h"
#include "solibre/toolkit/application.h"

namespace {

namespace fakes = solibre::files::fakes;
using solibre::files::PlacesOf;
using solibre::files::Ports;
using solibre::files::RunFiles;
using solibre::files::testing::FakeClock;
using solibre::files::testing::FakeFolders;
using solibre::files::testing::FakePins;
using solibre::files::testing::kHome;
using solibre::toolkit::Application;
using solibre::toolkit::testing::
    ExpectOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder;
using solibre::toolkit::testing::ExpectSaysWhenItCannotMakeTheWindow;
using solibre::toolkit::testing::ExpectSaysWhenThereIsNoDisplay;
using solibre::toolkit::testing::ExpectSaysWhyTheConnectionFailed;
using solibre::toolkit::testing::RunOutcome;
// jscpd:ignore-end

RunOutcome RunTheFiles(Application &application) {
  FakeFolders folders;
  FakeClock clock;
  fakes::FileSystem files;
  fakes::TrashRecords records;
  FakePins pins;
  fakes::WindowStore windows;
  RunOutcome outcome;
  outcome.status = RunFiles(
      application,
      Ports{.folders = folders,
            .clock = clock,
            .files = files,
            .records = records,
            .pins = pins,
            .windows = windows,
            .places = PlacesOf(kHome)},
      [] { return true; },
      [&outcome](const std::string &line) { outcome.lines.push_back(line); });
  return outcome;
}

// Covers: desktop R52, Messages: with no display to connect to Files says so
// and exits 1.
void TestFilesSaysWhenThereIsNoDisplayToConnectTo() {
  ExpectSaysWhenThereIsNoDisplay(RunTheFiles,
                                 "files: cannot connect to the display");
}

// Covers: desktop R52, Messages: a window the toolkit refuses is said, and
// Files exits 1.
void TestFilesSaysWhenItCannotMakeTheWindow() {
  ExpectSaysWhenItCannotMakeTheWindow(RunTheFiles,
                                      "files: cannot make the window");
}

// Covers: desktop R52, Messages: a connection that failed has its cause said
// after `Run`, with the status 1.
void TestFilesSaysWhyTheConnectionFailed() {
  ExpectSaysWhyTheConnectionFailed(RunTheFiles,
                                   "files: cannot receive: errno 5");
}

// Covers: desktop R53, Messages: a connection that ends in order exits 1 with
// no cause and says nothing, after Files has opened its window on the home
// folder.
void TestFilesOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder() {
  ExpectOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder(RunTheFiles,
                                                                 "Home");
}

}  // namespace

int main() {
  TestFilesSaysWhenThereIsNoDisplayToConnectTo();
  TestFilesSaysWhenItCannotMakeTheWindow();
  TestFilesSaysWhyTheConnectionFailed();
  TestFilesOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder();
  return check_status();
}
