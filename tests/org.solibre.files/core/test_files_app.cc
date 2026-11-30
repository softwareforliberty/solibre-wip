// Covers: desktop R53
//
// Which Files windows are open and which last had the keyboard focus: New
// Window's and Close Window's states, up to 8 windows, and Close Window's
// target.
#include "core/files_app.h"

#include <cstddef>
#include <optional>
#include <set>

#include "../../support/check.h"
#include "../../support/cxx/expect.h"

// The 8 is the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::files::FilesApp;
using solibre::files::kMostWindows;
using solibre::files::WindowId;
using solibre::testing::Expect;

using Id = std::optional<WindowId>;

// The id of a window that was opened, or 0, which is no window's, when it was
// refused, so a refusal fails the checks on it rather than ending the test.
WindowId IdOf(const Id &opened) { return opened ? *opened : 0; }

void TestWithNoWindowNewWindowIsEnabledAndCloseWindowIsNot() {
  const FilesApp app;

  Expect(app.CanOpen());
  Expect(!app.CanClose());
  Expect(app.Count() == 0);
  Expect(!app.CloseTarget());
}

void TestOpeningAWindowEnablesCloseWindowAndTargetsIt() {
  FilesApp app;

  const Id first = app.Open();

  Expect(first.has_value());
  Expect(app.Count() == 1);
  Expect(app.CanClose());
  Expect(app.CloseTarget() == first);
}

void TestEachWindowHasItsOwnId() {
  FilesApp app;
  std::set<WindowId> ids;

  for (std::size_t each = 0; each < kMostWindows; ++each) {
    ids.insert(IdOf(app.Open()));
  }

  Expect(ids.size() == kMostWindows);
  Expect(!ids.contains(0));
}

void TestNewWindowIsDisabledAtEightWindowsAndOpensNoNinth() {
  FilesApp app;
  for (std::size_t each = 0; each < 7; ++each) {
    Expect(app.Open().has_value());
  }
  Expect(app.CanOpen());

  Expect(app.Open().has_value());

  Expect(app.Count() == 8);
  Expect(!app.CanOpen());
  Expect(!app.Open().has_value());
  Expect(app.Count() == 8);
}

void TestClosingAWindowEnablesNewWindowAgain() {
  FilesApp app;
  Id last;
  for (std::size_t each = 0; each < 8; ++each) {
    last = app.Open();
  }

  app.Closed(IdOf(last));

  Expect(app.Count() == 7);
  Expect(app.CanOpen());
  Expect(app.Open().has_value());
}

void TestAnIdIsNotGivenAgainAfterItsWindowCloses() {
  FilesApp app;
  const WindowId first = IdOf(app.Open());
  app.Closed(first);

  const WindowId second = IdOf(app.Open());

  Expect(second != first);
  Expect(second != 0);
}

void TestCloseWindowTargetsTheWindowThatLastHadTheFocus() {
  FilesApp app;
  const WindowId a = IdOf(app.Open());
  const WindowId b = IdOf(app.Open());
  const WindowId c = IdOf(app.Open());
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
  const WindowId a = IdOf(app.Open());
  const WindowId b = IdOf(app.Open());
  const WindowId c = IdOf(app.Open());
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
  const WindowId a = IdOf(app.Open());
  const WindowId b = IdOf(app.Open());
  app.Focused(a);

  app.Closed(b);

  Expect(app.CloseTarget() == Id(a));
  Expect(app.Count() == 1);
}

void TestAWindowThatIsNotOpenIsIgnored() {
  FilesApp app;
  const WindowId a = IdOf(app.Open());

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
  TestWithNoWindowNewWindowIsEnabledAndCloseWindowIsNot();
  TestOpeningAWindowEnablesCloseWindowAndTargetsIt();
  TestEachWindowHasItsOwnId();
  TestNewWindowIsDisabledAtEightWindowsAndOpensNoNinth();
  TestClosingAWindowEnablesNewWindowAgain();
  TestAnIdIsNotGivenAgainAfterItsWindowCloses();
  TestCloseWindowTargetsTheWindowThatLastHadTheFocus();
  TestWhenTheFocusedWindowClosesTheTargetIsTheOneBeforeIt();
  TestClosingAnotherWindowKeepsTheTarget();
  TestAWindowThatIsNotOpenIsIgnored();
  return check_status();
}
