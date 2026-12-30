// Covers: desktop R14, R15, R16, R26, R72
//
// The focus rules: which window and which app follow each change.
#include "core/focus_rules.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/windows.h"

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// The keys and indexes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Connection;
using solibre::display::FocusAnswer;
using solibre::display::FocusChange;
using solibre::display::FocusEvent;
using solibre::display::FocusInput;
using solibre::display::NextFocus;
using solibre::display::StackEntry;
using solibre::display::WindowKey;
using solibre::display::WindowKind;
using solibre::testing::Expect;

WindowKey Key(std::uint32_t id) { return WindowKey{.app = 1, .id = id}; }

StackEntry Window(std::uint32_t id, Connection connection, std::size_t app,
                  WindowKind kind = WindowKind::kNormal) {
  return StackEntry{
      .key = Key(id), .kind = kind, .connection = connection, .app = app};
}

FocusAnswer Ask(FocusEvent event, const std::vector<StackEntry> &stack,
                std::optional<WindowKey> window,
                std::optional<std::size_t> focused_app) {
  return NextFocus(FocusInput{.event = event,
                              .stack = stack,
                              .window = window,
                              .focused_app = focused_app});
}

FocusAnswer Focused(const std::vector<StackEntry> &stack,
                    std::optional<WindowKey> window) {
  return Ask(FocusEvent::kFocused, stack, window, std::nullopt);
}

void TestAFoundAppsWindowMakesItsAppTheFocusedApp() {
  const std::vector<StackEntry> stack{Window(1, Connection::kFoundApp, 3)};
  const FocusAnswer answer = Focused(stack, Key(1));
  Expect(answer.app == FocusChange::kSet && answer.app_index == 3);
  Expect(answer.window == FocusChange::kUnchanged);
}

void TestTheDesktopsWindowsLeaveTheFocusedAppAsItWas() {
  const std::vector<StackEntry> stack{
      Window(1, Connection::kDesktop, 0),
      Window(2, Connection::kDesktop, 0, WindowKind::kMenu)};
  Expect(Focused(stack, Key(1)).app == FocusChange::kUnchanged);
  Expect(Focused(stack, Key(2)).app == FocusChange::kUnchanged);
}

void TestAStoppedAppsOrAnUnidentifiedWindowMakesTheFocusedAppNone() {
  const std::vector<StackEntry> stack{Window(1, Connection::kStoppedApp, 2),
                                      Window(2, Connection::kUnidentified, 0)};
  Expect(Focused(stack, Key(1)).app == FocusChange::kNone);
  Expect(Focused(stack, Key(2)).app == FocusChange::kNone);
}

void TestFocusMovedToNoWindowOrAMissingOneChangesNothing() {
  const std::vector<StackEntry> stack{Window(1, Connection::kFoundApp, 0)};
  const FocusAnswer none = Focused(stack, std::nullopt);
  Expect(none.app == FocusChange::kUnchanged &&
         none.window == FocusChange::kUnchanged);
  Expect(Focused(stack, Key(9)).app == FocusChange::kUnchanged);
}

void TestTheFocusedWindowGoingMovesFocusToItsAppsTopWindow() {
  const std::vector<StackEntry> stack{
      Window(1, Connection::kFoundApp, 0), Window(2, Connection::kFoundApp, 1),
      Window(3, Connection::kFoundApp, 0), Window(4, Connection::kFoundApp, 1)};
  const FocusAnswer answer =
      Ask(FocusEvent::kFocusedGone, stack, std::nullopt, 0);
  Expect(answer.window == FocusChange::kSet && answer.key == Key(3));
  Expect(answer.app == FocusChange::kUnchanged);
}

