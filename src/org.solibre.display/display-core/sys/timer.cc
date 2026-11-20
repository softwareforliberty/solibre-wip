#include "sys/timer.h"

#include <sys/timerfd.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <ctime>
#include <expected>
#include <utility>

#include "shared/unique_fd.h"

// The clock's name comes from the headers behind <sys/timerfd.h>.
// NOLINTBEGIN(misc-include-cleaner)
namespace solibre::display {

namespace {

constexpr double kMillisPerSecond = 1000;
constexpr std::int64_t kNanosPerMilli = 1000000;

}  // namespace

std::expected<Timer, int> Timer::Create() {
  UniqueFd fd(::timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK));
  if (!fd.Valid()) {
    return std::unexpected(errno);
  }
  return Timer(std::move(fd));
}

void Timer::Arm(double milliseconds) const {
  const double wait = std::max(milliseconds, 1.0);
  itimerspec spec{};
  spec.it_value.tv_sec = static_cast<time_t>(wait / kMillisPerSecond);
  const double rest =
      wait - static_cast<double>(spec.it_value.tv_sec) * kMillisPerSecond;
  spec.it_value.tv_nsec = static_cast<std::int64_t>(rest * kNanosPerMilli);
  // A relative time on a descriptor of ours cannot fail.
  static_cast<void>(::timerfd_settime(fd_.Get(), 0, &spec, nullptr));
}

void Timer::Disarm() const {
  const itimerspec spec{};
  static_cast<void>(::timerfd_settime(fd_.Get(), 0, &spec, nullptr));
}

void Timer::Clear() const {
  std::uint64_t expirations = 0;
  // A timer that has not fired has nothing to read, which is not an error.
  static_cast<void>(::read(fd_.Get(), &expirations, sizeof expirations));
}

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
