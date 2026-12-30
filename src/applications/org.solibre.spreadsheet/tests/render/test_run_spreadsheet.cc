// Covers: spreadsheet R25, Messages (Spreadsheet's lines); adoption R1;
// app-framework R16
//
// Spreadsheet's whole run over a fake platform: the line each failure says, the
// window it opens, the pinned folders its Save and Open windows show, and the
// status, as Text Editor's run is tested.
#include "run_spreadsheet.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/pipe.h"
#include "../../../../libraries/org.solibre.app-framework/tests/support/fake_document_files.h"
#include "../../../../libraries/org.solibre.file-chooser/tests/support/fakes.h"
#include "config_watch.h"
#include "fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "run_cases.h"

#include <solibre/app-framework/save_and_open.h>
#include <solibre/memory/memory.h>
#include <solibre/toolkit/application.h>
// jscpd:ignore-end

namespace {

// jscpd:ignore-start (the document apps' run tests read alike: each drives the
// same fake platform through its own run, as Text Editor's does)
namespace app = solibre::display::protocol::app;

using solibre::appframework::MakeFileChoosers;
using solibre::appframework::Pins;
using solibre::appframework::testing::FakeFiles;
using solibre::config::WatchedConfig;
using solibre::display::protocol::app::CreateWindow;
using solibre::display::protocol::app::SetText;
using solibre::filechooser::testing::FakeFolders;
using solibre::filechooser::testing::FakePins;
using solibre::filechooser::testing::kHome;
using solibre::memory::HeapMemory;
using solibre::spreadsheet::RunSpreadsheet;
using solibre::testing::Expect;
using solibre::testing::Pipe;
using solibre::toolkit::Application;
using solibre::toolkit::testing::
    ExpectOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder;
using solibre::toolkit::testing::ExpectSaysWhenItCannotMakeTheWindow;
using solibre::toolkit::testing::ExpectSaysWhenThereIsNoDisplay;
using solibre::toolkit::testing::ExpectSaysWhyTheConnectionFailed;
using solibre::toolkit::testing::FakePlatform;
using solibre::toolkit::testing::Handshake;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::RunOutcome;
using solibre::toolkit::testing::SentOf;

RunOutcome RunTheSheetOn(Application &application, FakePins &pins,
                         const WatchedConfig &pinned_places) {
  FakeFiles files;
  FakeFolders folders;
  const auto choosers =
      MakeFileChoosers(application, folders, kHome, Pins(pins));
  RunOutcome outcome;
  outcome.status = RunSpreadsheet(application, files, *choosers, pinned_places,
                                  HeapMemory(), outcome.Sink());
  return outcome;
}

RunOutcome RunTheSheetWatching(Application &application,
                               const WatchedConfig &pinned_places) {
  FakePins pins;
  return RunTheSheetOn(application, pins, pinned_places);
}

RunOutcome RunTheSheet(Application &application) {
  return RunTheSheetWatching(
      application, {.name = "pinned-places", .descriptor = -1, .dispatch = {}});
}

// Covers: spreadsheet R25, Messages: with no display to connect to
// Spreadsheet says so and exits 1.
void TestItSaysWhenThereIsNoDisplayToConnectTo() {
  ExpectSaysWhenThereIsNoDisplay(RunTheSheet,
                                 "spreadsheet: cannot connect to the display");
}

// Covers: spreadsheet R25, Messages: a window the toolkit refuses is said, and
// Spreadsheet exits 1.
void TestItSaysWhenItCannotMakeTheWindow() {
  ExpectSaysWhenItCannotMakeTheWindow(RunTheSheet,
                                      "spreadsheet: cannot make the window");
}

// Covers: spreadsheet R25, Messages: a connection that failed has its cause
// said after `Run`, with the status 1.
void TestItSaysWhyTheConnectionFailed() {
  ExpectSaysWhyTheConnectionFailed(RunTheSheet,
                                   "spreadsheet: cannot receive: errno 5");
}

// Covers: spreadsheet R25, Messages: a connection that ends in order exits 1
// with no cause and says nothing, after Spreadsheet has opened its untitled
// window.
void TestItOpensAnUntitledWindowAndSaysNothingWhenTheConnectionEndsInOrder() {
  ExpectOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder(RunTheSheet,
                                                                 "Untitled");
}

// Covers: adoption R1, spreadsheet Messages, config R8, R10: a watch the loop
// refuses is said as one line naming the `pinned-places` config, the app opens
// its window and runs on, and nothing dispatches it.
void TestItSaysWhenItCannotWatchThePinnedPlacesConfigAndRunsOn() {
  Harness ended;
  ended.Platform().script.push_back(Handshake());
  // The loop refuses a descriptor that is watched already.
  const Pipe taken;
  const auto held = ended.App().Watch(taken.Descriptor(), [] {});
  Expect(held.has_value());
  int dispatches = 0;

  const RunOutcome outcome = RunTheSheetWatching(
      ended.App(), {.name = "pinned-places",
                    .descriptor = taken.Descriptor(),
                    .dispatch = [&dispatches] { ++dispatches; }});

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{
             "spreadsheet: cannot watch the pinned-places config"});
  Expect(SentOf<CreateWindow>(ended.Platform()).size() == 1);
  Expect(dispatches == 0);
}

// The File menu's Open item, as the toolkit numbers the menus' items.
constexpr std::uint32_t kOpenItem = 2;

// Whether the application has sent a text that is `text`.
bool SaidText(const FakePlatform &platform, const std::string &text) {
  const auto sets = SentOf<SetText>(platform);
  return std::ranges::any_of(
      sets, [&text](const auto &set) { return set.text == text; });
}

// Covers: adoption R1, pinned-folders R39: Spreadsheet's Open window shows the
// folders its pin store holds when it opens, and follows a change that comes
// while it is up, which waits for nothing; a change that comes after the run
// ends, as the store outlives it, reaches nothing of it.
void TestItShowsThePinsInItsOpenWindowAndFollowsTheirChanges() {
  Harness ended;
  FakePins pins;
  pins.paths = {kHome + "/reports"};
  // Readable throughout: the loop dispatches it in each wait.
  const Pipe ready;
  ready.Put();
  bool changed = false;
  auto &platform = ended.Platform();
  platform.script.push_back(Handshake());
  platform.script.push_back(Messages(app::Picked{kOpenItem}));
  platform.script.push_back(Messages());
  platform.script.push_back(Messages());

  const RunOutcome outcome = RunTheSheetOn(
      ended.App(), pins,
      {.name = "pinned-places",
       .descriptor = ready.Descriptor(),
       .dispatch = [&] {
         // Once the Open window is up, the pins change under it.
         if (!changed && SentOf<CreateWindow>(platform).size() == 2) {
           changed = true;
           pins.Change({kHome + "/projects"});
         }
       }});

  Expect(outcome.status == 1);
  Expect(changed);
  Expect(pins.listeners.size() == 1);
  Expect(SaidText(platform, "reports"));
  Expect(SaidText(platform, "projects"));
  pins.Change({kHome + "/other"});
}
// jscpd:ignore-end

}  // namespace

int main() {
  TestItSaysWhenThereIsNoDisplayToConnectTo();
  TestItSaysWhenItCannotMakeTheWindow();
  TestItSaysWhyTheConnectionFailed();
  TestItOpensAnUntitledWindowAndSaysNothingWhenTheConnectionEndsInOrder();
  TestItSaysWhenItCannotWatchThePinnedPlacesConfigAndRunsOn();
  TestItShowsThePinsInItsOpenWindowAndFollowsTheirChanges();
  return check_status();
}
