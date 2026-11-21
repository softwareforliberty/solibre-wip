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

#include "../../../support/check.h"
#include "../../expect.h"
#include "../../scratch_tree.h"
#include "forked_helper.h"
#include "listening_helper.h"
#include "protocol/devices.h"
#include "shared/unique_fd.h"
#include "sys/helper_link.h"
#include "sys/helper_read.h"

// The times are the spec's own, in milliseconds; the poll names come from the
// headers behind <poll.h>.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

namespace devices = solibre::display::protocol::devices;
using solibre::display::AcceptCore;
using solibre::display::Clock;
using solibre::display::DevicesInterface;
using solibre::display::ForkedHelper;
using solibre::display::Greet;
using solibre::display::HelperBody;
using solibre::display::HelperChange;
using solibre::display::HelperConnection;
using solibre::display::HelperLink;
using solibre::display::ListeningHelper;
using solibre::display::OpenDescriptorCount;
using solibre::display::Reached;
using solibre::display::RunOn;
using solibre::display::RunTreeCases;
using solibre::display::ScratchTree;
using solibre::display::StoppingPacket;
using solibre::display::UniqueFd;
using solibre::display::testing::Expect;

using Connection = HelperConnection<DevicesInterface>;
using Kind = Reached::Kind;

// A clock that a test sets, and whose sleeps pass its time at once.
class FakeClock final : public Clock {
 public:
  explicit FakeClock(double now) : now_(now) {}

  double NowMs() override { return now_; }
  void SleepMs(double milliseconds) override {
    now_ += milliseconds;
    ++sleeps_;
  }

  void Set(double now) { now_ = now; }
  void Pass(double milliseconds) { now_ += milliseconds; }
  [[nodiscard]] int Sleeps() const { return sleeps_; }

 private:
  double now_;
  int sleeps_ = 0;
};

// ---- The helpers the cases play against ----

// Greets and runs on.
HelperBody Hello() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<DevicesInterface>(connection);
    RunOn();
  };
}

// Greets, then sends `stopping`, closes the connection and runs on.
HelperBody HelloThenStopping() {
  return [](const ListeningHelper &helper) {
    UniqueFd connection = AcceptCore(helper);
    Greet<DevicesInterface>(connection);
    solibre::display::SendOutgoing(connection, StoppingPacket());
    connection.Reset();
    RunOn();
  };
}

// Greets, then closes the connection and runs on.
HelperBody HelloThenClose() {
  return [](const ListeningHelper &helper) {
    UniqueFd connection = AcceptCore(helper);
    Greet<DevicesInterface>(connection);
    connection.Reset();
    RunOn();
  };
}

// Greets, then closes the connection and ends.
HelperBody HelloThenExit() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<DevicesInterface>(connection);
  };
}

// Accepts and says nothing.
HelperBody Silent() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    RunOn();
  };
}

// Accepts every connection and closes it at once.
HelperBody ClosesEveryConnection() {
  return [](const ListeningHelper &helper) {
    while (true) {
      const UniqueFd connection = AcceptCore(helper);
    }
  };
}

// Listens and never accepts.
HelperBody NoAccept() {
  return [](const ListeningHelper & /*helper*/) { RunOn(); };
}

Connection Make(const std::string &path, Clock *clock) {
  auto connection = Connection::Create(path, clock);
  Expect(connection.has_value());
  return *std::move(connection);
}

// Whether `fd` is readable within `within_ms`.
bool ReadableWithin(int fd, int within_ms) {
  pollfd waiting{fd, POLLIN, 0};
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
  Expect(!started.has_value());
  if (!started) {
    Expect(started.error() == ENOENT);
  }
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
  Expect(!started.has_value());
  if (!started) {
    Expect(started.error() == ENOENT);
  }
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
  Expect(!started.has_value());
  if (!started) {
    Expect(started.error() == ETIMEDOUT);
  }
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
  Expect(!started.has_value());
  if (!started) {
    Expect(started.error() == ECONNRESET);
  }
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
  FakeClock clock(9900);
  Connection connection = Make(path, &clock);
  const auto start = std::chrono::steady_clock::now();
  const auto started = connection.ConnectAtStart(0);
  const auto waited = std::chrono::steady_clock::now() - start;
  Expect(!started.has_value());
  if (!started) {
    Expect(started.error() == EAGAIN);
  }
  Expect(waited < std::chrono::milliseconds(100));
}

