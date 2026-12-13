// One try's link to a helper (R15 to R18): the socket, and a pidfd of the
// helper process that listened on it, which `SO_PEERPIDFD` gives. The socket
// and the pidfd are closed apart, since the loop watches each until it has
// unwatched it.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_HELPER_LINK_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_HELPER_LINK_H_

#include <chrono>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <utility>

#include "kit/unique_fd.h"
#include "shared/transport.h"

namespace solibre::display {

class HelperLink {
 public:
  explicit HelperLink(std::string path) : path_(std::move(path)) {}

  /// One try: a non-blocking connect to the helper's socket, then the pidfd
  /// of the process that listened on it. A helper whose listen queue is full
  /// fails the connect at once with `EAGAIN`, where a blocking one would wait
  /// until the helper accepts. The errno of a failure, which closes the
  /// socket and the pidfd before it returns. The link must be closed.
  [[nodiscard]] std::expected<void, int> TryConnect();

  [[nodiscard]] bool Connected() const { return socket_.Valid(); }
  [[nodiscard]] int Fd() const { return socket_.Get(); }
  /// The helper process's pidfd, for the loop to watch while an end is
  /// undecided; -1 when there is none.
  [[nodiscard]] int PidFd() const { return pidfd_.Get(); }

  /// Sends without waiting; `EAGAIN` when the helper's queue is full.
  [[nodiscard]] std::expected<void, int> Send(const Outgoing &packet) const;

  /// The next packet, waiting up to `within` for it: `ETIMEDOUT` when none
  /// came. Any other end is the errno, or an empty optional at end-of-file,
  /// as `Receive` gives it.
  [[nodiscard]] std::expected<std::optional<Incoming>, int> ReceiveWithin(
      std::size_t max_size, std::chrono::milliseconds within) const;

  /// The next packet that waits, without waiting: `EAGAIN` when none does. A
  /// reset peer gives `ECONNRESET` once, and the packets queued before it
  /// follow (S11).
  [[nodiscard]] std::expected<std::optional<Incoming>, int> ReceiveQueued(
      std::size_t max_size) const;

  /// Whether the helper process has ended, a zombie included. Never waits.
  [[nodiscard]] bool ProcessEnded() const;

  /// Closes the socket and keeps the pidfd, for an end whose judgement waits
  /// on the process. The caller has unwatched the socket.
  void CloseSocket() { socket_.Reset(); }
  /// Closes the pidfd, once its end is judged. The caller has unwatched it.
  void ClosePidFd() { pidfd_.Reset(); }
  /// Closes both.
  void Close() {
    CloseSocket();
    ClosePidFd();
  }

 private:
  std::string path_;
  kit::UniqueFd socket_;
  kit::UniqueFd pidfd_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_HELPER_LINK_H_
