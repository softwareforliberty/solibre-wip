// The core's side of the `seat` interface: connecting to the helper, agreeing
// a version with it, asking it for devices (display-core R9, R12, R13) and
// to start and signal processes, and handing the loop each answer with what
// it was asked for and each process that ended (scene-workers R5, R8, R16,
// R18, R20).
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_SEAT_CLIENT_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_SEAT_CLIENT_H_

#include <fcntl.h>

#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/seat_queue.h"
#include "protocol/seat.h"
#include "shared/interface.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"
#include "sys/helper_requests.h"

namespace solibre::display {

/// The flags of a device the core reads and writes, as `Open` takes them.
inline constexpr int kOpenReadWrite = O_RDWR;

/// How `Connect` waits for a helper that isn't there yet.
struct RetryPolicy {
  int retry_ms = 0;  // The pause between two tries.
  int total_ms = 0;  // The most time to keep trying for.
};

/// The clock and the waiting `Connect` uses, which a test replaces.
class Waits : public Interface {
 public:
  /// The time, in milliseconds from any fixed start.
  virtual double NowMs() = 0;
  virtual void SleepMs(int milliseconds) = 0;
};

/// A device the helper opened for us: its descriptor, which is close-on-exec,
/// and the handle that gives it back. Move-only; the caller owns it and gives
/// it back with `SeatClient::Close`.
struct SeatDevice {
  UniqueFd fd;
  std::uint32_t handle = 0;
};

/// The helper's `reply` to a request of the loop's, with what the request was
/// for.
struct SeatAnswer {
  SeatPurpose purpose;
  protocol::seat::Reply reply;
};

/// What the helper told the loop: an answer, or that a process ended.
using SeatEvent = std::variant<SeatAnswer, protocol::seat::Ended>;

/// The core's connection to the seat helper. It owns the socket and the
/// descriptors it has handed out for libinput; one thread uses it at a time.
/// The helper answers each request, in the order they were sent, with one
/// `reply` (or `opened` for an `open`), and `ended` may come between them.
/// A request of the loop's is tagged with its purpose and its answer is kept
/// as an event; libinput's `open` and `close` wait for their own reply, and
/// keep the events that arrive before it.
class SeatClient final : public HelperRequests {
 public:
  /// Connects to the helper socket at `path`, trying again every
  /// `retry.retry_ms` for up to `retry.total_ms` while it isn't there yet
  /// (R9), or its connection ends before the helper's `hello` arrives (a
  /// helper that is ending, R16). The helper speaks first: the client agrees
  /// a version with its `hello` (R5) and answers with its own. The errno of
  /// the last try on a failure, `EPROTO` for one that ended or disagreed at
  /// the handshake. `waits` is the system's clock and sleep when it is null.
  static std::expected<std::unique_ptr<SeatClient>, int> Connect(
      const std::string &path, RetryPolicy retry, Waits *waits = nullptr);

  /// A client over a connected socket whose handshake is done.
  static std::unique_ptr<SeatClient> Adopt(UniqueFd socket);

  /// Asks the helper to open `path` with `flags` less `O_CLOEXEC`, and
  /// gives the descriptor, close-on-exec, with its handle. The reply's errno
  /// when the helper refuses; `EINVAL` or `ENAMETOOLONG`, sending nothing,
  /// for a path the protocol can't carry; `ENODEV` when the helper is lost,
  /// and `EPROTO` for an answer that isn't one the codec accepts or that
  /// `open` can't be answered with, which loses the helper.
  std::expected<SeatDevice, int> Open(const std::string &path, int flags);

  /// Gives a device back: tells the helper, waits for its reply and closes
  /// the descriptor, which it closes in any case.
  void Close(SeatDevice device);

  /// `Open` and `Close` for libinput's `open_restricted` and
  /// `close_restricted` alone, which know the descriptor and not the handle,
  /// kept in a map that holds only those. `CloseRestricted` closes a
  /// descriptor it doesn't know without telling the helper.
  std::expected<int, int> OpenRestricted(const std::string &path, int flags);
  void CloseRestricted(int fd);

  std::expected<void, int> StartWorker(const SeatPurpose &purpose, UniqueFd app,
                                       UniqueFd channel) override;
  std::expected<void, int> Signal(
      const SeatPurpose &purpose,
      const protocol::seat::Signal &signal) override;
  std::expected<void, int> StartApp(const SeatPurpose &purpose,
                                    const std::string &title) override;

  /// Takes every message that waits on the socket, without waiting for more,
  /// for the loop's readiness on it: each `reply` and `ended` becomes an
  /// event. A hang-up, an error, a message the decoder refuses or one
  /// nobody asked for sets the lost state. Gives the lost state.
  bool OnReadable();

  /// The events kept so far, in the order they came, which the loop takes
  /// after reading the socket and after every input dispatch.
  [[nodiscard]] std::vector<SeatEvent> TakeEvents();

  /// Whether the helper went away. Set by any call that found it gone.
  [[nodiscard]] bool Lost() const { return lost_; }

  /// The socket, for the loop to watch.
  [[nodiscard]] int Fd() const { return socket_.Get(); }

 private:
  explicit SeatClient(UniqueFd socket) : socket_(std::move(socket)) {}

  /// Sends a packet without waiting: `ENODEV` when the helper was lost
  /// already, `EINVAL` for a message the encoder refused, and the errno of a
  /// send that failed, which sets the lost state.
  std::expected<void, int> Transmit(
      const std::expected<Outgoing, EncodeError> &packet);
  /// Sends a request and notes what it is for, `purpose` being empty for
  /// libinput's, whose answer its caller waits for.
  std::expected<void, int> Request(
      const std::expected<Outgoing, EncodeError> &packet,
      std::optional<SeatPurpose> purpose);
  /// Takes the helper's next message, waiting for it: `ENODEV` when the helper
  /// is gone and `EPROTO` for a message the decoder rejects, either of which
  /// sets the lost state.
  std::expected<protocol::seat::FromHelper, int> Read();
  /// Takes messages until the answer to libinput's request, keeping the
  /// events before it; `EPROTO` for one nobody asked for.
  std::expected<protocol::seat::FromHelper, int> AwaitOwnAnswer();
  /// Keeps an `ended`, or the answer to a request of the loop's, as an event.
  /// Gives back the answer to libinput's request, which is for the caller
  /// that waits for it. A message nobody asked for sets the lost state.
  std::optional<protocol::seat::FromHelper> Sort(
      protocol::seat::FromHelper message);
  /// R5, from the client's side: `ENODEV` for a helper that ended before its
  /// `hello`, `EPROTO` for one that disagrees.
  std::expected<void, int> Handshake();
  void GiveBack(std::uint32_t handle);

  UniqueFd socket_;
  std::map<int, std::uint32_t> restricted_;  // descriptor -> handle
  SeatQueue queue_;
  std::vector<SeatEvent> events_;
  bool lost_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_SEAT_CLIENT_H_
