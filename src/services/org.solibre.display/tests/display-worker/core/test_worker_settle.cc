// Covers: steadier-speed-checks R19
//
// The worker's settle: a `settle` of the core becomes a ping to the app, and
// the app's pong of that ping becomes `settled`, once the pings before it are
// answered, and never for any other pong.
#include <cstddef>
#include <cstdint>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/worker.h"
#include "fake_output.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "worker_rig.h"

// The numbers are serials and microseconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::testing::Rig;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;

// The core asks the worker to settle, which the worker takes.
void Settle(Rig &rig) {
  Expect(rig.worker.OnCore(worker::Settle{}).has_value());
}

// The app answers ping `serial`, which makes `settled` the `total`th.
void PongSettles(Rig &rig, std::uint32_t serial, int total) {
  Expect(rig.worker.OnApp(app::Pong{serial}).has_value());
  Expect(rig.output.Count("core settled") == static_cast<std::size_t>(total));
}

void TestSettledComesOnlyOnASettlePingsPong() {
  Rig rig;
  Settle(rig);
  Expect(rig.output.Count("app ping 0") == 1);
  Expect(rig.output.Count("core settled") == 0);

  PongSettles(rig, 0, 1);
}

void TestASettlePingLeavesTheNotRespondingStateAsItWas() {
  Rig rig;
  Settle(rig);
  Expect(!rig.worker.NextDeadline().has_value());
  rig.output.Advance(100000000);
  rig.worker.OnTime();
  Expect(rig.output.Count("core not-responding") == 0);

  Expect(rig.worker.OnApp(app::Pong{0}).has_value());
  Expect(rig.output.Count("core responding") == 0);
  Expect(rig.output.Count("core not-responding") == 0);
}

void TestAPongOfNeitherKindIsAProblem() {
  Rig rig;
  Expect(!rig.worker.OnApp(app::Pong{9}).has_value());

  Settle(rig);
  Expect(!rig.worker.OnApp(app::Pong{9}).has_value());
  Expect(rig.output.Count("core settled") == 0);
}

void TestAStoppedAppsHeldPingsAreAnsweredInTurnOnceItAnswers() {
  Rig rig;
  rig.output.SetAppRoom(0);
  Settle(rig);
  Settle(rig);
  Expect(rig.output.Count("app ping") == 0);
  // A pong of a ping the connection never took is the app's mistake.
  Expect(!rig.worker.OnApp(app::Pong{0}).has_value());

  rig.output.SetAppRoom(-1);
  rig.worker.OnAppWritable();
  Expect(rig.output.Count("app ping 0") == 1);
  Expect(rig.output.Count("app ping 1") == 1);
  Expect(rig.output.Count("core settled") == 0);

  PongSettles(rig, 0, 1);
  PongSettles(rig, 1, 2);
}

void TestWhenTheAppIsGoneNoPingIsSentAndNoneIsHeld() {
  Rig rig;
  rig.output.SetAppRoom(0);
  Settle(rig);
  rig.worker.OnAppGone();
  rig.output.ForgetLog();

  Settle(rig);
  rig.output.SetAppRoom(-1);
  Expect(rig.output.Count("app ") == 0);
  Expect(rig.output.Count("core settled") == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestSettledComesOnlyOnASettlePingsPong();
  TestASettlePingLeavesTheNotRespondingStateAsItWas();
  TestAPongOfNeitherKindIsAProblem();
  TestAStoppedAppsHeldPingsAreAnsweredInTurnOnceItAnswers();
  TestWhenTheAppIsGoneNoPingIsSentAndNoneIsHeld();
  return check_status();
}
