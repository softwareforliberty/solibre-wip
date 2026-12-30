// Covers: seat-helper-split R15, R16, R17
//
// A helper's connection against helpers played by processes of their own: the
// tries of the start to 10 seconds from one `started_at` (and what a link that
// starts late has), a `hello` that does not arrive in 100 ms as a failed try,
// a full listen queue as a failed try at once, a failed try leaving nothing
// open, a `SIGKILL` judged a crash and its 5 seconds of tries, a helper that
// closes and runs on judged a stop after 1 second without blocking the caller,
// `stopping` judged a stop at once, and the descriptors that stay open until
// they are unwatched.
#include "sys/helper_connection.h"

#include <poll.h>

#include <cerrno>
#include <chrono>
#include <cstddef>
#include <expected>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../../../../../tests/support/cxx/failed_with.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "forked_helper.h"
#include "helper_scenes.h"
#include "kit/unique_fd.h"
#include "listening_helper.h"
#include "protocol/devices.h"
#include "sys/helper_link.h"
#include "sys/helper_read.h"

// The times are the spec's own, in milliseconds; the poll names come from the
// headers behind <poll.h>.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

namespace devices = solibre::display::protocol::devices;
using solibre::display::Clock;
using solibre::display::DevicesInterface;
using solibre::display::FakeClock;
using solibre::display::ForkedHelper;
using solibre::display::GreetsThen;
using solibre::display::GreetsThenRunsOn;
using solibre::display::HelperBody;
using solibre::display::HelperChange;
using solibre::display::HelperConnection;
using solibre::display::HelperLink;
using solibre::display::OpenDescriptorCount;
using solibre::display::Reached;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::testing::FailedWith;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

using Connection = HelperConnection<DevicesInterface>;
using Kind = Reached::Kind;

// ---- The helpers the cases play against ----

// Greets and runs on.
HelperBody Hello() {
  return GreetsThenRunsOn<DevicesInterface>([](const UniqueFd &) {});
}

// Greets, then sends `stopping`, closes the connection and runs on.
HelperBody HelloThenStopping() {
  return GreetsThenRunsOn<DevicesInterface>([](UniqueFd &connection) {
    solibre::display::SendOutgoing(connection,
                                   solibre::display::StoppingPacket());
    connection.Reset();
  });
}

// Greets, then closes the connection and runs on.
HelperBody HelloThenClose() {
  return GreetsThenRunsOn<DevicesInterface>(
      [](UniqueFd &connection) { connection.Reset(); });
}

// Greets, then closes the connection and ends.
HelperBody HelloThenExit() {
  return GreetsThen<DevicesInterface>([](const UniqueFd &) {});
}

// Accepts and says nothing.
HelperBody Silent() {
  return [](const auto &helper) {
    const UniqueFd connection = solibre::display::AcceptCore(helper);
    solibre::display::RunOn();
  };
}

// Accepts every connection and closes it at once.
HelperBody ClosesEveryConnection() {
  return [](const auto &helper) {
    while (true) {
      const UniqueFd connection = solibre::display::AcceptCore(helper);
    }
  };
}

// Listens and never accepts.
HelperBody NoAccept() {
  return [](const auto & /*helper*/) { solibre::display::RunOn(); };
}

Connection Make(const std::string &path, Clock *clock) {
  auto connection = Connection::Create(path, clock);
  Expect(connection.has_value());
  return *std::move(connection);
}

// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// A helper that does `body`, and a connection to it that has made its start,
// on a clock that a test sets, from 0.
struct Started {
  Started(const ScratchTree &tree, const HelperBody &body)
      : path(tree.Root() + "/devices"),
        helper(path, 4, body),
        connection(Make(path, &clock)) {
    Expect(connection.ConnectAtStart(0).has_value());
  }

