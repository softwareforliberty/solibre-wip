#include "ping.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <string>

namespace solibre::display {

std::optional<std::uint32_t> PingWatch::AfterEvent(std::int64_t now,
                                                   bool sent_to_app) {
  if (gone_ || !sent_to_app) {
    return std::nullopt;
  }
  if (outstanding_) {
    due_ = true;
    return std::nullopt;
  }
  outstanding_ = next_++;
  since_ = now;
  taken_ = false;
  return outstanding_;
}

std::uint32_t PingWatch::TakeSerial() { return next_++; }

bool PingWatch::Awaits(std::uint32_t serial) const {
  return outstanding_ == serial;
}

void PingWatch::Taken(std::uint32_t serial) {
  if (outstanding_ == serial) {
    taken_ = true;
  }
}

std::expected<PongResult, std::string> PingWatch::Pong(std::uint32_t serial,
                                                       std::int64_t now) {
  if (!outstanding_ || !taken_ || *outstanding_ != serial) {
    return std::unexpected("pong of no ping outstanding");
  }
  PongResult result;
  result.ends_not_responding = not_responding_;
  not_responding_ = false;
  outstanding_.reset();
  taken_ = false;
  if (due_) {
    due_ = false;
    outstanding_ = next_++;
    since_ = now;
    result.ping = outstanding_;
  }
  return result;
}

bool PingWatch::OnTime(std::int64_t now) {
  const std::optional<std::int64_t> deadline = Deadline();
  if (!deadline || now < *deadline) {
    return false;
  }
  not_responding_ = true;
  return true;
}

void PingWatch::AppGone() {
  gone_ = true;
  outstanding_.reset();
  taken_ = false;
  due_ = false;
  not_responding_ = false;
}

std::optional<std::int64_t> PingWatch::Deadline() const {
  if (!outstanding_ || not_responding_) {
    return std::nullopt;
  }
  return since_ + kTimeout;
}

}  // namespace solibre::display
