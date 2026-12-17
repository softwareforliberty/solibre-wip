// Covers: text-editor R29, Messages (Text Editor's lines)
//
// Text Editor's whole run over a fake platform: the line each failure says, the
// window it opens, and the status, as Files' run is tested.
#include "run_text_editor.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <string>

#include <solibre/toolkit/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/run_cases.h"
#include "../../../org.solibre.files/tests/render/fakes.h"
#include "fake_document_files.h"
#include "solibre/toolkit/application.h"

namespace {

using solibre::files::testing::FakeFolders;
using solibre::files::testing::FakePins;
using solibre::files::testing::kHome;
using solibre::texteditor::RunTextEditor;
using solibre::toolkit::Application;
using solibre::toolkit::HeapMemory;
using solibre::toolkit::testing::
    ExpectOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder;
using solibre::toolkit::testing::ExpectSaysWhenItCannotMakeTheWindow;
using solibre::toolkit::testing::ExpectSaysWhenThereIsNoDisplay;
using solibre::toolkit::testing::ExpectSaysWhyTheConnectionFailed;
using solibre::toolkit::testing::FakeFiles;
using solibre::toolkit::testing::RunOutcome;
// jscpd:ignore-end

RunOutcome RunTheEditor(Application &application) {
  FakeFiles files;
  FakeFolders folders;
  FakePins pins;
  RunOutcome outcome;
  outcome.status = RunTextEditor(
      application, files, folders, pins, [] {}, kHome, "/icons", HeapMemory(),
      [&outcome](const std::string &line) { outcome.lines.push_back(line); });
  return outcome;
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

}  // namespace

int main() {
  TestItSaysWhenThereIsNoDisplayToConnectTo();
  TestItSaysWhenItCannotMakeTheWindow();
  TestItSaysWhyTheConnectionFailed();
  TestItOpensAnUntitledWindowAndSaysNothingWhenTheConnectionEndsInOrder();
  return check_status();
}
