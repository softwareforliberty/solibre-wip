// Covers: desktop R53
//
// Which Files windows are open and which last had the keyboard focus: New
// Window's and Close Window's states, no cap on the windows, and Close
// Window's target.
#include "core/files_app.h"

#include <cstddef>
#include <optional>
#include <set>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The count is only large enough to pass the display's old limit of 8.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::files::FilesApp;
using solibre::files::WindowId;
using solibre::testing::Expect;

using Id = std::optional<WindowId>;

// More windows than the display once allowed an app connection.
constexpr std::size_t kWindows = 300;

void TestWithNoWindowCloseWindowIsDisabled() {
  const FilesApp app;

  Expect(!app.CanClose());
  Expect(app.Count() == 0);
  Expect(!app.CloseTarget());
}

void TestOpeningAWindowEnablesCloseWindowAndTargetsIt() {
  FilesApp app;

  const WindowId first = app.Open();

  Expect(app.Count() == 1);
  Expect(app.CanClose());
  Expect(app.CloseTarget() == Id(first));
}

void TestEachWindowHasItsOwnId() {
  FilesApp app;
  std::set<WindowId> ids;

  for (std::size_t each = 0; each < kWindows; ++each) {
    ids.insert(app.Open());
  }

  Expect(ids.size() == kWindows);
  Expect(!ids.contains(0));
}

void TestNewWindowIsNeverRefusedAndCountsEachWindow() {
  FilesApp app;

  for (std::size_t each = 0; each < kWindows; ++each) {
    static_cast<void>(app.Open());
  }

  Expect(app.Count() == kWindows);
  Expect(app.CanClose());
  Expect(app.Open() != 0);
  Expect(app.Count() == kWindows + 1);
}

void TestAnIdIsNotGivenAgainAfterItsWindowCloses() {
  FilesApp app;
  const WindowId first = app.Open();
  app.Closed(first);

  const WindowId second = app.Open();

  Expect(second != first);
  Expect(second != 0);
}

void TestCloseWindowTargetsTheWindowThatLastHadTheFocus() {
  FilesApp app;
  const WindowId a = app.Open();
  const WindowId b = app.Open();
  const WindowId c = app.Open();
  // A new window opens with the focus.
  Expect(app.CloseTarget() == Id(c));

  app.Focused(a);
  Expect(app.CloseTarget() == Id(a));
  app.Focused(b);
  Expect(app.CloseTarget() == Id(b));
  app.Focused(b);
  Expect(app.CloseTarget() == Id(b));
}

void TestWhenTheFocusedWindowClosesTheTargetIsTheOneBeforeIt() {
  FilesApp app;
  const WindowId a = app.Open();
  const WindowId b = app.Open();
  const WindowId c = app.Open();
  app.Focused(a);
  app.Focused(c);
  app.Focused(b);

  app.Closed(b);
  Expect(app.CloseTarget() == Id(c));
  app.Closed(c);
  Expect(app.CloseTarget() == Id(a));
  app.Closed(a);

  Expect(!app.CloseTarget());
  Expect(!app.CanClose());
  Expect(app.Count() == 0);
}

void TestClosingAnotherWindowKeepsTheTarget() {
  FilesApp app;
  const WindowId a = app.Open();
  const WindowId b = app.Open();
  app.Focused(a);

  app.Closed(b);

  Expect(app.CloseTarget() == Id(a));
  Expect(app.Count() == 1);
}

void TestAWindowThatIsNotOpenIsIgnored() {
  FilesApp app;
  const WindowId a = app.Open();

  app.Focused(99);
  app.Closed(99);
  app.Closed(a);
  app.Focused(a);
  app.Closed(a);

  Expect(app.Count() == 0);
  Expect(!app.CloseTarget());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestWithNoWindowCloseWindowIsDisabled();
  TestOpeningAWindowEnablesCloseWindowAndTargetsIt();
  TestEachWindowHasItsOwnId();
  TestNewWindowIsNeverRefusedAndCountsEachWindow();
  TestAnIdIsNotGivenAgainAfterItsWindowCloses();
  TestCloseWindowTargetsTheWindowThatLastHadTheFocus();
  TestWhenTheFocusedWindowClosesTheTargetIsTheOneBeforeIt();
  TestClosingAnotherWindowKeepsTheTarget();
  TestAWindowThatIsNotOpenIsIgnored();
  return check_status();
}