void TestTheFocusedWindowGoingWithNoWindowLeftOfItsAppMovesFocusToNone() {
  const std::vector<StackEntry> stack{Window(2, Connection::kFoundApp, 1)};
  Expect(Ask(FocusEvent::kFocusedGone, stack, std::nullopt, 0).window ==
         FocusChange::kNone);
  Expect(
      Ask(FocusEvent::kFocusedGone, stack, std::nullopt, std::nullopt).window ==
      FocusChange::kNone);
}

void TestTheAppsTopWindowIsANormalOneOfItsCurrentRun() {
  const std::vector<StackEntry> stack{
      Window(1, Connection::kFoundApp, 0),
      Window(2, Connection::kStoppedApp, 0), Window(3, Connection::kDesktop, 0),
      Window(4, Connection::kFoundApp, 0, WindowKind::kMenu)};
  const FocusAnswer answer =
      Ask(FocusEvent::kFocusedGone, stack, std::nullopt, 0);
  Expect(answer.window == FocusChange::kSet && answer.key == Key(1));
}

void TestAMenuClosingReturnsFocusToTheWindowThatHadIt() {
  const std::vector<StackEntry> stack{Window(1, Connection::kFoundApp, 0),
                                      Window(2, Connection::kFoundApp, 1)};
  const FocusAnswer answer = Ask(FocusEvent::kMenuClosed, stack, Key(1), 1);
  Expect(answer.window == FocusChange::kSet && answer.key == Key(1));
  Expect(answer.app == FocusChange::kUnchanged);
}

void TestAMenuClosingWhoseReturnWindowIsGoneFollowsR72() {
  const std::vector<StackEntry> stack{Window(1, Connection::kFoundApp, 0),
                                      Window(2, Connection::kFoundApp, 1)};
  const FocusAnswer answer = Ask(FocusEvent::kMenuClosed, stack, Key(7), 1);
  Expect(answer.window == FocusChange::kSet && answer.key == Key(2));
  const FocusAnswer none = Ask(FocusEvent::kMenuClosed, stack, Key(7), 4);
  Expect(none.window == FocusChange::kNone);
}

void TestTheFocusedAppStoppingFocusesTheTopWindowOfAnAppThatRuns() {
  const std::vector<StackEntry> stack{Window(1, Connection::kFoundApp, 0),
                                      Window(2, Connection::kStoppedApp, 1),
                                      Window(3, Connection::kUnidentified, 0)};
  const FocusAnswer answer =
      Ask(FocusEvent::kAppStopped, stack, std::nullopt, 1);
  Expect(answer.window == FocusChange::kSet && answer.key == Key(1));
  Expect(answer.app == FocusChange::kSet && answer.app_index == 0);
}

void TestTheFocusedAppStoppingWithNoAppRunningMakesTheAppNoneAndKeepsFocus() {
  const std::vector<StackEntry> stack{Window(2, Connection::kStoppedApp, 1)};
  const FocusAnswer answer =
      Ask(FocusEvent::kAppStopped, stack, std::nullopt, 1);
  Expect(answer.app == FocusChange::kNone &&
         answer.window == FocusChange::kUnchanged);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAFoundAppsWindowMakesItsAppTheFocusedApp();
  TestTheDesktopsWindowsLeaveTheFocusedAppAsItWas();
  TestAStoppedAppsOrAnUnidentifiedWindowMakesTheFocusedAppNone();
  TestFocusMovedToNoWindowOrAMissingOneChangesNothing();
  TestTheFocusedWindowGoingMovesFocusToItsAppsTopWindow();
  TestTheFocusedWindowGoingWithNoWindowLeftOfItsAppMovesFocusToNone();
  TestTheAppsTopWindowIsANormalOneOfItsCurrentRun();
  TestAMenuClosingReturnsFocusToTheWindowThatHadIt();
  TestAMenuClosingWhoseReturnWindowIsGoneFollowsR72();
  TestTheFocusedAppStoppingFocusesTheTopWindowOfAnAppThatRuns();
  TestTheFocusedAppStoppingWithNoAppRunningMakesTheAppNoneAndKeepsFocus();
  return check_status();
}
