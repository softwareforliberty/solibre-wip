// Covers: spreadsheet R25, Messages (Spreadsheet's lines)
//
// Spreadsheet's whole run over a fake platform: the line each failure says, the
// window it opens, and the status, as Text Editor's run is tested.
#include "run_spreadsheet.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../libraries/org.solibre.file-chooser/tests/support/fakes.h"
#include "run_cases.h"

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/memory.h>

#include "fake_document_files.h"

namespace {

using solibre::filechooser::testing::FakeFolders;
using solibre::filechooser::testing::kHome;
using solibre::spreadsheet::RunSpreadsheet;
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

RunOutcome RunTheSheet(Application &application) {
  FakeFiles files;
  FakeFolders folders;
  RunOutcome outcome;
  outcome.status = RunSpreadsheet(
      application, files, folders, kHome, "/icons", HeapMemory(),
      [&outcome](const std::string &line) { outcome.lines.push_back(line); });
  return outcome;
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

}  // namespace

int main() {
  TestItSaysWhenThereIsNoDisplayToConnectTo();
  TestItSaysWhenItCannotMakeTheWindow();
  TestItSaysWhyTheConnectionFailed();
  TestItOpensAnUntitledWindowAndSaysNothingWhenTheConnectionEndsInOrder();
  return check_status();
}
