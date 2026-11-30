// Covers: desktop R52, R53, Messages (Files' lines)
//
// Files' whole run over a fake platform: the line each failure says, the
// window it opens, and the status, as the demo's run is tested.
#include "run_files.h"

#include <string>
#include <vector>

#include "../../org.solibre.toolkit/api/harness.h"
#include "../../org.solibre.toolkit/fake_platform.h"
#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "core/ports.h"
#include "fakes.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/types.h"

namespace {

// A window of the least size, so 256 of them are well within the display's
// device pixels.
constexpr solibre::toolkit::Size kSmall{64, 64};

namespace app = solibre::display::protocol::app;
using solibre::files::RunFiles;
using solibre::files::testing::FakeClock;
using solibre::files::testing::FakeFolders;
using solibre::files::testing::kHome;
using solibre::testing::Expect;
using solibre::toolkit::Application;
using solibre::toolkit::testing::Handshake;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::SentOf;

struct Outcome {
  int status = 0;
  std::vector<std::string> lines;
};

Outcome RunTheFiles(Application &application) {
  FakeFolders folders;
  FakeClock clock;
  Outcome outcome;
  outcome.status = RunFiles(
      application, folders, clock, kHome,
      [&outcome](const std::string &line) { outcome.lines.push_back(line); });
  return outcome;
}

// Covers: desktop R52, Messages: with no display to connect to Files says so
// and exits 1.
void TestFilesSaysWhenThereIsNoDisplayToConnectTo() {
  Application application;

  const Outcome outcome = RunTheFiles(application);

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"files: cannot connect to the display"});
}

// Covers: desktop R52, Messages: a window the toolkit refuses is said, and
// Files exits 1.
void TestFilesSaysWhenItCannotMakeTheWindow() {
  Harness harness;
  // A connection holds at most 256 windows, so Files' is the 257th.
  constexpr int kWindowsAlreadyMade = 256;
  for (int window = 0; window < kWindowsAlreadyMade; ++window) {
    (void)harness.MakeWindow(kSmall, kSmall);
  }

  const Outcome outcome = RunTheFiles(harness.App());

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"files: cannot make the window"});
}

// Covers: desktop R52, Messages: a connection that failed has its cause said
// after `Run`, with the status 1.
void TestFilesSaysWhyTheConnectionFailed() {
  Harness harness;
  solibre::toolkit::detail::Received failed;
  failed.ended = true;
  failed.failure = "cannot receive: errno 5";
  harness.Platform().script.push_back(Handshake());
  harness.Platform().script.push_back(failed);

  const Outcome outcome = RunTheFiles(harness.App());

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"files: cannot receive: errno 5"});
}

// Covers: desktop R53, Messages: a connection that ends in order exits 1 with
// no cause and says nothing, after Files has opened its window on the home
// folder.
void TestFilesOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder() {
  Harness ended;
  ended.Platform().script.push_back(Handshake());

  const Outcome outcome = RunTheFiles(ended.App());

  Expect(outcome.status == 1);
  Expect(outcome.lines.empty());
  const auto creates = SentOf<app::CreateWindow>(ended.Platform());
  Expect(creates.size() == 1);
  Expect(!creates.empty() && creates.front().title == "Home");
}

}  // namespace

int main() {
  TestFilesSaysWhenThereIsNoDisplayToConnectTo();
  TestFilesSaysWhenItCannotMakeTheWindow();
  TestFilesSaysWhyTheConnectionFailed();
  TestFilesOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder();
  return check_status();
}
