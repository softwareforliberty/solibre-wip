// The client library's edge: the socket, the timer and the `epoll` around a
// `ClientSession` (R30 to R35). The one thread that uses a `Pins` runs it, and
// it never blocks but in `Block`.
#ifndef SOLIBRE_PINNED_PLACES_SYS_ENGINE_H_
#define SOLIBRE_PINNED_PLACES_SYS_ENGINE_H_

#include <chrono>
#include <cstddef>
#include <deque>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/client_session.h"
#include "core/pin_list.h"
#include "core/pin_types.h"
#include "core/wire.h"
#include "kit/unique_fd.h"

namespace solibre::pinned_places {

/// The client's connection to the service (R26 to R35): the socket, the
/// reconnects with their waits, and the packets in and out, over a
/// `ClientSession`.
class Engine {
 public:
  /// Makes the descriptors and tries the first connection without waiting.
  /// When the `epoll` or the timer can't be made the engine lives in memory:
  /// no descriptor, R32's line written at once, and no connection ever (R30).
  /// `socket_path` is the service's socket.
  static std::unique_ptr<Engine> Open(std::string_view lead,
                                      std::string socket_path);

  /// Closes the connection without waiting (R35).
  ~Engine() = default;
  Engine(const Engine &) = delete;
  Engine &operator=(const Engine &) = delete;
  Engine(Engine &&) = delete;
  Engine &operator=(Engine &&) = delete;

  /// R28: applies `request` to the list shown and sends it.
  [[nodiscard]] std::expected<bool, Refusal> Request(
      const pinned_places::Request &request);

  [[nodiscard]] const List &Pinned() const { return session_.Pinned(); }

  /// Does the work that is due without blocking (R30), and gives the lists
  /// that `Pinned()` changed to other than by a request, in order (R29).
  [[nodiscard]] std::vector<List> Dispatch();

  /// Waits for the descriptor to be readable or `deadline` to pass, on a poll
  /// that a signal doesn't end early (R31); false once the deadline has
  /// passed.
  [[nodiscard]] bool Block(std::chrono::steady_clock::time_point deadline);

  /// The descriptor that is readable while `Dispatch` has work, or -1.
  [[nodiscard]] int EventFd() const { return epoll_.Get(); }

  [[nodiscard]] bool Synced() const { return session_.Synced(); }

 private:
  Engine(std::string_view lead, std::string socket_path);

  [[nodiscard]] bool MakeDescriptors();
  void WriteLine();
  void Connect(double now_ms);
  void Drop(double now_ms, Loss loss);
  void Flush(double now_ms);
  void WatchWritable(bool wanted);
  /// Reads every packet waiting, adding the changes they bring to `changes`.
  void ReadPackets(double now_ms, std::vector<List> &changes);
  void Arm();

  ClientSession session_;
  std::string path_;
  kit::UniqueFd socket_;
  kit::UniqueFd timer_;
  kit::UniqueFd epoll_;
  /// Packets the socket didn't take yet.
  std::deque<Packet> out_;
  bool writable_watched_ = false;
};

}  // namespace solibre::pinned_places

#endif  // SOLIBRE_PINNED_PLACES_SYS_ENGINE_H_