  FakeClock clock{0};
  std::string path;
  ForkedHelper helper;
  Connection connection;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// Whether `fd` is readable within `within_ms`.
bool ReadableWithin(int fd, int within_ms) {
  pollfd waiting{.fd = fd, .events = POLLIN, .revents = 0};
  return ::poll(&waiting, 1, within_ms) > 0;
}

// Reads what waits, as a client does when its socket is readable, and gives
// whether `stopping` was among it and whether the end was found.
struct Drained {
  bool stopping = false;
  bool ended = false;
};

Drained Drain(const Connection &connection) {
  Drained drained;
  drained.ended = connection.Drain([&drained](const auto &message) {
    if (message && std::holds_alternative<devices::Stopping>(*message)) {
      drained.stopping = true;
    }
    return true;
  });
  return drained;
}

// Reads until the end is found, as the loop does each time the socket is
// readable again: a helper that sends and then closes may close later.
Drained DrainUntilEnd(const Connection &connection) {
  Drained all;
  for (int reads = 0; reads < 50 && !all.ended; ++reads) {
    Expect(ReadableWithin(connection.Fd(), 2000));
    const Drained one = Drain(connection);
    all.stopping = all.stopping || one.stopping;
    all.ended = one.ended;
  }
  return all;
}

// Waits until the socket is readable, which is when the helper has done what
// the test needs of it.
void AwaitReadable(const Connection &connection) {
  Expect(ReadableWithin(connection.Fd(), 2000));
}

// The crash of a helper that has been killed, taken as the loop takes it: the
// end found by a read, the socket unwatched, the process judged a crash and its
// pidfd unwatched.
void TakeTheCrashByDrain(Connection &connection) {
  AwaitReadable(connection);
  const Drained drained = Drain(connection);
  Expect(connection.Ended(drained.stopping) == HelperChange::Kind::kEnded);
  connection.SocketUnwatched();
  Expect(connection.OnPidFd().kind == Kind::kCrashed);
  connection.PidFdUnwatched();
}

void TestTheStartConnectsGreetsAndCountsItsConnection(const ScratchTree &tree) {
  FakeClock clock(0);
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, Hello());
  Connection connection = Make(path, &clock);
  Expect(connection.Generation() == 0);
  Expect(connection.ConnectAtStart(0).has_value());
  Expect(connection.Connected());
  Expect(connection.Generation() == 1);
  Expect(connection.PidFd() >= 0);
  Expect(connection.Fd() >= 0);
  Expect(connection.TimerFd() >= 0);
}

void TestTheStartGivesUpTenSecondsAfterItsStartWithTheLastError(
    const ScratchTree &tree) {
  FakeClock clock(5000);
  Connection connection = Make(tree.Root() + "/none", &clock);
  const auto started = connection.ConnectAtStart(5000);
  Expect(FailedWith(started, ENOENT));
  // A try every 100 ms: 100 pauses between 101 tries, to 10 s after the start.
  Expect(clock.Sleeps() == 100);
  Expect(clock.NowMs() == 15000);
}

void TestALinkThatStartsLateHasOnlyWhatIsLeftOfTheTenSeconds(
    const ScratchTree &tree) {
  // The first link took 9.95 seconds of the one `started_at` they share.
  FakeClock clock(9950);
  Connection connection = Make(tree.Root() + "/none", &clock);
  const auto started = connection.ConnectAtStart(0);
  Expect(FailedWith(started, ENOENT));
  Expect(clock.Sleeps() == 0);
}

void TestAHelloNotInBy100MillisecondsIsAFailedTryAndLeavesNothingOpen(
    const ScratchTree &tree) {
  // Three tries remain of the ten seconds, each waiting its 100 ms for a
  // `hello` that never comes.
  FakeClock clock(9800);
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 8, Silent());
  Connection connection = Make(path, &clock);
  const std::size_t before = OpenDescriptorCount();
  const auto start = std::chrono::steady_clock::now();
  const auto started = connection.ConnectAtStart(0);
  const auto waited = std::chrono::steady_clock::now() - start;
  Expect(FailedWith(started, ETIMEDOUT));
  Expect(!connection.Connected());
  Expect(connection.Fd() == -1);
  Expect(connection.PidFd() == -1);
  Expect(OpenDescriptorCount() == before);
  Expect(waited >= std::chrono::milliseconds(300));
}

// A connection that ends before the `hello` is a try not made, whose error is
// `ECONNRESET`.
void TestAConnectionThatEndsBeforeTheHelloGivesTheTryEconnreset(
    const ScratchTree &tree) {
  FakeClock clock(9800);
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, ClosesEveryConnection());
  Connection connection = Make(path, &clock);
  const auto started = connection.ConnectAtStart(0);
  Expect(FailedWith(started, ECONNRESET));
  Expect(connection.Fd() == -1);
  Expect(connection.PidFd() == -1);
}

