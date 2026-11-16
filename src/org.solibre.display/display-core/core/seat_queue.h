// What each request to the seat helper is for, in the order they were sent
// (R18, R20, display-core R3): the helper answers in order, so a reply is
// matched to the oldest request not yet answered. Its own header, so the
// seat client never includes the model. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SEAT_QUEUE_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SEAT_QUEUE_H_

#include <cstddef>
#include <deque>
#include <optional>
#include <variant>

#include "windows.h"

namespace solibre::display {

/// The helper was asked to start this worker (R18).
struct StartsWorker {
  WorkerId worker = 0;
};

/// The helper was asked to start the test client of this startup entry (R20).
struct StartsTestClient {
  std::size_t entry = 0;
};

/// The helper was asked to signal this worker (R41, R45).
struct SignalsWorker {
  WorkerId worker = 0;
};

using SeatPurpose = std::variant<StartsWorker, StartsTestClient, SignalsWorker>;

class SeatQueue {
 public:
  /// A request was sent: its purpose, or none for libinput's `open` and
  /// `close`, whose replies the seat client takes itself.
  void Sent(std::optional<SeatPurpose> purpose) { queue_.push_back(purpose); }

  /// The oldest request is answered: its purpose, which is empty for one sent
  /// with none, and also when no request is waiting (`Waiting` tells apart).
  [[nodiscard]] std::optional<SeatPurpose> Answered();

  /// How many requests wait for their answers.
  [[nodiscard]] std::size_t Waiting() const { return queue_.size(); }

 private:
  std::deque<std::optional<SeatPurpose>> queue_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SEAT_QUEUE_H_
