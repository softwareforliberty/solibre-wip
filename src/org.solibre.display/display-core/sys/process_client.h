// The core's side of the `processes` interface: asking the process helper to
// start and signal workers and test clients, holding each request until the
// helper's claim is answered and until its own reply, and handing the loop
// each answer with what it was asked for and each process that ended
// (seat-helper-split R15, R16, R19, R21; scene-workers R18, R20), over a
// `HelperConnection` that outlives the helper.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_PROCESS_CLIENT_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_PROCESS_CLIENT_H_

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/process_queue.h"
#include "kit/unique_fd.h"
#include "protocol/processes.h"
#include "shared/transport.h"
#include "sys/helper_connection.h"
#include "sys/helper_read.h"
#include "sys/pending_change.h"
#include "sys/process_requests.h"

namespace solibre::display {

/// The helper's `reply` to a request of the loop's, with what the request was
/// for.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the loop reads.
struct ProcessAnswer {
  ProcessPurpose purpose;
  protocol::processes::Reply reply;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What the helper told the loop: an answer, or that a process ended.
using ProcessEvent = std::variant<ProcessAnswer, protocol::processes::Ended>;

class ProcessClient final : public ProcessRequests {
 public:
  /// A client of the process helper's socket at `path`, not yet connected.
  /// The errno when its timer cannot be made. `clock` is the system's when
  /// null.
  [[nodiscard]] static std::expected<std::unique_ptr<ProcessClient>, int>
  Create(std::string path, Clock *clock = nullptr);

  /// R15 and R21: connects within 10 seconds of `started_at`, sends a `claim`
  /// with no pids and waits for its reply, each try ending before the reply
  /// being a try not made and tried again. A reply not in by then is
  /// `ETIMEDOUT`; a reply other than `ok`, or a message the decoder rejects,
  /// is `EPROTO` at once.
  [[nodiscard]] std::expected<void, int> StartAtStart(double started_at);

  /// On a connection that was made after the start (R19): sends `claim` with
  /// the pids the core holds. The reply is read in the loop, and every
  /// request waits until it arrives.
  void Claim(const protocol::processes::Claim &claim);

  void StartWorker(const ProcessPurpose &purpose, kit::UniqueFd app,
                   kit::UniqueFd channel) override;
  void Signal(const ProcessPurpose &purpose,
              const protocol::processes::Signal &signal) override;
  [[nodiscard]] std::expected<void, int> StartTestClient(
      const ProcessPurpose &purpose, const std::string &title) override;
  [[nodiscard]] std::expected<void, int> StartBundle(
      const ProcessPurpose &purpose, protocol::processes::BundleRoot root,
      const std::string &folder, const std::string &entry,
      kit::UniqueFd app) override;
  void StartDesktop(const ProcessPurpose &purpose, kit::UniqueFd app) override;

  /// Takes every message that waits on the socket, without waiting for more,
  /// for the loop's readiness on it: the claim's reply sends the requests
  /// held, each `reply` and `ended` becomes an event, `stopping` is noted,
  /// and a message nobody asked for or one the decoder refuses is a protocol
  /// error. The end of the connection is found here too.
  void OnReadable();

  /// The events kept so far, in the order they came, which the loop takes
  /// after reading the socket.
  [[nodiscard]] std::vector<ProcessEvent> TakeEvents() {
    return std::exchange(events_, {});
  }

  /// The change found since the last call, and none after it (R16, R17).
  [[nodiscard]] HelperChange TakeChange() { return pending_.Take(); }

  /// A crash is survived from now (R16).
  void Survive() { connection_.Survive(); }

  /// The descriptors the loop watches, and what it does with them. On a new
  /// connection (`kConnected`) the client holds every request until the
  /// reply to `Claim` (R19).
  [[nodiscard]] int Fd() const { return connection_.Fd(); }
  [[nodiscard]] int TimerFd() const { return connection_.TimerFd(); }
  [[nodiscard]] int PidFd() const { return connection_.PidFd(); }
  [[nodiscard]] Reached OnPidFd() { return connection_.OnPidFd(); }
  [[nodiscard]] Reached OnTimer();
  void SocketUnwatched() { connection_.SocketUnwatched(); }
  void PidFdUnwatched() { connection_.PidFdUnwatched(); }

 private:
  using Connection = HelperConnection<ProcessesInterface>;

  ProcessClient(Connection connection, Clock &clock)
      : connection_(std::move(connection)), clock_(&clock) {}

  /// Sends a request of the queue, and gives whether it went.
  [[nodiscard]] bool Send(const HeldRequest &held);
  /// Sends the request `Add` last said to send; a send that fails finds the
  /// end.
  void SendNewest();
  /// Reads what waits and notes what it found, as the device client does:
  /// `stopping`, the end, the first problem and each event. The requests sent
  /// and not answered are held again when the end is found. Gives whether the
  /// claim was answered `ok`, which releases the requests held.
  [[nodiscard]] bool Read(bool ended, std::string problem);
  /// What one message of a read is: the first problem is kept, `stopping` is
  /// noted, and a reply or an `ended` is an event of the loop's. Gives whether
  /// to go on reading.
  [[nodiscard]] bool OnMessage(
      std::expected<protocol::processes::FromHelper, DecodeError> message,
      std::string &problem, bool &claim_answered);
  void OnReply(const protocol::processes::Reply &reply, std::string &problem,
               bool &claim_answered);
  void OnEnded(const protocol::processes::Ended &ended, std::string &problem);
  /// `Read`, then the requests the claim's reply releases are sent, in order.
  void Drain(bool ended, std::string problem);

  Connection connection_;
  Clock *clock_;
  PendingChange pending_;
  ProcessQueue queue_;
  std::vector<ProcessEvent> events_;
  bool awaiting_claim_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_PROCESS_CLIENT_H_
