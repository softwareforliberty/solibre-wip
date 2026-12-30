// Covers: toolkit-parts R75
//
// `RunApplication` over a fake platform: the line each failure says, the
// windows `start` makes, and the status, held to the cases every app's run is.
#include <unistd.h>

#include <array>
#include <cstddef>
#include <cstdio>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "run_cases.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/run.h"
#include "solibre/toolkit/types.h"

// The numbers are a window's size and room for a line.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

constexpr std::size_t kRoom = 64;

// jscpd:ignore-start (each test names the symbols it uses)
using solibre::testing::Expect;
using solibre::toolkit::Application;
using solibre::toolkit::RunApplication;
using solibre::toolkit::SayOnStandardError;
using solibre::toolkit::Size;
using solibre::toolkit::testing::
    ExpectOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder;
using solibre::toolkit::testing::ExpectSaysWhenItCannotMakeTheWindow;
using solibre::toolkit::testing::ExpectSaysWhenThereIsNoDisplay;
using solibre::toolkit::testing::ExpectSaysWhyTheConnectionFailed;
using solibre::toolkit::testing::RunOutcome;
// jscpd:ignore-end

// The run of an app named `Named`, whose start makes one window, the first
// windows of which are `made` in the failure line.
RunOutcome RunNamedMaking(Application &application, const std::string &made) {
  RunOutcome outcome;
  outcome.status = RunApplication(
      application, "named",
      [&application] {
        return application
            .CreateWindow("Named", Size{.width = 200, .height = 100})
            .has_value();
      },
      outcome.Sink(), made);
  return outcome;
}

RunOutcome RunNamed(Application &application) {
  return RunNamedMaking(application, "window");
}

RunOutcome RunNamedMenuBar(Application &application) {
  return RunNamedMaking(application, "menu bar");
}

void TestItSaysWhatTheAppsFirstWindowsAreWhenStartCannotMakeThem() {
  ExpectSaysWhenItCannotMakeTheWindow(RunNamedMenuBar,
                                      "named: cannot make the menu bar");
}

void TestItSaysWhenThereIsNoDisplayToConnectTo() {
  ExpectSaysWhenThereIsNoDisplay(RunNamed,
                                 "named: cannot connect to the display");
}

void TestItSaysWhenStartCannotMakeTheWindow() {
  ExpectSaysWhenItCannotMakeTheWindow(RunNamed,
                                      "named: cannot make the window");
}

void TestItSaysWhyTheConnectionFailed() {
  ExpectSaysWhyTheConnectionFailed(RunNamed, "named: cannot receive: errno 5");
}

void TestItStartsOnceAndSaysNothingWhenTheConnectionEndsInOrder() {
  ExpectOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder(RunNamed,
                                                                 "Named");
}

// Covers: toolkit-parts R75: a line is said to the standard error stream with
// a newline.
void TestALineIsSaidToStandardErrorWithANewline() {
  std::array<int, 2> ends{};
  Expect(pipe(ends.data()) == 0);
  const int file = ends.at(1);
  std::fflush(stderr);
  const int saved = dup(STDERR_FILENO);
  dup2(file, STDERR_FILENO);

  SayOnStandardError("text-editor: cannot make the window");
  std::fflush(stderr);
  dup2(saved, STDERR_FILENO);
  close(saved);

  close(file);
  std::string said(kRoom, '\0');
  const ssize_t got = read(ends.at(0), said.data(), said.size());
  close(ends.at(0));
  said.resize(got < 0 ? 0 : static_cast<std::size_t>(got));
  Expect(said == "text-editor: cannot make the window\n");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestALineIsSaidToStandardErrorWithANewline();
  TestItSaysWhenThereIsNoDisplayToConnectTo();
  TestItSaysWhenStartCannotMakeTheWindow();
  TestItSaysWhatTheAppsFirstWindowsAreWhenStartCannotMakeThem();
  TestItSaysWhyTheConnectionFailed();
  TestItStartsOnceAndSaysNothingWhenTheConnectionEndsInOrder();
  return check_status();
}
