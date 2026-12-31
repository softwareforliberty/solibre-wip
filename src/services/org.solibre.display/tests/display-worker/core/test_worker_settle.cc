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
  rig.worker.OnAppWritable();
  Expect(rig.output.Count("app ") == 0);
  Expect(rig.output.Count("core settled") == 0);
}

// Seventeen settles reach an app that answers none, so 16 pings are held and
// the 17th settle is covered by the newest: its pong sends two `settled`.
void CheckThe17thSettleIsCoveredByTheNewestPing(Rig &rig) {
  Expect(rig.output.Count("app ping") == 16);

  // No ping was made for the 17th, so its serial's pong is a mistake.
  Expect(!rig.worker.OnApp(app::Pong{16}).has_value());
  for (std::uint32_t serial = 0; serial < 15; ++serial) {
    PongSettles(rig, serial, static_cast<int>(serial) + 1);
  }
  PongSettles(rig, 15, 17);

  // A settle after that is answered as usual, with the next serial.
  Settle(rig);
  PongSettles(rig, 16, 18);
}

void TestA17thSettleIsCoveredByTheNewestKeptPing() {
  Rig rig;
  rig.output.SetAppRoom(0);
  for (int i = 0; i < 17; ++i) {
    Settle(rig);
  }
  rig.output.SetAppRoom(-1);
  rig.worker.OnAppWritable();
  CheckThe17thSettleIsCoveredByTheNewestPing(rig);
}

void TestA17thSettleIsCoveredByTheNewestSentPing() {
  Rig rig;
  for (int i = 0; i < 17; ++i) {
    Settle(rig);
  }
  CheckThe17thSettleIsCoveredByTheNewestPing(rig);
}

void TestANewCoresSettleCoveredByAnOldCoresPingIsAnswered() {
  Rig rig;
  for (int i = 0; i < 16; ++i) {
    Settle(rig);
  }
  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  solibre::display::testing::Handshake(rig.worker, false);
  // The new core's settle finds 16 pings held, all from the old core.
  Settle(rig);
  for (std::uint32_t serial = 0; serial < 15; ++serial) {
    PongSettles(rig, serial, 0);
  }
  PongSettles(rig, 15, 1);
}

void TestAPingHeldWhenTheCoreRestartsSendsNoSettled() {
  Rig rig;
  Settle(rig);
  Expect(rig.output.Count("app ping 0") == 1);

  rig.worker.OnChannelLost();
  rig.worker.OnReconnected();
  solibre::display::testing::Handshake(rig.worker, false);
  PongSettles(rig, 0, 0);

  // The new core's own settle is answered.
  Settle(rig);
  PongSettles(rig, 1, 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestSettledComesOnlyOnASettlePingsPong();
  TestASettlePingLeavesTheNotRespondingStateAsItWas();
  TestAPongOfNeitherKindIsAProblem();
  TestAStoppedAppsHeldPingsAreAnsweredInTurnOnceItAnswers();
  TestWhenTheAppIsGoneNoPingIsSentAndNoneIsHeld();
  TestA17thSettleIsCoveredByTheNewestKeptPing();
  TestA17thSettleIsCoveredByTheNewestSentPing();
  TestAPingHeldWhenTheCoreRestartsSendsNoSettled();
  TestANewCoresSettleCoveredByAnOldCoresPingIsAnswered();
  return check_status();
}
