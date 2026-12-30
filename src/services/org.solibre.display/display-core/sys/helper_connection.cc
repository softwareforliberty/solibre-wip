#include "sys/helper_connection.h"

#include <cerrno>
#include <chrono>
#include <expected>
#include <optional>
#include <ratio>
#include <string>
#include <thread>
#include <utility>

#include "core/helper_state.h"
#include "kit/clock.h"
#include "sys/timer.h"

namespace solibre::display {

namespace {

// The real clock, and the real sleep.
class RealClock final : public Clock {
 public:
  double NowMs() override { return solibre::kit::NowMs(); }
  void SleepMs(double milliseconds) override {
    std::this_thread::sleep_for(
        std::chrono::duration<double, std::milli>(milliseconds));
  }
};

}  // namespace

Clock &SystemClock() {
  static RealClock clock;
  return clock;
}

HelperConnectionBase::HelperConnectionBase(std::string path, Greeter greet,
                                           Timer timer, Clock &clock)
    : link_(std::move(path)),
      greet_(std::move(greet)),
      timer_(std::move(timer)),
      clock_(&clock) {}

std::expected<void, int> HelperConnectionBase::Try(const Greeter &confirm) {
  if (const auto connected = link_.TryConnect(); !connected) {
    return connected;
  }
  auto greeted = greet_(link_);
  if (greeted && confirm) {
    greeted = confirm(link_);
  }
  if (!greeted) {
    link_.Close();
    return greeted;
  }
  state_.Connected();
  ended_ = false;
  ++generation_;
  return {};
}

std::expected<void, int> HelperConnectionBase::ConnectAtStart(
    double started_at, const Greeter &confirm) {
  state_.Start(started_at);
  while (true) {
    const auto tried = Try(confirm);
    if (tried) {
      return tried;
    }
    const double now = clock_->NowMs();
    const std::optional<int> gave_up =
        tried.error() == EPROTO ? std::optional<int>(EPROTO)
                                : state_.TryFailed(now, tried.error());
    if (gave_up) {
      return std::unexpected(*gave_up);
    }
    clock_->SleepMs(MsUntilNextTry(now));
  }
}

HelperChange::Kind HelperConnectionBase::Ended(bool stopping) {
  ended_ = true;
  if (state_.Ended(stopping, clock_->NowMs()) == HelperState::EndedAs::kStop) {
    return HelperChange::Kind::kStopped;
  }
  timer_.Arm(HelperState::kUndecidedMs);
  return HelperChange::Kind::kEnded;
}

double HelperConnectionBase::MsUntilNextTry(double now) const {
  return state_.NextTry().value_or(now) - now;
}

void HelperConnectionBase::ArmNextTry() {
  timer_.Arm(MsUntilNextTry(clock_->NowMs()));
}

Reached HelperConnectionBase::OnPidFd() {
  if (!state_.UndecidedUntil()) {
    return {};
  }
  static_cast<void>(state_.Judged(true, clock_->NowMs()));
  ArmNextTry();
  return {.kind = Reached::Kind::kCrashed, .error = 0};
}

Reached HelperConnectionBase::Failed(int error) {
  const double now = clock_->NowMs();
  if (error == EPROTO) {
    return {.kind = Reached::Kind::kGaveUp, .error = error};
  }
  if (const auto gave_up = state_.TryFailed(now, error)) {
    return {.kind = Reached::Kind::kGaveUp, .error = *gave_up};
  }
  timer_.Arm(MsUntilNextTry(now));
  return {};
}

Reached HelperConnectionBase::OnTimer() {
  timer_.Clear();
  const double now = clock_->NowMs();
  if (const auto until = state_.UndecidedUntil()) {
    if (now < *until) {
      timer_.Arm(*until - now);
      return {};
    }
    // The second ran out: a process that has ended in it is a crash.
    if (state_.Judged(link_.ProcessEnded(), now) == HelperEnd::kStop) {
      return {.kind = Reached::Kind::kStopped, .error = 0};
    }
    ArmNextTry();
    return {.kind = Reached::Kind::kCrashed, .error = 0};
  }
  const std::optional<double> next = state_.NextTry();
  if (!next) {
    return {};
  }
  if (now < *next) {
    timer_.Arm(*next - now);
    return {};
  }
  const auto tried = Try({});
  return tried ? Reached{.kind = Reached::Kind::kConnected, .error = 0}
               : Failed(tried.error());
}

}  // namespace solibre::display
