#include "service/core/outbox.h"

#include <utility>

#include "core/wire.h"

namespace solibre::pinned_places::service {

void Outbox::PushAnswer(Packet packet) {
  bytes_ += packet.size();
  ++answers_;
  held_.push_back({.packet = std::move(packet), .changed = false});
}

void Outbox::PushChanged(Packet packet) {
  // A held `changed` at the back follows the last held answer.
  if (!held_.empty() && held_.back().changed) {
    bytes_ -= held_.back().packet.size();
    held_.pop_back();
  }
  bytes_ += packet.size();
  held_.push_back({.packet = std::move(packet), .changed = true});
}

const Packet *Outbox::Front() const {
  return held_.empty() ? nullptr : &held_.front().packet;
}

void Outbox::Pop() {
  if (held_.empty()) {
    return;
  }
  bytes_ -= held_.front().packet.size();
  if (!held_.front().changed) {
    --answers_;
  }
  held_.pop_front();
}

bool Outbox::Overfull() const {
  return answers_ > kMostAnswers || bytes_ > kMostBytes;
}

void Outbox::Clear() {
  held_.clear();
  answers_ = 0;
  bytes_ = 0;
}

}  // namespace solibre::pinned_places::service
