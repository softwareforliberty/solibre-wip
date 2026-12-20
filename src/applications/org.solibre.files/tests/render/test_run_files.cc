// Covers: desktop R52, R53, Messages (Files' lines)
//
// Files' whole run over a fake platform: the line each failure says, the
// window it opens, and the status, as the demo's run is tested.
#include "run_files.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <array>
#include <span>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/run_cases.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "../core/fakes.h"
#include "browse/core/places.h"
#include "config_watch.h"
#include "fakes.h"
#include "files_main.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"

namespace {

namespace fakes = solibre::files::fakes;
using solibre::display::protocol::app::CreateWindow;
using solibre::files::PlacesOf;
using solibre::files::Ports;
using solibre::files::RunFiles;
using solibre::files::testing::FakeClock;
using solibre::files::testing::FakeFolders;
using solibre::files::testing::FakePins;
using solibre::files::testing::kHome;
using solibre::files::testing::Pipe;
using solibre::testing::Expect;
using solibre::toolkit::Application;
using solibre::toolkit::testing::
    ExpectOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder;
using solibre::toolkit::testing::ExpectSaysWhenItCannotMakeTheWindow;
using solibre::toolkit::testing::ExpectSaysWhenThereIsNoDisplay;
using solibre::toolkit::testing::ExpectSaysWhyTheConnectionFailed;
using solibre::toolkit::testing::Handshake;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::RunOutcome;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

RunOutcome RunTheFilesWatching(
    Application &application,
    std::span<const solibre::config::WatchedConfig> configs) {
  FakeFolders folders;
  FakeClock clock;
  fakes::FileSystem files;
  fakes::TrashRecords records;
  FakePins pins;
  fakes::WindowStore windows;
  RunOutcome outcome;
  outcome.status = RunFiles(application,
                            Ports{.folders = folders,
                                  .clock = clock,
                                  .files = files,
                                  .records = records,
                                  .pins = pins,
                                  .windows = windows,
                                  .places = PlacesOf(kHome)},
                            configs, outcome.Sink());
  return outcome;
}

RunOutcome RunTheFiles(Application &application) {
  return RunTheFilesWatching(application, {});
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

// Covers: config R10: a watch the loop refuses is said as one line, Files
// opens its window and runs on, and nothing dispatches that config.
void TestFilesSaysWhenItCannotWatchAConfigAndRunsOn() {
  Harness ended;
  ended.Platform().script.push_back(Handshake());
  // jscpd:ignore-start (as Text Editor's test sets up its refused watch)
  // The loop refuses a descriptor that is watched already.
  const Pipe taken;
  auto held = ended.App().Watch(taken.Descriptor(), [] {});
  Expect(held.has_value());
  // jscpd:ignore-end
  int dispatches = 0;
  const std::array<solibre::config::WatchedConfig, 1> configs{
      {{.name = "sidebar",
        .descriptor = taken.Descriptor(),
        .dispatch = [&dispatches] { ++dispatches; }}}};

  const RunOutcome outcome = RunTheFilesWatching(ended.App(), configs);

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"files: cannot watch the sidebar config"});
  Expect(SentOf<CreateWindow>(ended.Platform()).size() == 1);
  Expect(dispatches == 0);
}

}  // namespace

int main() {
  TestFilesSaysWhenThereIsNoDisplayToConnectTo();
  TestFilesSaysWhenItCannotMakeTheWindow();
  TestFilesSaysWhyTheConnectionFailed();
  TestFilesOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder();
  TestFilesSaysWhenItCannotWatchAConfigAndRunsOn();
  return check_status();
}
