// What each request to the seat helper is for, in the order they were sent
// (R18, R20, display-core R3): the helper answers in order, so a reply is
// matched to the oldest request not yet answered. Its own header, so the
// seat client never includes the model. Pure. The purposes are the process
// queue's, until the seat helper is removed (seat-helper-split).
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SEAT_QUEUE_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SEAT_QUEUE_H_

#include <cstddef>
#include <deque>
#include <optional>

#include "process_queue.h"

namespace solibre::display {

using SeatPurpose = ProcessPurpose;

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
