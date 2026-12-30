#include "settle_pings.h"

#include <cstdint>

namespace solibre::display {

void SettlePings::Add(std::uint32_t serial, bool taken) {
  pings_.push_back(Ping{.serial = serial, .taken = taken});
}

void SettlePings::Taken(std::uint32_t serial) {
  for (Ping &ping : pings_) {
    if (ping.serial == serial) {
      ping.taken = true;
    }
  }
}

bool SettlePings::Answer(std::uint32_t serial) {
  if (pings_.empty() || pings_.front().serial != serial ||
      !pings_.front().taken) {
    return false;
  }
  pings_.pop_front();
  return true;
}

void SettlePings::Clear() { pings_.clear(); }

}  // namespace solibre::display
