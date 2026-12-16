// Covers: toolkit-parts R50
//
// The active stack of an app: the stack of the window that last had keyboard
// focus among those with one, else the app's own, else none.
#include "core/active_stack.h"

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The ids and stacks are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::ActiveStack;

constexpr int kAppStack = 0;
constexpr int kFirst = 1;
constexpr int kSecond = 2;

void TestWithNoStackAtAllThereIsNone() {
  ActiveStack active;
  Expect(active.Pick(nullptr) == nullptr);
  active.Focus(1);
  Expect(active.Pick(nullptr) == nullptr);
}

void TestTheAppsStackIsTheActiveOneWhenNoWindowHasOne() {
  ActiveStack active;
  active.Focus(1);
  Expect(active.Pick(&kAppStack) == &kAppStack);
}

void TestTheStackOfTheWindowThatLastHadFocusIsActive() {
  ActiveStack active;
  active.SetStack(1, &kFirst);
  active.SetStack(2, &kSecond);
  active.Focus(1);
  Expect(active.Pick(&kAppStack) == &kFirst);
  active.Focus(2);
  Expect(active.Pick(&kAppStack) == &kSecond);
  active.Focus(1);
  Expect(active.Pick(&kAppStack) == &kFirst);
}

void TestAWindowWithoutAStackIsPassedOver() {
  ActiveStack active;
  active.SetStack(1, &kFirst);
  active.Focus(1);
  active.Focus(2);
  Expect(active.Pick(&kAppStack) == &kFirst);
}

void TestAWindowGivenAStackAfterFocusKeepsItsPlaceInTheOrder() {
  ActiveStack active;
  active.SetStack(1, &kFirst);
  active.Focus(1);
  active.Focus(2);
  active.SetStack(2, &kSecond);
  Expect(active.Pick(&kAppStack) == &kSecond);
}

void TestAWindowThatNeverHadFocusIsLastResort() {
  ActiveStack active;
  active.SetStack(1, &kFirst);
  Expect(active.Pick(&kAppStack) == &kAppStack);
}

void TestARemovedWindowIsForgotten() {
  ActiveStack active;
  active.SetStack(1, &kFirst);
  active.SetStack(2, &kSecond);
  active.Focus(1);
  active.Focus(2);
  active.Remove(2);
  Expect(active.Pick(&kAppStack) == &kFirst);
  active.Remove(1);
  Expect(active.Pick(&kAppStack) == &kAppStack);
}

void TestTwoWindowsMayShareOneStack() {
  ActiveStack active;
  active.SetStack(1, &kFirst);
  active.SetStack(2, &kFirst);
  active.Focus(2);
  Expect(active.Pick(&kAppStack) == &kFirst);
}

void TestAWindowsOwnStackIsFoundByItsId() {
  ActiveStack active;
  active.SetStack(1, &kFirst);
  Expect(active.Stack(1) == &kFirst);
  Expect(active.Stack(2) == nullptr);
  active.Remove(1);
  Expect(active.Stack(1) == nullptr);
}

void TestADetachedStackLeavesEveryWindowThatHadIt() {
  ActiveStack active;
  active.SetStack(1, &kFirst);
  active.SetStack(2, &kFirst);
  active.SetStack(3, &kSecond);
  active.Focus(1);
  active.Focus(2);
  active.Focus(3);
  active.Detach(&kFirst);
  Expect(active.Stack(1) == nullptr && active.Stack(2) == nullptr);
  Expect(active.Stack(3) == &kSecond);
  active.Focus(1);
  Expect(active.Pick(&kAppStack) == &kSecond);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestWithNoStackAtAllThereIsNone();
  TestTheAppsStackIsTheActiveOneWhenNoWindowHasOne();
  TestTheStackOfTheWindowThatLastHadFocusIsActive();
  TestAWindowWithoutAStackIsPassedOver();
  TestAWindowGivenAStackAfterFocusKeepsItsPlaceInTheOrder();
  TestAWindowThatNeverHadFocusIsLastResort();
  TestARemovedWindowIsForgotten();
  TestTwoWindowsMayShareOneStack();
  TestAWindowsOwnStackIsFoundByItsId();
  TestADetachedStackLeavesEveryWindowThatHadIt();
  return check_status();
}
