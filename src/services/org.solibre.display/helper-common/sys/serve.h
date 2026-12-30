// A helper's loop (display-core R3 and R6, seat-helper-split R3, R9, R13): one
// connection at a time, from the display's uid alone, over a `Service` that
// speaks the helper's interface. The loop knows no protocol: a service decodes
// and encodes.
#ifndef SOLIBRE_DISPLAY_HELPER_COMMON_SYS_SERVE_H_
#define SOLIBRE_DISPLAY_HELPER_COMMON_SYS_SERVE_H_

#include <sys/types.h>

#include <expected>
#include <functional>
#include <string>
#include <vector>

#include "shared/interface.h"
#include "shared/transport.h"

namespace solibre::display {

/// What a service wants done: the packets to send, in order, with descriptors
/// borrowed until the send; whether the connection ends, in which case nothing
/// is sent; whether the helper ends too, a fatal error that takes nothing back
/// (R4, R35); and the lines to print.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the loop reads.
struct Reaction {
  std::vector<Outgoing> send;
  bool end = false;
  bool fatal = false;
  std::vector<std::string> lines;

  /// The reaction that ends the connection with nothing sent.
  static Reaction Ends() {
    return {.send = {}, .end = true, .fatal = false, .lines = {}};
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// One helper's side of its connections.
class Service : public Interface {
 public:
  /// A connection was accepted: the helper speaks first.
  virtual Reaction Hello() = 0;
  /// A packet came.
  virtual Reaction Receive(Incoming &&incoming) = 0;
  /// A reaction's packets were sent (all of them), or not. It is called after
  /// every reaction that does not end the connection.
  virtual void Delivered(bool sent) { static_cast<void>(sent); }
  /// The descriptors the loop also watches.
  virtual std::vector<int> Watched() { return {}; }
  /// One of them is readable. Its packets go to the connection when one is
  /// open and nowhere otherwise.
  virtual Reaction OnWatched(int fd) {
    static_cast<void>(fd);
    return {};
  }
  /// `SIGTERM` came with a connection open: the `stopping` message.
  virtual Reaction Stopping() = 0;
  /// The connection is over, or `SIGTERM` came with none: the helper's
  /// actions for it. The lines say what failed.
  virtual std::vector<std::string> Ended() = 0;
};

using LogLine = std::function<void(const std::string &)>;

/// Why `Serve` returned other than at a stop.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the helper's `main.cc` turns into its exit.
struct ServeEnd {
  enum class Kind {
    kFailed,  // A fatal `poll` or `accept`: `error`, its line not yet printed.
    kFatal,   // A `Reaction` with `fatal` set, whose lines are printed.
  };

  Kind kind = Kind::kFailed;
  int error = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Serves `listener` until `SIGTERM` arrives on `term_fd` (`WatchStop`'s):
/// then sends `Stopping()` on the connection, if one is open, shuts it down,
/// calls `Ended()` and returns. A connection from another uid, or a second
/// one, is closed unread. A rejected packet, a failed send or the peer's end
/// calls `Ended()` and accepts again. A fatal `poll` or `accept`, and a
/// `Reaction` with `fatal` set, return their `ServeEnd` without calling
/// `Ended()`.
[[nodiscard]] std::expected<void, ServeEnd> Serve(int listener, int term_fd,
                                                  uid_t display_uid,
                                                  Service &service,
                                                  const LogLine &log);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_HELPER_COMMON_SYS_SERVE_H_