void TestAFullListenQueueIsAFailedTryAtOnce(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 1, NoAccept());
  // Fill what the queue holds.
  std::vector<HelperLink> queued;
  for (int tries = 0; tries < 3; ++tries) {
    HelperLink link(path);
    if (link.TryConnect()) {
      queued.push_back(std::move(link));
    }
  }
  FakeClock clock(9950);
  Connection connection = Make(path, &clock);
  const auto start = std::chrono::steady_clock::now();
  const auto started = connection.ConnectAtStart(0);
  const auto waited = std::chrono::steady_clock::now() - start;
  Expect(FailedWith(started, EAGAIN));
  Expect(clock.Sleeps() == 0);
  Expect(clock.NowMs() == 9950);
  // Only a guard against a connect that blocks in the kernel: the sleeps and
  // the fake time above show the try did not wait.
  Expect(waited < std::chrono::seconds(1));
}

void TestASigkillIsJudgedACrashAndTheTriesRunFiveSecondsFromIt(
    const ScratchTree &tree) {
  Started scene(tree, Hello());
  Connection &connection = scene.connection;
  FakeClock &clock = scene.clock;
  connection.Survive();
  scene.helper.Kill();
  AwaitReadable(connection);
  const Drained drained = Drain(connection);
  Expect(drained.ended);
  Expect(!drained.stopping);
  clock.Set(20000);
  Expect(connection.Ended(drained.stopping) == HelperChange::Kind::kEnded);
  // The socket is unused but open until it is unwatched.
  Expect(connection.Fd() >= 0);
  Expect(!connection.Connected());
  connection.SocketUnwatched();
  Expect(connection.Fd() == -1);
  // The process has ended: its pidfd is readable.
  Expect(connection.PidFd() >= 0);
  Expect(ReadableWithin(connection.PidFd(), 1000));
  Expect(connection.OnPidFd().kind == Kind::kCrashed);
  connection.PidFdUnwatched();
  Expect(connection.PidFd() == -1);
  // No helper listens now: each try fails, to 5 seconds from the crash.
  Reached reached = connection.OnTimer();
  Expect(reached.kind == Kind::kWaiting);
  int tries = 0;
  while (reached.kind == Kind::kWaiting && tries < 100) {
    clock.Pass(100);
    reached = connection.OnTimer();
    ++tries;
  }
  Expect(reached.kind == Kind::kGaveUp);
  Expect(reached.error == ECONNREFUSED);
  Expect(clock.NowMs() == 25000);
}

void TestAnEarlyTimerBeforeATryIsArmedForWhatIsLeftOfIt(
    const ScratchTree &tree) {
  Started scene(tree, Hello());
  Connection &connection = scene.connection;
  connection.Survive();
  scene.helper.Kill();
  // The clock is off zero, so a timer armed for the time on the clock fails.
  scene.clock.Set(20000);
  TakeTheCrashByDrain(connection);
  Expect(connection.OnTimer().kind == Kind::kWaiting);
  // A timer that fires before the next try is due is armed again for what is
  // left of the 100 ms, not for the time on the clock added to it.
  Expect(connection.OnTimer().kind == Kind::kWaiting);
  Expect(ReadableWithin(connection.TimerFd(), 1000));
}

void TestANewHelperAfterACrashIsConnectedToWithANewGeneration(
    const ScratchTree &tree) {
  FakeClock clock(0);
  const std::string path = tree.Root() + "/devices";
  {
    const ForkedHelper first(path, 4, Hello());
    Connection connection = Make(path, &clock);
    Expect(connection.ConnectAtStart(0).has_value());
    connection.Survive();
    first.Kill();
    TakeTheCrashByDrain(connection);
    const ForkedHelper second(path, 4, Hello());
    clock.Pass(100);
    Expect(connection.OnTimer().kind == Kind::kConnected);
    Expect(connection.Connected());
    Expect(connection.Generation() == 2);
    Expect(connection.PidFd() >= 0);
  }
}

void TestStoppingIsJudgedAStopAtOnce(const ScratchTree &tree) {
  Started scene(tree, HelloThenStopping());
  Connection &connection = scene.connection;
  connection.Survive();
  const Drained drained = DrainUntilEnd(connection);
  Expect(drained.stopping);
  Expect(drained.ended);
  Expect(connection.Ended(drained.stopping) == HelperChange::Kind::kStopped);
}

void TestAnEndBeforeSurviveIsAStopWhateverTheHelperDid(
    const ScratchTree &tree) {
  Started scene(tree, HelloThenExit());
  Connection &connection = scene.connection;
  scene.helper.WaitUntilEnded();
  AwaitReadable(connection);
  const Drained drained = Drain(connection);
  Expect(drained.ended);
  Expect(connection.Ended(false) == HelperChange::Kind::kStopped);
}

