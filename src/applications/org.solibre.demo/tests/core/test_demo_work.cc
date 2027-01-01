// Covers: basic-widgets R41
//
// The pretend work of the demo's progress dialogs: how far it comes and what
// its caption says.
#include "core/demo_work.h"

#include <chrono>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are the works' lengths and shares.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::demo::DemoWork;
using solibre::testing::Expect;
using std::chrono::seconds;

void TestWorkNotStartedSaysNone() {
  const DemoWork work("Copying", seconds(10));

  Expect(work.Caption() == "Copying: none");
  Expect(!work.Running() && work.Share() == 0);
}

void TestStartedWorkSaysNothingDone() {
  DemoWork work("Updating", seconds(5));

  work.Start();

  Expect(work.Caption() == "Updating: 0%");
  Expect(work.Running() && work.Share() == 0);
}

// Does `steps` steps of `work`.
void Do(DemoWork &work, int steps) {
  for (int step = 0; step < steps; ++step) {
    work.Tick();
  }
}

// A step is 100 ms, so 10 seconds are 100 steps and 5 seconds 50.
void TestEachStepMovesTheWorkOnByItsShare() {
  DemoWork ten("Copying", seconds(10));
  ten.Start();
  DemoWork five("Updating", seconds(5));
  five.Start();

  Do(ten, 40);
  Do(five, 20);

  Expect(ten.Share() == 0.4 && ten.Caption() == "Copying: 40%");
  Expect(five.Share() == 0.4 && five.Caption() == "Updating: 40%");
}

void TestTheLastStepFinishesTheWorkAndNoStepDoesMore() {
  DemoWork work("Updating", seconds(5));
  work.Start();
  Do(work, 49);
  Expect(work.Running() && work.Caption() == "Updating: 98%");

  Do(work, 3);

  Expect(!work.Running() && work.Share() == 1);
  Expect(work.Caption() == "Updating: finished");
}

void TestCanceledWorkStopsWhereItIs() {
  DemoWork work("Copying", seconds(10));
  work.Start();
  Do(work, 30);

  work.Cancel();
  Do(work, 10);

  Expect(!work.Running() && work.Share() == 0.3);
  Expect(work.Caption() == "Copying: canceled");
}

void TestCancelingWorkThatDoesNotRunChangesNothing() {
  DemoWork waiting("Copying", seconds(10));
  DemoWork done("Updating", seconds(5));
  done.Start();
  Do(done, 50);

  waiting.Cancel();
  Do(waiting, 10);
  done.Cancel();

  Expect(waiting.Caption() == "Copying: none" && waiting.Share() == 0);
  Expect(done.Caption() == "Updating: finished");
}

void TestStartingAgainBeginsFromNothing() {
  DemoWork work("Copying", seconds(10));
  work.Start();
  Do(work, 30);
  work.Cancel();

  work.Start();

  Expect(work.Running() && work.Share() == 0);
  Expect(work.Caption() == "Copying: 0%");
  Expect(work.Starts() == 2);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestStartingAgainBeginsFromNothing();
  TestWorkNotStartedSaysNone();
  TestStartedWorkSaysNothingDone();
  TestEachStepMovesTheWorkOnByItsShare();
  TestTheLastStepFinishesTheWorkAndNoStepDoesMore();
  TestCanceledWorkStopsWhereItIs();
  TestCancelingWorkThatDoesNotRunChangesNothing();
  return check_status();
}
