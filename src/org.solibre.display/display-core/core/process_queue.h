// The requests the core has for the process helper, in the order they were
// made (R19, R20; scene-workers R18, R20): each is held until the helper's
// claim is answered, then sent, and kept with its descriptors until its
// reply, so that a connection that ends first can have it sent again. The
// helper answers in order, so a reply goes to the oldest request sent. Its
// own header, so the process client never includes the model. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_PROCESS_QUEUE_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_PROCESS_QUEUE_H_

#include <cstddef>
#include <deque>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "kit/unique_fd.h"
#include "protocol/processes.h"
#include "windows.h"

namespace solibre::display {

/// The helper was asked to start this worker (scene-workers R18).
struct StartsWorker {
  WorkerId worker = 0;
};

/// The helper was asked to start the app of this startup entry
/// (scene-workers R20; toolkit-demo R5).
struct StartsApp {
  std::size_t entry = 0;
};

/// The helper was asked to signal this worker (scene-workers R41, R45).
struct SignalsWorker {
  WorkerId worker = 0;
};

using ProcessPurpose = std::variant<StartsWorker, StartsApp, SignalsWorker>;

/// `start-worker`'s descriptors, which stay until the reply.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the process client sends.
struct StartWorkerRequest {
  kit::UniqueFd app;
  kit::UniqueFd channel;
};

struct StartAppRequest {
  std::string title;
  protocol::processes::AppProgram program =
      protocol::processes::AppProgram::kTestClient;
};

using ProcessRequest = std::variant<StartWorkerRequest, StartAppRequest,
                                    protocol::processes::Signal>;

/// A request with what it is for.
struct HeldRequest {
  ProcessPurpose purpose;
  ProcessRequest request;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class ProcessQueue {
 public:
  /// Keeps a request, and says whether to send it now: it is held, and not
  /// sent, until the claim's reply has arrived. A request that is to be sent
  /// is `Newest()`.
  [[nodiscard]] bool Add(ProcessPurpose purpose, ProcessRequest request);

  /// The request `Add` last gave to send.
  [[nodiscard]] const HeldRequest &Newest() const { return sent_.back(); }

  /// A connection was made: every request is held until `Claimed()`.
  void Connected() { claimed_ = false; }

  /// The claim's reply arrived: every held request, in order, now sent.
  [[nodiscard]] std::vector<const HeldRequest *> Claimed();

  /// The oldest request sent is answered: its purpose, whose descriptors are
  /// closed; empty when none waits.
  [[nodiscard]] std::optional<ProcessPurpose> Answered();

  /// How many requests wait for their answers.
  [[nodiscard]] std::size_t Waiting() const { return sent_.size(); }

  /// The connection ended: every request sent and not answered goes back in
  /// front of the held ones, in order (R19).
  void Lost();

 private:
  std::deque<HeldRequest> held_;
  std::deque<HeldRequest> sent_;
  bool claimed_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_PROCESS_QUEUE_H_
