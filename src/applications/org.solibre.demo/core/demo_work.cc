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
  if (state_ == State::kNone) {
    return name_ + ": none";
  }
  if (state_ == State::kFinished) {
    return name_ + ": finished";
  }
  if (state_ == State::kCanceled) {
    return name_ + ": canceled";
  }
  return name_ + ": " + std::to_string(done_ * kPercent / steps_) + "%";
}

}  // namespace solibre::demo
