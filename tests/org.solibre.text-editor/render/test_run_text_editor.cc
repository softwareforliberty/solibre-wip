// Covers: text-editor R29, Messages (Text Editor's lines)
//
// Text Editor's whole run over a fake platform: the line each failure says, the
// window it opens, and the status, as Files' run is tested.
#include "run_text_editor.h"

#include <string>
#include <vector>

#include "../../org.solibre.files/render/fakes.h"
#include "../../org.solibre.toolkit/api/harness.h"
#include "../../org.solibre.toolkit/fake_platform.h"
#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "fakes.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/types.h"

namespace {

// A window of the least size, so 256 of them are well within the display's
// device pixels.
constexpr solibre::toolkit::Size kSmall{64, 64};

namespace app = solibre::display::protocol::app;
using solibre::files::testing::FakeFolders;
using solibre::files::testing::kHome;
using solibre::testing::Expect;
using solibre::texteditor::RunTextEditor;
using solibre::texteditor::testing::FakeFiles;
using solibre::toolkit::Application;
using solibre::toolkit::testing::Failed;
using solibre::toolkit::testing::Handshake;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::SentOf;

struct Outcome {
  int status = 0;
  std::vector<std::string> lines;
};

Outcome RunTheEditor(Application &application) {
  FakeFiles files;
  FakeFolders folders;
  Outcome outcome;
  outcome.status = RunTextEditor(
      application, files, folders, kHome, "/icons",
      [&outcome](const std::string &line) { outcome.lines.push_back(line); });
  return outcome;
}

// Covers: text-editor R29, Messages: with no display to connect to Text Editor
// says so and exits 1.
void TestItSaysWhenThereIsNoDisplayToConnectTo() {
  Application application;

  const Outcome outcome = RunTheEditor(application);

  Expect(outcome.status == 1);
  Expect(outcome.lines == std::vector<std::string>{
                              "text-editor: cannot connect to the display"});
}

// Covers: text-editor R29, Messages: a window the toolkit refuses is said, and
// Text Editor exits 1.
void TestItSaysWhenItCannotMakeTheWindow() {
  Harness harness;
  // A connection holds at most 256 windows, so Text Editor's is the 257th.
  constexpr int kWindowsAlreadyMade = 256;
  for (int window = 0; window < kWindowsAlreadyMade; ++window) {
    (void)harness.MakeWindow(kSmall, kSmall);
  }

  const Outcome outcome = RunTheEditor(harness.App());

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"text-editor: cannot make the window"});
}

// Covers: text-editor R29, Messages: a connection that failed has its cause
// said after `Run`, with the status 1.
void TestItSaysWhyTheConnectionFailed() {
  Harness harness;
  harness.Script({Failed("cannot receive: errno 5")});

  const Outcome outcome = RunTheEditor(harness.App());

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"text-editor: cannot receive: errno 5"});
}

// Covers: text-editor R19, R29, Messages: a connection that ends in order
// exits 1 with no cause and says nothing, after Text Editor has opened its
// untitled window.
void TestItOpensAnUntitledWindowAndSaysNothingWhenTheConnectionEndsInOrder() {
  Harness ended;
  ended.Platform().script.push_back(Handshake());

  const Outcome outcome = RunTheEditor(ended.App());

  Expect(outcome.status == 1);
  Expect(outcome.lines.empty());
  const auto creates = SentOf<app::CreateWindow>(ended.Platform());
  Expect(creates.size() == 1);
  Expect(!creates.empty() && creates.front().title == "Untitled");
}

}  // namespace

int main() {
  TestItSaysWhenThereIsNoDisplayToConnectTo();
  TestItSaysWhenItCannotMakeTheWindow();
  TestItSaysWhyTheConnectionFailed();
  TestItOpensAnUntitledWindowAndSaysNothingWhenTheConnectionEndsInOrder();
  return check_status();
}
