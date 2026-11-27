// The toolkit's connection to the scene worker, for sending (toolkit-demo R55):
// one packet for each message over a `SOCK_SEQPACKET` socket, waiting with
// `poll` while the socket is full. It holds no rule of the loop.
#ifndef SOLIBRE_TOOLKIT_SYS_SOCKET_TRANSPORT_H_
#define SOLIBRE_TOOLKIT_SYS_SOCKET_TRANSPORT_H_

#include <string>

#include "core/ports.h"

namespace solibre::toolkit::detail {

class SocketTransport final : public Transport {
 public:
  /// A transport over `socket`, which the caller keeps open as long as this
  /// lives.
  explicit SocketTransport(int socket) : socket_(socket) {}

  /// Encodes the message and sends it as one packet, with the descriptor of
  /// `pixels` when it is a `set-surface`. While the socket is full the
  /// calling thread waits, so the app's thread is the one that waits and the
  /// worker, which never waits on its app, cannot deadlock with it. False
  /// when the message cannot be encoded or the connection has failed, and
  /// `Failure` says which.
  [[nodiscard]] bool Send(const Message &message,
                          const SealedPixels *pixels) override;
  [[nodiscard]] std::string Failure() const override { return failure_; }

 private:
  int socket_;
  std::string failure_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_SYS_SOCKET_TRANSPORT_H_
