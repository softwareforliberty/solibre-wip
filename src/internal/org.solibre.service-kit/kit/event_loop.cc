// The event loop's system calls.
#include "kit/event_loop.h"

// sigemptyset, sigaddset and sigprocmask are POSIX, not in <csignal>.
#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <sys/epoll.h>
#include <sys/signalfd.h>
#include <sys/timerfd.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <utility>

#include "kit/clock.h"
#include "kit/unique_fd.h"

namespace solibre::kit {

namespace {

constexpr int kBatch = 16;
// The least delay: a zero `it_value` would disarm the timer.
constexpr double kLeastDelayMs = 1.0;
constexpr std::int64_t kNanosecondsPerSecond = 1'000'000'000;

sigset_t TerminationSet() {
  sigset_t terminate;
  sigemptyset(&terminate);
  sigaddset(&terminate, SIGTERM);
  return terminate;
}

}  // namespace

std::expected<void, int> BlockTermination() {
  const sigset_t terminate = TerminationSet();
  if (::sigprocmask(SIG_BLOCK, &terminate, nullptr) != 0) {
    return std::unexpected(errno);
  }
  return {};
}

std::expected<std::unique_ptr<EventLoop>, int> EventLoop::Create() {
  if (auto blocked = BlockTermination(); !blocked.has_value()) {
    return std::unexpected(blocked.error());
  }
  const sigset_t terminate = TerminationSet();
  UniqueFd epoll(::epoll_create1(EPOLL_CLOEXEC));
  if (!epoll.Valid()) {
    return std::unexpected(errno);
  }
  UniqueFd signals(::signalfd(-1, &terminate, SFD_CLOEXEC | SFD_NONBLOCK));
  if (!signals.Valid()) {
    return std::unexpected(errno);
  }
  // CLOCK_MONOTONIC comes with <time.h>, which `kit/clock.h` includes.
  // NOLINTNEXTLINE(misc-include-cleaner)
  UniqueFd timer(::timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK));
  if (!timer.Valid()) {
    return std::unexpected(errno);
  }
  std::unique_ptr<EventLoop> loop(
      new EventLoop(std::move(epoll), std::move(signals), std::move(timer)));
  EventLoop *const raw = loop.get();
  if (auto watched = raw->Watch(raw->signals_.Get(),
                                [raw](std::uint32_t) { raw->OnSignal(); });
      !watched.has_value()) {
    return std::unexpected(watched.error());
  }
  if (auto watched = raw->Watch(raw->timer_.Get(),
                                [raw](std::uint32_t) { raw->OnTimerReady(); });
      !watched.has_value()) {
    return std::unexpected(watched.error());
  }
  return loop;
}

std::expected<void, int> EventLoop::Watch(int fd, Handler handler) {
  epoll_event event{};
  event.events = EPOLLIN;
  event.data.fd = fd;
  if (::epoll_ctl(epoll_.Get(), EPOLL_CTL_ADD, fd, &event) != 0) {
    return std::unexpected(errno);
  }
  handlers_[fd] = std::make_shared<const Handler>(std::move(handler));
  return {};
}

void EventLoop::Unwatch(int fd) {
  ::epoll_ctl(epoll_.Get(), EPOLL_CTL_DEL, fd, nullptr);
  handlers_.erase(fd);
}

void EventLoop::SetWritable(int fd, bool writable) {
  epoll_event event{};
  event.events = writable ? (EPOLLIN | EPOLLOUT) : EPOLLIN;
  event.data.fd = fd;
  ::epoll_ctl(epoll_.Get(), EPOLL_CTL_MOD, fd, &event);
}

void EventLoop::ArmTimer(double at_ms) {
  const double delay_ms = std::max(at_ms - NowMs(), kLeastDelayMs);
  const auto delay_ns =
      static_cast<std::int64_t>(delay_ms * kNanosecondsPerMillisecond);
  itimerspec spec{};
  spec.it_value.tv_sec = delay_ns / kNanosecondsPerSecond;
  spec.it_value.tv_nsec = delay_ns % kNanosecondsPerSecond;
  ::timerfd_settime(timer_.Get(), 0, &spec, nullptr);
}

void EventLoop::DisarmTimer() {
  const itimerspec off{};
  ::timerfd_settime(timer_.Get(), 0, &off, nullptr);
}

void EventLoop::OnSignal() {
  signalfd_siginfo info{};
  // Taking the signal off the queue, so that no later loop sees it again.
  static_cast<void>(::read(signals_.Get(), &info, sizeof(info)));
  Stop(0);
}

void EventLoop::OnTimerReady() {
  std::uint64_t expirations = 0;
  if (::read(timer_.Get(), &expirations, sizeof(expirations)) ==
          static_cast<ssize_t>(sizeof(expirations)) &&
      timer_handler_) {
    timer_handler_();
  }
}

int EventLoop::Run() {
  while (!stopped_) {
    std::array<epoll_event, kBatch> events{};
    const int count = ::epoll_wait(epoll_.Get(), events.data(), kBatch, -1);
    // A wait that failed, such as one a signal interrupted, gives no events.
    const auto ready =
        std::span(events).first(static_cast<std::size_t>(std::max(count, 0)));
    for (const epoll_event &event : ready) {
      if (stopped_) {
        break;
      }
      const auto found = handlers_.find(event.data.fd);
      if (found != handlers_.end()) {
        // Held for the call, so the handler may unwatch its own descriptor.
        const std::shared_ptr<const Handler> handler = found->second;
        (*handler)(event.events);
      }
    }
  }
  return status_;
}

}  // namespace solibre::kit
