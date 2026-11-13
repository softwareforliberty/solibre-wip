// The core's side of the seat protocol: connecting to the helper and asking
// it for devices (R9, R12, R13).
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_SEAT_CLIENT_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_SEAT_CLIENT_H_

#include <fcntl.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <string>
#include <utility>

#include "shared/interface.h"
#include "shared/unique_fd.h"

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

/// The core's connection to the seat helper. It owns the socket and the
/// descriptors it has handed out for libinput; one thread uses it at a time.
class SeatClient {
 public:
  /// Connects to the helper socket at `path`, trying again every
  /// `retry.retry_ms` for up to `retry.total_ms` while it isn't there yet
  /// (R9). The errno of the last try on a failure. `waits` is the system's
  /// clock and sleep when it is null.
  static std::expected<std::unique_ptr<SeatClient>, int> Connect(
      const std::string &path, RetryPolicy retry, Waits *waits = nullptr);

  /// A client over a connected socket.
  static std::unique_ptr<SeatClient> Adopt(UniqueFd socket);

  /// Asks the helper to open `path` with `flags` less `O_CLOEXEC`, and
  /// gives the descriptor, close-on-exec, with its handle. The reply's errno
  /// when the helper refuses; `EINVAL` or `ENAMETOOLONG`, sending nothing,
  /// for a path the protocol can't carry; `ENODEV` when the helper is lost,
  /// and `EPROTO` for a reply that isn't one.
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

  /// Looks at the socket without taking a message, for the loop's readiness
  /// on it: a hang-up, an error or a message nobody asked for sets the lost
  /// state. Gives the lost state.
  bool OnReadable();

  /// Whether the helper went away. Set by any call that found it gone.
  [[nodiscard]] bool Lost() const { return lost_; }

  /// The socket, for the loop to watch.
  [[nodiscard]] int Fd() const { return socket_.Get(); }

 private:
  explicit SeatClient(UniqueFd socket) : socket_(std::move(socket)) {}

  bool Send(const std::byte *bytes, std::size_t size);
  void GiveBack(std::uint32_t handle);

  UniqueFd socket_;
  std::map<int, std::uint32_t> restricted_;  // descriptor -> handle
  bool lost_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_SEAT_CLIENT_H_
