// The one sender to the core (R6, R33): a send that finds the channel full
// waits for it, and a channel that ends is marked lost and later sends are
// dropped, so the loop can tell `Worker` once the handler has returned.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_CORE_CHANNEL_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_CORE_CHANNEL_H_

#include "kit/unique_fd.h"
#include "shared/transport.h"

namespace solibre::display {

class CoreChannel {
 public:
  /// Takes the next channel (the first, or an accepted reconnect), which ends
  /// any loss.
  void Use(kit::UniqueFd channel);

  /// The channel's descriptor to read and to watch, or -1 with none.
  [[nodiscard]] int Fd() const { return fd_.Get(); }

  /// Whether there is a channel that has not been lost.
  [[nodiscard]] bool Valid() const { return fd_.Valid() && !lost_; }

  /// Whether the channel ended, which stays true until the next `Use`.
  [[nodiscard]] bool Lost() const { return lost_; }

  /// Sends one packet, waiting with `ppoll` on this channel alone while it is
  /// full (R6). A channel that ends before or during the send is marked lost;
  /// a lost channel, or none, drops the packet.
  void Send(const Outgoing &outgoing);

  /// Sends one packet without waiting: false only when the channel is
  /// full. A channel that ends before or during the send is marked lost
  /// and a lost channel, or none, drops the packet, as `Send` does, which
  /// the sender has nothing to wait for and so is true.
  [[nodiscard]] bool TrySend(const Outgoing &outgoing);

  /// Marks the channel lost, as a read that found it ended does.
  void MarkLost() { lost_ = true; }

  /// Closes a lost channel's descriptor, once: true when it did. The caller
  /// stops watching the descriptor first.
  bool TakeLost();

 private:
  kit::UniqueFd fd_;
  bool lost_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_CORE_CHANNEL_H_
