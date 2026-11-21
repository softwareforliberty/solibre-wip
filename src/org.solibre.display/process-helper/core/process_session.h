// One connection of the process helper, as a protocol: the `hello` exchange,
// `claim` first and once (R10), the dispatch of each request to `Processes`,
// the `ended`s, the gate of a started process opened after its `ok` is sent
// (R12), and the sweep when the connection ends (R9, R13). Pure: it gives the
// messages to send and the lines to print, and the system edge carries them
// out.
#ifndef SOLIBRE_DISPLAY_PROCESS_HELPER_CORE_PROCESS_SESSION_H_
#define SOLIBRE_DISPLAY_PROCESS_HELPER_CORE_PROCESS_SESSION_H_

#include <cstdint>
#include <optional>
#include <variant>

#include "core/processes.h"
#include "helper-common/core/step.h"
#include "protocol/processes.h"

namespace solibre::display {

/// A message for the core.
using ProcessMessage =
    std::variant<protocol::processes::Hello, protocol::processes::Reply,
                 protocol::processes::Ended, protocol::processes::Stopping>;

class ProcessSession {
 public:
  explicit ProcessSession(ProcessOps &ops);

  /// The helper speaks first: its `hello`.
  [[nodiscard]] static Step<ProcessMessage> Begin();

  /// The first message must be `hello` with a version in common, and the
  /// first request after it `claim`, once (R10); any other order, a second
  /// `hello` or a pid listed twice ends the connection.
  [[nodiscard]] Step<ProcessMessage> Receive(
      protocol::processes::FromCore &&message);

  /// A child was reaped: its `ended` when this connection holds it.
  [[nodiscard]] Step<ProcessMessage> Reaped(std::int32_t pid,
                                            protocol::processes::EndedHow how,
                                            std::int32_t value);

  /// The claimed processes that ended: `ended` with how `gone` and value 0
  /// for each this connection holds (R11).
  [[nodiscard]] Step<ProcessMessage> GoneClaims();

  /// `SIGTERM` came: the `stopping` message. `Finish` then sweeps even if no
  /// claim arrived (R13).
  [[nodiscard]] Step<ProcessMessage> Stopping();

  /// The reply was sent, or not: the gate of the process it started opens, or
  /// closes unwritten (R12).
  void Delivered(bool sent);

  /// The connection ended, or the helper was told to stop: closes a gate that
  /// still waits, and sweeps once the claim has arrived or after `Stopping()`
  /// (R9, R13).
  [[nodiscard]] Step<ProcessMessage> Finish();

 private:
  [[nodiscard]] Step<ProcessMessage> Dispatch(
      protocol::processes::FromCore &&message);
  [[nodiscard]] Step<ProcessMessage> Answer(
      protocol::processes::FromCore &&message);
  [[nodiscard]] Step<ProcessMessage> Claim(
      const protocol::processes::Claim &request);

  ProcessOps *ops_;
  Processes processes_;
  bool greeted_ = false;
  bool claimed_ = false;
  bool stopping_ = false;
  bool ended_ = false;
  std::optional<std::int32_t> waiting_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_PROCESS_HELPER_CORE_PROCESS_SESSION_H_
