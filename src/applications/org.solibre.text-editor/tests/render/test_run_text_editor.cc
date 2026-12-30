// Covers: text-editor R29, Messages (Text Editor's lines); app-framework R16
//
// Text Editor's whole run over a fake platform: the line each failure says, the
// window it opens, and the status, as Files' run is tested.
#include "run_text_editor.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include <solibre/app-framework/save_and_open.h>
#include <solibre/memory/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/pipe.h"
#include "../../../../libraries/org.solibre.app-framework/tests/support/fake_document_files.h"
#include "../../../../libraries/org.solibre.file-chooser/tests/support/fakes.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/run_cases.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "config_watch.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"

namespace {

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
using solibre::testing::Expect;
using solibre::testing::Pipe;
using solibre::texteditor::RunTextEditor;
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
// jscpd:ignore-end

RunOutcome RunTheEditorOn(Application &application, FakePins &pins,
                          const WatchedConfig &pinned_places) {
  FakeFiles files;
  FakeFolders folders;
  const auto choosers =
      MakeFileChoosers(application, folders, kHome, Pins(pins));
  RunOutcome outcome;
  outcome.status = RunTextEditor(application, files, *choosers, pinned_places,
                                 HeapMemory(), outcome.Sink());
  return outcome;
}

RunOutcome RunTheEditorWatching(Application &application,
                                const WatchedConfig &pinned_places) {
  FakePins pins;
  return RunTheEditorOn(application, pins, pinned_places);
}

RunOutcome RunTheEditor(Application &application) {
  return RunTheEditorWatching(
      application, {.name = "pinned-places", .descriptor = -1, .dispatch = {}});
}

// Covers: text-editor R29, Messages: with no display to connect to Text Editor
// says so and exits 1.
void TestItSaysWhenThereIsNoDisplayToConnectTo() {
  ExpectSaysWhenThereIsNoDisplay(RunTheEditor,
                                 "text-editor: cannot connect to the display");
}

// Covers: text-editor R29, Messages: a window the toolkit refuses is said, and
// Text Editor exits 1.
void TestItSaysWhenItCannotMakeTheWindow() {
  ExpectSaysWhenItCannotMakeTheWindow(RunTheEditor,
                                      "text-editor: cannot make the window");
}

// Covers: text-editor R29, Messages: a connection that failed has its cause
// said after `Run`, with the status 1.
void TestItSaysWhyTheConnectionFailed() {
  ExpectSaysWhyTheConnectionFailed(RunTheEditor,
                                   "text-editor: cannot receive: errno 5");
}

// Covers: text-editor R19, R29, Messages: a connection that ends in order
// exits 1 with no cause and says nothing, after Text Editor has opened its
// untitled window.
void TestItOpensAnUntitledWindowAndSaysNothingWhenTheConnectionEndsInOrder() {
  ExpectOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder(RunTheEditor,
                                                                 "Untitled");
}

// Covers: config R8, R10, pinned-folders R39: a watch the loop refuses is said
// as one line naming the `pinned-places` config, the app opens its window and
// runs on, and nothing dispatches it.
void TestItSaysWhenItCannotWatchThePinnedPlacesConfigAndRunsOn() {
  Harness ended;
  ended.Platform().script.push_back(Handshake());
  // The loop refuses a descriptor that is watched already.
  const Pipe taken;
  const auto held = ended.App().Watch(taken.Descriptor(), [] {});
  Expect(held.has_value());
  int dispatches = 0;

  const RunOutcome outcome = RunTheEditorWatching(
      ended.App(), {.name = "pinned-places",
                    .descriptor = taken.Descriptor(),
                    .dispatch = [&dispatches] { ++dispatches; }});

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{
             "text-editor: cannot watch the pinned-places config"});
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

// Covers: adoption R13, text-editor Alerts: the run words the alert of a file
// that isn't UTF-8 text as it always has, as the toolkit's options now leave
// the wording to the app.
void TestItWordsTheAlertOfAFileThatIsNotText() {
  Harness ended;
  FakeFiles files;
  FakeFolders folders;
  FakePins pins;
  files.Put("/a/bad.bin", std::string("a\xFF"
                                      "b"));
  auto &platform = ended.Platform();
  platform.script.push_back(Handshake());
  platform.script.push_back(Messages(app::Open{"/a/bad.bin"}));
  platform.script.push_back(Messages());

  const auto choosers =
      MakeFileChoosers(ended.App(), folders, kHome, Pins(pins));
  RunOutcome outcome;
  outcome.status =
      RunTextEditor(ended.App(), files, *choosers,
                    {.name = "pinned-places", .descriptor = -1, .dispatch = {}},
                    HeapMemory(), outcome.Sink());

  Expect(outcome.status == 1);
  Expect(SaidText(platform,
                  "\xE2\x80\x9C"
                  "bad.bin\xE2\x80\x9D can't be opened because it isn't "
                  "UTF-8 text."));
}

// Covers: pinned-folders R39: Text Editor listens to its pin store for the
// Save and Open windows while it runs: a change that comes while an Open
// window is up shows in it, and waits for nothing; a change that comes after
// the run ends, as the store outlives it, reaches nothing of it.
void TestItListensToThePinsForItsSaveAndOpenWindows() {
  Harness ended;
  FakePins pins;
  // Readable throughout: the loop dispatches it in each wait.
  const Pipe ready;
  ready.Put();
  bool changed = false;
  auto &platform = ended.Platform();
  platform.script.push_back(Handshake());
  platform.script.push_back(Messages(app::Picked{kOpenItem}));
  platform.script.push_back(Messages());
  platform.script.push_back(Messages());

  const RunOutcome outcome = RunTheEditorOn(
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
  Expect(SaidText(platform, "projects"));
  pins.Change({kHome + "/other"});
}

}  // namespace

int main() {
  TestItSaysWhenThereIsNoDisplayToConnectTo();
  TestItSaysWhenItCannotMakeTheWindow();
  TestItSaysWhyTheConnectionFailed();
  TestItOpensAnUntitledWindowAndSaysNothingWhenTheConnectionEndsInOrder();
  TestItSaysWhenItCannotWatchThePinnedPlacesConfigAndRunsOn();
  TestItWordsTheAlertOfAFileThatIsNotText();
  TestItListensToThePinsForItsSaveAndOpenWindows();
  return check_status();
}
