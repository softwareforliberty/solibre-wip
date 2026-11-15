// One connection of the helper, as a protocol: the `hello` exchange, the
// dispatch of each request to the devices or the processes, the `ended`s, and
// R13's ordered actions when the connection ends or the helper is told to
// stop. Pure: it gives the messages to send and the lines to print, and the
// system edge carries them out.
#ifndef SOLIBRE_DISPLAY_SEAT_HELPER_CORE_SEAT_SESSION_H_
#define SOLIBRE_DISPLAY_SEAT_HELPER_CORE_SEAT_SESSION_H_

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "connection.h"
#include "processes.h"
#include "protocol/seat.h"

namespace solibre::display {

/// A message for the core, an `opened` with its descriptor borrowed from the
/// device port until its take-back.
using HelperMessage =
    std::variant<protocol::seat::Hello, protocol::seat::Reply,
                 protocol::seat::OpenedOut, protocol::seat::Ended>;

/// What the edge does next: the messages to send, in order; whether the
/// connection ends (display-core R6), in which case nothing is sent; and the
/// lines to print.
struct Step {
  std::vector<HelperMessage> send;
  bool end = false;
  std::vector<std::string> lines;
};

/// The reason text for an errno, which the edge gives (`strerror`).
using ErrorText = std::string (*)(int error);

class SeatSession {
 public:
  SeatSession(DeviceOps &devices, ProcessOps &processes,
              std::string_view devices_folder, ErrorText reason);

  /// The helper speaks first (R5): its `hello`.
  [[nodiscard]] static Step Begin();

  /// Each takes a message the core sent. The first must be `hello`, and the
  /// versions must overlap (R5); any other first message, a second `hello`
  /// or no common version ends the connection. The rest give the reply, or
  /// `opened` for an `open` that is granted.
  [[nodiscard]] Step Receive(protocol::seat::FromCore &&message);

  /// A process was reaped: its `ended` when this connection started it (R12).
  [[nodiscard]] Step Reaped(std::int32_t pid, protocol::seat::EndedHow how,
                            std::int32_t value);

  /// The connection ended, or the helper was told to stop, whether or not a
  /// connection was open (R13): ends the display processes, then takes every
  /// device back. The lines say what remains and each take-back that failed.
  [[nodiscard]] Step Finish();

 private:
  [[nodiscard]] Step Dispatch(protocol::seat::FromCore &&message);
  [[nodiscard]] Step Answer(const Handled &handled);
  [[nodiscard]] std::string TakeBackLine(const TakeBackFailure &failure) const;

  Connection devices_;
  Processes processes_;
  ProcessOps *process_ops_;
  ErrorText reason_;
  bool greeted_ = false;
  bool ended_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_CORE_SEAT_SESSION_H_
