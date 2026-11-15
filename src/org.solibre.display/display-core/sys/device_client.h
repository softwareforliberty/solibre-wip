// The core's side of the `devices` interface: asking the device helper for
// devices and giving them back (display-core R12, R13; seat-helper-split
// R16, R18), over a `HelperConnection` that outlives the helper. libinput's
// callbacks need their answer at once, so each call waits for its reply, at
// most 250 ms.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_DEVICE_CLIENT_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_DEVICE_CLIENT_H_

#include <fcntl.h>

#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "kit/unique_fd.h"
#include "protocol/devices.h"
#include "shared/transport.h"
#include "sys/helper_connection.h"
#include "sys/helper_read.h"
#include "sys/pending_change.h"

namespace solibre::display {

/// The flags of a device the core reads and writes, as `Open` takes them.
inline constexpr int kOpenReadWrite = O_RDWR;

/// A device the helper opened for us: its descriptor, which is close-on-exec,
/// the handle that gives it back, and the number of the connection that
/// opened it (R18). Move-only; the caller owns it and gives it back with
/// `DeviceClient::Close`.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the caller holds.
struct DeviceHandle {
  kit::UniqueFd fd;
  std::uint32_t handle = 0;
  std::uint64_t generation = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class DeviceClient {
 public:
  /// A client of the device helper's socket at `path`, not yet connected.
  /// The errno when its timer cannot be made. `clock` is the system's when
  /// null.
  [[nodiscard]] static std::expected<std::unique_ptr<DeviceClient>, int> Create(
      std::string path, Clock *clock = nullptr);

  /// R15: connects within 10 seconds of `started_at`. The last try's errno
  /// when the time runs out; `EPROTO` at once for a `hello` that agrees no
  /// version, which is also a protocol error for `TakeChange` (R16).
  [[nodiscard]] std::expected<void, int> ConnectAtStart(double started_at);

  /// Asks the helper to open `path` with `flags` less `O_CLOEXEC`, and gives
  /// the descriptor, close-on-exec, with its handle. The reply's errno when
  /// the helper refuses; `EINVAL` or `ENAMETOOLONG`, sending nothing, for a
  /// path the protocol can't carry; `ENODEV` with no connection, and for an
  /// `open` whose reply hadn't arrived when the connection ended; `ETIMEDOUT`
  /// for a reply not in by 250 ms, and `EPROTO` for one the codec rejects or
  /// that `open` can't be answered with. The last two are protocol errors
  /// (R16), which `TakeChange` gives.
  [[nodiscard]] std::expected<DeviceHandle, int> Open(const std::string &path,
                                                      int flags);

  /// Gives a device back: tells the helper, waits for its reply and closes the
  /// descriptor, which it closes in any case. A device an older connection
  /// opened is closed locally and the helper is not told (R18).
  void Close(DeviceHandle device);

  /// `Open` and `Close` for libinput's `open_restricted` and
  /// `close_restricted` alone, which know the descriptor and not the handle,
  /// kept in a map that holds only those. `CloseRestricted` closes a
  /// descriptor it doesn't know without telling the helper.
  [[nodiscard]] std::expected<int, int> OpenRestricted(const std::string &path,
                                                       int flags);
  void CloseRestricted(int fd);

  /// Takes every message that waits on the socket, without waiting for more,
  /// for the loop's readiness on it: a `stopping` is noted, and a message
  /// nobody asked for, or one the decoder refuses, is a protocol error. The
  /// end of the connection is found here too.
  void OnReadable();

  /// The change found since the last call, and none after it (R16, R17): the
  /// first of a stop, an end whose judgement waits on the process, and a
  /// protocol error.
  [[nodiscard]] HelperChange TakeChange() { return pending_.Take(); }

  /// R16: after the screen is held, a crash is survived.
  void Survive() { connection_.Survive(); }

  /// The descriptors the loop watches, and what it does with them.
  [[nodiscard]] int Fd() const { return connection_.Fd(); }
  [[nodiscard]] int TimerFd() const { return connection_.TimerFd(); }
  [[nodiscard]] int PidFd() const { return connection_.PidFd(); }
  [[nodiscard]] Reached OnPidFd() { return connection_.OnPidFd(); }
  [[nodiscard]] Reached OnTimer() { return connection_.OnTimer(); }
  void SocketUnwatched() { connection_.SocketUnwatched(); }
  void PidFdUnwatched() { connection_.PidFdUnwatched(); }

  /// The connection's number.
  [[nodiscard]] std::uint64_t Generation() const {
    return connection_.Generation();
  }

 private:
  using Connection = HelperConnection<DevicesInterface>;

  explicit DeviceClient(Connection connection)
      : connection_(std::move(connection)) {}

  /// Sends `message`, which was encoded; `ENODEV` with no connection, and the
  /// errno of a send that failed, which finds the end.
  [[nodiscard]] std::expected<void, int> Transmit(
      const std::expected<Outgoing, EncodeError> &packet);
  /// The helper's answer to a request: a message, waiting at most 250 ms.
  /// Every other outcome is a failure whose change is noted: `ENODEV` for an
  /// end, `ETIMEDOUT` for no reply, `EPROTO` for a rejected packet.
  [[nodiscard]] std::expected<protocol::devices::FromHelper, int> AwaitAnswer();
  /// Drains what waits and notes what it found: `stopping`, the end (given,
  /// or found by the drain) and the first problem (given, or a message nobody
  /// asked for). When `answer` is not null, the first other message is its
  /// answer, which a reset that came first had queued behind it.
  void Drain(bool ended, std::string problem,
             std::optional<protocol::devices::FromHelper> *answer = nullptr);
  void GiveBack(std::uint32_t handle);

  Connection connection_;
  PendingChange pending_;
  std::map<int, std::pair<std::uint32_t, std::uint64_t>> restricted_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_DEVICE_CLIENT_H_
