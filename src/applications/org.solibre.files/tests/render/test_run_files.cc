// Covers: desktop R52, R53, Messages (Files' lines)
//
// Files' whole run over a fake platform: the line each failure says, the
// window it opens, and the status, as the demo's run is tested.
#include <solibre/file-operations/places.h>
#include "run_files.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <array>
#include <chrono>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/pipe.h"
#include "../../../../libraries/org.solibre.file-chooser/tests/support/fakes.h"
#include "../../../../libraries/org.solibre.file-operations/tests/support/fakes.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/run_cases.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "../core/fakes.h"
#include "config_watch.h"
#include "fakes.h"
#include "files_main.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"

namespace {

namespace fakes = solibre::files::fakes;
namespace fofakes = solibre::fileoperations::fakes;
using solibre::display::protocol::app::CreateWindow;
using solibre::filechooser::testing::FakeFolders;
using solibre::filechooser::testing::FakePins;
using solibre::filechooser::testing::kHome;
using solibre::fileoperations::PlacesOf;
using solibre::files::Ports;
using solibre::files::RunFiles;
using solibre::files::testing::FakeClock;
using solibre::testing::Expect;
using solibre::testing::Pipe;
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
  fofakes::FileSystem files;
  fofakes::TrashRecords records;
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

// Covers: config R10, pinned-folders R38: a watch the loop refuses is said as
// one line naming the `pinned-places` config, Files opens its window and runs
// on, and nothing dispatches it.
void TestFilesSaysWhenItCannotWatchAConfigAndRunsOn() {
  Harness ended;
  ended.Platform().script.push_back(Handshake());
  // jscpd:ignore-start (as Text Editor's test sets up its refused watch)
  // The loop refuses a descriptor that is watched already.
  const Pipe taken;
  const auto held = ended.App().Watch(taken.Descriptor(), [] {});
  Expect(held.has_value());
  // jscpd:ignore-end
  int dispatches = 0;
  const std::array<solibre::config::WatchedConfig, 1> configs{
      {{.name = "pinned-places",
        .descriptor = taken.Descriptor(),
        .dispatch = [&dispatches] { ++dispatches; }}}};

  const RunOutcome outcome = RunTheFilesWatching(ended.App(), configs);

  Expect(outcome.status == 1);
  Expect(outcome.lines == std::vector<std::string>{
                              "files: cannot watch the pinned-places config"});
  Expect(SentOf<CreateWindow>(ended.Platform()).size() == 1);
  Expect(dispatches == 0);
}

// A config as the waits see it: it notes each deadline it is asked to wait for.
class WaitingConfig {
 public:
  WaitingConfig(std::string name, std::vector<std::string> &log,
                std::vector<std::chrono::steady_clock::time_point> &deadlines)
      : name_(std::move(name)), log_(&log), deadlines_(&deadlines) {}
  void AwaitSynced(std::chrono::steady_clock::time_point deadline) const {
    log_->push_back(name_);
    deadlines_->push_back(deadline);
  }

 private:
  std::string name_;
  std::vector<std::string> *log_;
  std::vector<std::chrono::steady_clock::time_point> *deadlines_;
};

// Covers: config R11: both configs wait for one deadline before the run and
// for one new deadline after it, in that order, and the run's status is kept.
void TestFilesWaitsForBothConfigsToOneDeadlineBeforeAndAfterTheRun() {
  using Clock = std::chrono::steady_clock;
  std::vector<std::string> log;
  std::vector<Clock::time_point> deadlines;
  const WaitingConfig pins("pinned-places", log, deadlines);
  const WaitingConfig windows("windows", log, deadlines);
  constexpr std::chrono::milliseconds kWait{1000};
  const Clock::time_point before = Clock::now();
  Clock::time_point after_run;

  const int status =
      solibre::files::RunBetweenConfigWaits(pins, windows, kWait, [&] {
        log.emplace_back("run");
        after_run = Clock::now();
        return 3;
      });

  Expect(status == 3);
  Expect(log == std::vector<std::string>{"pinned-places", "windows", "run",
                                         "pinned-places", "windows"});
  Expect(deadlines.size() == 4);
  Expect(deadlines.at(0) == deadlines.at(1));
  Expect(deadlines.at(2) == deadlines.at(3));
  Expect(deadlines.at(0) >= before + kWait);
  Expect(deadlines.at(2) >= after_run + kWait);
}

}  // namespace

int main() {
  TestFilesSaysWhenThereIsNoDisplayToConnectTo();
  TestFilesSaysWhenItCannotMakeTheWindow();
  TestFilesSaysWhyTheConnectionFailed();
  TestFilesOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder();
  TestFilesSaysWhenItCannotWatchAConfigAndRunsOn();
  TestFilesWaitsForBothConfigsToOneDeadlineBeforeAndAfterTheRun();
  return check_status();
}
