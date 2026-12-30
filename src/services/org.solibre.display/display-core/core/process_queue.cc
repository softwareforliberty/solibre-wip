#include "process_queue.h"

#include <optional>
#include <utility>
#include <vector>

namespace solibre::display {

bool ProcessQueue::Add(ProcessPurpose purpose, ProcessRequest request) {
  if (!claimed_) {
    held_.push_back({.purpose = purpose, .request = std::move(request)});
    return false;
  }
  sent_.push_back({.purpose = purpose, .request = std::move(request)});
  return true;
}

std::vector<const HeldRequest *> ProcessQueue::Claimed() {
  claimed_ = true;
  std::vector<const HeldRequest *> now_sent;
  while (!held_.empty()) {
    sent_.push_back(std::move(held_.front()));
    held_.pop_front();
    now_sent.push_back(&sent_.back());
  }
  return now_sent;
}

std::optional<ProcessPurpose> ProcessQueue::Answered() {
  if (sent_.empty()) {
    return std::nullopt;
  }
  const ProcessPurpose purpose = sent_.front().purpose;
  sent_.pop_front();
  return purpose;
}

void ProcessQueue::Lost() {
  claimed_ = false;
  while (!sent_.empty()) {
    held_.push_front(std::move(sent_.back()));
    sent_.pop_back();
  }
}

}  // namespace solibre::display