// A helper that closes its connection and runs on, with no `stopping`: the
// end waits a second for the process, which runs, and is a stop. The caller
// is not blocked while it waits.
void TestAHelperThatClosesAndRunsOnIsAStopAfterOneSecond(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, HelloThenClose());
  Connection connection = Make(path, nullptr);
  Expect(connection.ConnectAtStart(0).has_value());
  connection.Survive();
  AwaitReadable(connection);
  const Drained drained = Drain(connection);
  Expect(drained.ended);
  const auto start = std::chrono::steady_clock::now();
  Expect(connection.Ended(drained.stopping) == HelperChange::Kind::kEnded);
  Expect(std::chrono::steady_clock::now() - start <
         std::chrono::milliseconds(100));
  // The pidfd is not readable, the process runs; the timer fires in a second.
  Expect(!ReadableWithin(connection.PidFd(), 0));
  Expect(!ReadableWithin(connection.TimerFd(), 500));
  Expect(ReadableWithin(connection.TimerFd(), 1500));
  Expect(connection.OnTimer().kind == Kind::kStopped);
  Expect(std::chrono::steady_clock::now() - start >=
         std::chrono::milliseconds(1000));
}

void TestAnEarlyTimerWaitsOutTheRestOfTheSecond(const ScratchTree &tree) {
  Started scene(tree, HelloThenClose());
  Connection &connection = scene.connection;
  FakeClock &clock = scene.clock;
  connection.Survive();
  AwaitReadable(connection);
  const Drained drained = Drain(connection);
  Expect(connection.Ended(drained.stopping) == HelperChange::Kind::kEnded);
  clock.Set(500);
  Expect(connection.OnTimer().kind == Kind::kWaiting);
  // The timer is armed again for what is left of the second: 10 ms here, not
  // the time since the second began added to it.
  clock.Set(990);
  Expect(connection.OnTimer().kind == Kind::kWaiting);
  Expect(ReadableWithin(connection.TimerFd(), 500));
  clock.Set(1000);
  Expect(connection.OnTimer().kind == Kind::kStopped);
}

// The second ran out, but the process ended in it after all: a crash.
void TestAProcessThatEndedInTheSecondIsACrashWhenTheTimerFires(
    const ScratchTree &tree) {
  Started scene(tree, HelloThenExit());
  Connection &connection = scene.connection;
  FakeClock &clock = scene.clock;
  connection.Survive();
  scene.helper.WaitUntilEnded();
  AwaitReadable(connection);
  const Drained drained = Drain(connection);
  Expect(connection.Ended(drained.stopping) == HelperChange::Kind::kEnded);
  clock.Set(1000);
  Expect(connection.OnTimer().kind == Kind::kCrashed);
}

void TestAPidFdThatIsNotWatchedForAnUndecidedEndChangesNothing(
    const ScratchTree &tree) {
  Started scene(tree, Hello());
  Connection &connection = scene.connection;
  Expect(connection.OnPidFd().kind == Kind::kWaiting);
  Expect(connection.OnTimer().kind == Kind::kWaiting);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestTheStartConnectsGreetsAndCountsItsConnection,
       TestTheStartGivesUpTenSecondsAfterItsStartWithTheLastError,
       TestALinkThatStartsLateHasOnlyWhatIsLeftOfTheTenSeconds,
       TestAHelloNotInBy100MillisecondsIsAFailedTryAndLeavesNothingOpen,
       TestAConnectionThatEndsBeforeTheHelloGivesTheTryEconnreset,
       TestAFullListenQueueIsAFailedTryAtOnce,
       TestASigkillIsJudgedACrashAndTheTriesRunFiveSecondsFromIt,
       TestAnEarlyTimerBeforeATryIsArmedForWhatIsLeftOfIt,
       TestANewHelperAfterACrashIsConnectedToWithANewGeneration,
       TestStoppingIsJudgedAStopAtOnce,
       TestAnEndBeforeSurviveIsAStopWhateverTheHelperDid,
       TestAHelperThatClosesAndRunsOnIsAStopAfterOneSecond,
       TestAnEarlyTimerWaitsOutTheRestOfTheSecond,
       TestAProcessThatEndedInTheSecondIsACrashWhenTheTimerFires,
       TestAPidFdThatIsNotWatchedForAnUndecidedEndChangesNothing});
  return check_status();
}
