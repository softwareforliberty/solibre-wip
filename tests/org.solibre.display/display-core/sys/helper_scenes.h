// What the tests of the core's helper connection and its two clients share:
// the helper bodies that greet and then do one thing, the clock that a test
// sets, and the steps a client's test takes to read what a helper said. The
// clients differ in their interface (`Iface`) and in their requests, and the
// templates take the interface and the client as parameters.
#ifndef SOLIBRE_DISPLAY_TESTS_HELPER_SCENES_H_
#define SOLIBRE_DISPLAY_TESTS_HELPER_SCENES_H_

#include <cstddef>

#include "../../../support/cxx/expect.h"
#include "forked_helper.h"
#include "kit/clock.h"
#include "kit/unique_fd.h"
#include "listening_helper.h"
#include "shared/transport.h"
#include "sys/helper_connection.h"
#include "sys/helper_read.h"

namespace solibre::display {

/// The helper that accepts the core, greets it as `Iface` and then does
/// `then` with the connection. A body that returns ends the process.
template <typename Iface, typename Then>
HelperBody GreetsThen(Then then) {
  return [then](const ListeningHelper &helper) {
    // `then` may take the connection non-const, to close it.
    // NOLINTNEXTLINE(misc-const-correctness)
    kit::UniqueFd connection = AcceptCore(helper);
    Greet<Iface>(connection);
    then(connection);
  };
}

/// As `GreetsThen`, and runs on after `then` until it is killed.
template <typename Iface, typename Then>
HelperBody GreetsThenRunsOn(Then then) {
  return GreetsThen<Iface>([then](kit::UniqueFd &connection) {
    then(connection);
    RunOn();
  });
}

/// A packet no decoder accepts.
inline Outgoing Garbage() {
  constexpr unsigned char kNoDecoderTakesIt = 0xff;
  Outgoing garbage;
  garbage.bytes = {static_cast<std::byte>(kNoDecoderTakesIt)};
  return garbage;
}

/// A clock that a test sets, and whose sleeps pass its time at once.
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

/// How long a test waits for a helper's socket to be readable.
inline constexpr int kReadableWaitMillis = 2000;

/// Reads what the helper said, as the loop does when the socket is readable,
/// and gives the change the client found; waits for the socket first.
template <typename Client>
HelperChange ReadsWhatWaits(Client &client) {
  solibre::testing::Expect(PollReadable(client.Fd(), kReadableWaitMillis));
  client.OnReadable();
  return client.TakeChange();
}

/// As `ReadsWhatWaits`, again until a change is found, at most `reads` times:
/// two messages of a helper may come in two reads.
template <typename Client>
HelperChange ReadsUntilAChange(Client &client, int reads) {
  HelperChange change;
  for (int read = 0; read < reads && change.kind == HelperChange::Kind::kNone;
       ++read) {
    change = ReadsWhatWaits(client);
  }
  return change;
}

/// Expects that `change` is a protocol error that says what it was.
inline void ExpectProtocolError(const HelperChange &change) {
  solibre::testing::Expect(change.kind == HelperChange::Kind::kProtocolError);
  solibre::testing::Expect(!change.problem.empty());
}

/// Expects that a client whose helper sends a reply after `stopping` finds a
/// protocol error: `stopping` is the last message a helper sends.
template <typename Client>
void ExpectAMessageAfterStoppingIsAProtocolError(Client &client) {
  // The two messages may come in two reads.
  const HelperChange change = ReadsUntilAChange(client, 20);
  solibre::testing::Expect(change.kind == HelperChange::Kind::kProtocolError);
  solibre::testing::Expect(change.problem == "a message after stopping");
}

/// The crash of a connected client's helper, taken as the loop takes it: the
/// end found by a read, the socket unwatched, the process judged a crash and
/// its pidfd unwatched. The client then waits for its next try.
template <typename Client>
void TakeTheCrash(Client &client) {
  solibre::testing::Expect(ReadsWhatWaits(client).kind ==
                           HelperChange::Kind::kEnded);
  client.SocketUnwatched();
  solibre::testing::Expect(client.OnPidFd().kind == Reached::Kind::kCrashed);
  client.PidFdUnwatched();
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_HELPER_SCENES_H_