void TestASigkillIsJudgedACrashAndTheTriesRunFiveSecondsFromIt(
    const ScratchTree &tree) {
  FakeClock clock(0);
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, Hello());
  Connection connection = Make(path, &clock);
  Expect(connection.ConnectAtStart(0).has_value());
  connection.Survive();
  helper.Kill();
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
  // A timer that fires before the next try is due is armed again for what is
  // left of the 100 ms, not for the time on the clock added to it.
  Expect(connection.OnTimer().kind == Kind::kWaiting);
  Expect(ReadableWithin(connection.TimerFd(), 1000));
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
    AwaitReadable(connection);
    const Drained drained = Drain(connection);
    Expect(connection.Ended(drained.stopping) == HelperChange::Kind::kEnded);
    connection.SocketUnwatched();
    Expect(connection.OnPidFd().kind == Kind::kCrashed);
    connection.PidFdUnwatched();
    const ForkedHelper second(path, 4, Hello());
    clock.Pass(100);
    Expect(connection.OnTimer().kind == Kind::kConnected);
    Expect(connection.Connected());
    Expect(connection.Generation() == 2);
    Expect(connection.PidFd() >= 0);
  }
}

void TestStoppingIsJudgedAStopAtOnce(const ScratchTree &tree) {
  FakeClock clock(0);
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, HelloThenStopping());
  Connection connection = Make(path, &clock);
  Expect(connection.ConnectAtStart(0).has_value());
  connection.Survive();
  const Drained drained = DrainUntilEnd(connection);
  Expect(drained.stopping);
  Expect(drained.ended);
  Expect(connection.Ended(drained.stopping) == HelperChange::Kind::kStopped);
}

void TestAnEndBeforeSurviveIsAStopWhateverTheHelperDid(
    const ScratchTree &tree) {
  FakeClock clock(0);
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, HelloThenExit());
  Connection connection = Make(path, &clock);
  Expect(connection.ConnectAtStart(0).has_value());
  helper.WaitUntilEnded();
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
  FakeClock clock(0);
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, HelloThenClose());
  Connection connection = Make(path, &clock);
  Expect(connection.ConnectAtStart(0).has_value());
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
  FakeClock clock(0);
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, HelloThenExit());
  Connection connection = Make(path, &clock);
  Expect(connection.ConnectAtStart(0).has_value());
  connection.Survive();
  helper.WaitUntilEnded();
  AwaitReadable(connection);
  const Drained drained = Drain(connection);
  Expect(connection.Ended(drained.stopping) == HelperChange::Kind::kEnded);
  clock.Set(1000);
  Expect(connection.OnTimer().kind == Kind::kCrashed);
}

void TestAPidFdThatIsNotWatchedForAnUndecidedEndChangesNothing(
    const ScratchTree &tree) {
  FakeClock clock(0);
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, Hello());
  Connection connection = Make(path, &clock);
  Expect(connection.ConnectAtStart(0).has_value());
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
       TestANewHelperAfterACrashIsConnectedToWithANewGeneration,
       TestStoppingIsJudgedAStopAtOnce,
       TestAnEndBeforeSurviveIsAStopWhateverTheHelperDid,
       TestAHelperThatClosesAndRunsOnIsAStopAfterOneSecond,
       TestAnEarlyTimerWaitsOutTheRestOfTheSecond,
       TestAProcessThatEndedInTheSecondIsACrashWhenTheTimerFires,
       TestAPidFdThatIsNotWatchedForAnUndecidedEndChangesNothing});
  return check_status();
}
