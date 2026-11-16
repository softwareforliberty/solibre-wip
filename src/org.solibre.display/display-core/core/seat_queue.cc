#include "seat_queue.h"

#include <optional>

namespace solibre::display {

std::optional<SeatPurpose> SeatQueue::Answered() {
  if (queue_.empty()) {
    return std::nullopt;
  }
  const std::optional<SeatPurpose> purpose = queue_.front();
  queue_.pop_front();
  return purpose;
}

}  // namespace solibre::display
