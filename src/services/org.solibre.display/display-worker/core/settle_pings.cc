#include "settle_pings.h"

#include <algorithm>
#include <cstdint>

namespace solibre::display {

void SettlePings::Add(std::uint32_t serial, bool taken) {
  pings_.push_back(Ping{.serial = serial, .taken = taken});
}

void SettlePings::Taken(std::uint32_t serial) {
  const auto found = std::ranges::find(pings_, serial, &Ping::serial);
  if (found != pings_.end()) {
    found->taken = true;
  }
}

void SettlePings::Orphan() {
  for (Ping &ping : pings_) {
    ping.orphan = true;
  }
}

SettlePings::Answered SettlePings::Answer(std::uint32_t serial) {
  if (pings_.empty() || pings_.front().serial != serial ||
      !pings_.front().taken) {
    return Answered::kNone;
  }
  const bool orphan = pings_.front().orphan;
  pings_.pop_front();
  return orphan ? Answered::kOrphan : Answered::kSettle;
}

void SettlePings::Clear() { pings_.clear(); }

}  // namespace solibre::display
