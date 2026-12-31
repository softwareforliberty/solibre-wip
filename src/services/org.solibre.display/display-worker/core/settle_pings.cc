#include "settle_pings.h"

#include <algorithm>
#include <cstdint>

namespace solibre::display {

bool SettlePings::Full() const { return pings_.size() >= kMaxSettlePings; }

void SettlePings::Cover() {
  if (!pings_.empty()) {
    ++pings_.back().covered;
  }
}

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
  // A held ping then covers only the settles of the core now connected.
  for (Ping &ping : pings_) {
    ping.covered = 0;
  }
}

SettlePings::Result SettlePings::Answer(std::uint32_t serial) {
  if (pings_.empty() || pings_.front().serial != serial ||
      !pings_.front().taken) {
    return {};
  }
  const Ping answered = pings_.front();
  pings_.pop_front();
  return {.kind = answered.covered == 0 ? Answered::kOrphan : Answered::kSettle,
          .covered = answered.covered};
}

void SettlePings::Clear() { pings_.clear(); }

}  // namespace solibre::display
