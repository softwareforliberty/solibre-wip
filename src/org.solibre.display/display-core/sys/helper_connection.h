// One link to a helper (R15 to R17): the socket, the helper's pidfd, the
// judgement of how a connection ended, the tries to connect again and the
// timer that paces both. A `HelperConnection<Iface>` is what each of the
// core's two clients composes; it gives them the reads of `helper_read.h` for
// their interface and `display.cc` the descriptors to watch.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_HELPER_CONNECTION_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_HELPER_CONNECTION_H_

#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "core/helper_state.h"
#include "shared/interface.h"
#include "sys/helper_link.h"
#include "sys/helper_read.h"
#include "sys/timer.h"

namespace solibre::display {

/// What a client has seen of its helper's connection, which it keeps until
/// `display.cc` takes it (R16, R17): the first one found.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the composition turns into its line and exit.
struct HelperChange {
  /// `kEnded`: the connection ended with no `stopping`, and its judgement
  /// waits on the helper process, which the loop watches for a second.
  enum class Kind { kNone, kEnded, kStopped, kProtocolError };

  Kind kind = Kind::kNone;
  std::string problem;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The clock a start's tries read and the pause between them, which a test
/// replaces.
class Clock : public Interface {
 public:
  /// The time, in milliseconds from any fixed start.
  virtual double NowMs() = 0;
  virtual void SleepMs(double milliseconds) = 0;
};

/// The system's clock and sleep.
[[nodiscard]] Clock &SystemClock();

/// What `OnPidFd` and `OnTimer` made of what they were woken for.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the composition turns into its action.
struct Reached {
  enum class Kind {
    kWaiting,    // Nothing yet.
    kCrashed,    // The undecided end was a crash; the tries begin.
    kStopped,    // The undecided end was a stop.
    kConnected,  // A try connected.
    kGaveUp,     // The time ran out: `error` is the last try's.
  };

  Kind kind = Kind::kWaiting;
  int error = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The part of a connection that does not depend on its interface.
class HelperConnectionBase {
 public:
  /// The greeting of a try, run over the link once it is connected: its
  /// errno is the try's.
  using Greeter = std::function<std::expected<void, int>(const HelperLink &)>;

  /// R15: tries every 100 ms, a fixed step, each a connect and the greeting
  /// and then `confirm` when there is one, until 10 seconds after
  /// `started_at`, so a link that starts late has only what is left. The last
  /// try's errno when the time runs out, or at once for `EPROTO`, a greeting
  /// or confirmation that broke the interface's rules.
  [[nodiscard]] std::expected<void, int> ConnectAtStart(
      double started_at, const Greeter &confirm = {});

  /// After this a crash is survived (R16); before it, any end is a stop.
  void Survive() { state_.Survive(); }

  /// Whether a connection is up: a socket that ended is not, though it stays
  /// open until `SocketUnwatched`.
  [[nodiscard]] bool Connected() const { return !ended_ && link_.Connected(); }
  [[nodiscard]] std::expected<void, int> Send(const Outgoing &packet) const {
    return link_.Send(packet);
  }

  /// The connection ended, and the client has read everything that arrived:
  /// `kStopped`, or `kEnded` when its judgement waits on the helper process,
  /// which starts the second the timer measures.
  [[nodiscard]] HelperChange::Kind Ended(bool stopping);

  /// The helper process's pidfd turned readable: the undecided end is a crash
  /// (`kCrashed`), and the first try is due. Nothing otherwise.
  [[nodiscard]] Reached OnPidFd();

  /// The timer fired: the second of an undecided end ran out (a stop, or a
  /// crash when the process has ended after all), or a try is due.
  [[nodiscard]] Reached OnTimer();

  /// The connection's number, which changes at each connect.
  [[nodiscard]] std::uint64_t Generation() const { return generation_; }

  /// The descriptors the loop watches. `PidFd` is -1 when there is none.
  [[nodiscard]] int Fd() const { return link_.Fd(); }
  [[nodiscard]] int PidFd() const { return link_.PidFd(); }
  [[nodiscard]] int TimerFd() const { return timer_.Fd(); }

  /// An ended socket or a judged pidfd stays open, unused, until the loop has
  /// unwatched it and calls one of these (`EventLoop::Watch`'s contract).
  void SocketUnwatched() { link_.CloseSocket(); }
  void PidFdUnwatched() { link_.ClosePidFd(); }

 protected:
  HelperConnectionBase(std::string path, Greeter greet, Timer timer,
                       Clock &clock);

  [[nodiscard]] const HelperLink &Link() const { return link_; }

 private:
  /// One try: connects, greets and confirms, closing everything on a failure.
  [[nodiscard]] std::expected<void, int> Try(const Greeter &confirm);
  /// A try that failed with `error`: the outcome, and the timer set for the
  /// next.
  [[nodiscard]] Reached Failed(int error);
  /// How long from `now` until the next try is due, or 0 when none is waiting.
  [[nodiscard]] double MsUntilNextTry(double now) const;
  /// The first try after a crash is due now.
  void ArmNextTry();

  HelperLink link_;
  Greeter greet_;
  Timer timer_;
  Clock *clock_;
  HelperState state_;
  std::uint64_t generation_ = 0;
  bool ended_ = false;
};

template <HelperInterface Iface>
class HelperConnection final : public HelperConnectionBase {
 public:
  /// A connection to the helper's socket at `path`, not yet connected. The
  /// errno when its timer cannot be made. `clock` is the system's when null.
  [[nodiscard]] static std::expected<HelperConnection, int> Create(
      std::string path, Clock *clock = nullptr) {
    auto timer = Timer::Create();
    if (!timer) {
      return std::unexpected(timer.error());
    }
    return HelperConnection(std::move(path), *std::move(timer),
                            clock != nullptr ? *clock : SystemClock());
  }

  /// The client that `make` builds around a connection to `path`, or the
  /// errno when the connection's timer cannot be made. `make` returns the
  /// client as the client's own code does, since its constructor is private,
  /// which `std::make_unique` cannot reach.
  template <typename Client, typename Make>
  [[nodiscard]] static std::expected<std::unique_ptr<Client>, int> CreateClient(
      std::string path, Clock *clock, Make make) {
    auto connection = Create(std::move(path), clock);
    if (!connection) {
      return std::unexpected(connection.error());
    }
    return make(*std::move(connection));
  }

  /// The next message, waiting up to `within` for it.
  [[nodiscard]] std::expected<typename Iface::FromHelper, ReadFailure> Read(
      std::chrono::milliseconds within) const {
    return ReadFrom<Iface>(Link(), within);
  }

  /// Every message that waits, drained as `DrainFrom` does; whether the end
  /// was found.
  template <typename Handler>
  [[nodiscard]] bool Drain(Handler handle) const {
    return DrainFrom<Iface>(Link(), std::move(handle));
  }

 private:
  HelperConnection(std::string path, Timer timer, Clock &clock)
      : HelperConnectionBase(
            std::move(path),
            [](const HelperLink &link) {
              return Greet<Iface>(link, kHelloWait);
            },
            std::move(timer), clock) {}

  /// R15's wait for a helper's `hello`.
  static constexpr std::chrono::milliseconds kHelloWait{100};
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_HELPER_CONNECTION_H_
