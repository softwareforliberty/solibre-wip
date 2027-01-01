// The steps of the demo's pretend work, and its caption.
#include "demo_work.h"

#include <string>

namespace solibre::demo {

namespace {

constexpr int kPercent = 100;

}  // namespace

void DemoWork::Tick() {
  if (state_ == State::kRunning && ++done_ == steps_) {
    state_ = State::kFinished;
  }
}

std::string DemoWork::Caption() const {
  switch (state_) {
    case State::kNone:
      return name_ + ": none";
    case State::kFinished:
      return name_ + ": finished";
    case State::kCanceled:
      return name_ + ": canceled";
    case State::kRunning:
      break;
  }
  return name_ + ": " + std::to_string(done_ * kPercent / steps_) + "%";
}

}  // namespace solibre::demo
