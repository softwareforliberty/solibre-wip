#include "sys/engine.h"

// jscpd:ignore-start (a copy of the config library's engine on purpose: both
// are edges over the kit's sockets and each bundle keeps its own, as their
// pure cores keep their own backoff)
#include <poll.h>  // NOLINT(misc-include-cleaner): musl and glibc both have it.
#include <sys/epoll.h>
#include <sys/timerfd.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/client_session.h"
#include "core/pin_list.h"
#include "core/pin_types.h"
#include "core/wire.h"
#include "kit/clock.h"
#include "kit/seqpacket.h"
#include "kit/unique_fd.h"
// jscpd:ignore-end

namespace solibre::pinned_places {

namespace {

// jscpd:ignore-start (a copy of the config library's engine on purpose: both
// are edges over the kit's sockets and each bundle keeps its own, as their
// pure cores keep their own backoff)
// The most bytes of a message the service sends: the codec's `max-size`.
constexpr std::size_t kMostMessageBytes = 32768;

// The most epoll events one Dispatch takes at a time.
constexpr std::size_t kEventBatch = 8;

// The most bytes kept for a socket that won't take them: past it the service
// isn't reading, so the connection is dropped and the requests go again.
constexpr std::size_t kMostUnsentBytes = std::size_t{256} * 1024;

constexpr std::int64_t kNanosecondsPerSecond = 1'000'000'000;

// The milliseconds from now to `deadline`, rounded up so that less than a
// millisecond left does not spin; zero or less once it has passed.
std::int64_t MillisecondsUntil(std::chrono::steady_clock::time_point deadline) {
  using std::chrono::ceil;
  using std::chrono::milliseconds;
  return ceil<milliseconds>(deadline - std::chrono::steady_clock::now())
      .count();
}

epoll_event Interest(int fd, std::uint32_t events) {
  epoll_event event{};
  event.events = events;
  event.data.fd = fd;
  return event;
}

// Whether what a receive gave is a lost connection: nothing came or the
// service closed it. A message cut short or with a descriptor is a message
// that doesn't decode, which `DecodeService` refuses (R34).
bool Unusable(const std::expected<kit::Incoming, int> &incoming) {
  return !incoming.has_value() || incoming->closed;
}

// jscpd:ignore-end

// The bytes of the packets in `out`.
std::size_t Unsent(const std::deque<Packet> &out) {
  std::size_t bytes = 0;
  for (const Packet &packet : out) {
    bytes += packet.size();
  }
  return bytes;
}

}  // namespace

Engine::Engine(std::string_view lead, std::string socket_path)
    : session_(lead), path_(std::move(socket_path)) {}

std::unique_ptr<Engine> Engine::Open(std::string_view lead,
                                     std::string socket_path) {
  std::unique_ptr<Engine> engine(new Engine(lead, std::move(socket_path)));
  if (engine->MakeDescriptors()) {
    engine->Connect(kit::NowMs());
  } else {
    // Memory only: no descriptor, the line at once, no connection (R30).
    engine->session_.Lost(kit::NowMs(), Loss::kUnreachable);
    engine->WriteLine();
  }
  return engine;
}

bool Engine::MakeDescriptors() {
  epoll_.Reset(::epoll_create1(EPOLL_CLOEXEC));
  // CLOCK_MONOTONIC comes with <time.h>, which `kit/clock.h` includes.
  // NOLINTNEXTLINE(misc-include-cleaner)
  timer_.Reset(::timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK));
  epoll_event event = Interest(timer_.Get(), EPOLLIN);
  if (epoll_.Valid() && timer_.Valid() &&
      ::epoll_ctl(epoll_.Get(), EPOLL_CTL_ADD, timer_.Get(), &event) == 0) {
    return true;
  }
  // Whichever was made is closed again: the client has none or both.
  epoll_.Reset();
  timer_.Reset();
  return false;
}

void Engine::WriteLine() {
  // One write, so the line never mixes with another's.
  if (const std::optional<std::string> line = session_.TakeLine()) {
    static_cast<void>(::write(STDERR_FILENO, line->data(), line->size()));
  }
}

void Engine::Connect(double now_ms) {
  auto connected = kit::Connect(path_);
  if (!connected.has_value()) {
    // No service: the reconnect is due after its wait (R32).
    Drop(now_ms, Loss::kUnreachable);
    return;
  }
  socket_ = std::move(*connected);
  epoll_event event = Interest(socket_.Get(), EPOLLIN);
  static_cast<void>(
      ::epoll_ctl(epoll_.Get(), EPOLL_CTL_ADD, socket_.Get(), &event));
  writable_watched_ = false;
  session_.Connected(now_ms);
  Flush(now_ms);
}

void Engine::Drop(double now_ms, Loss loss) {
  if (socket_.Valid()) {
    static_cast<void>(
        ::epoll_ctl(epoll_.Get(), EPOLL_CTL_DEL, socket_.Get(), nullptr));
    socket_.Reset();
  }
  out_.clear();
  writable_watched_ = false;
  session_.Lost(now_ms, loss);
  WriteLine();
  Arm();
}

void Engine::WatchWritable(bool wanted) {
  if (wanted == writable_watched_) {
    return;
  }
  epoll_event event =
      Interest(socket_.Get(), wanted ? EPOLLIN | EPOLLOUT : EPOLLIN);
  static_cast<void>(
      ::epoll_ctl(epoll_.Get(), EPOLL_CTL_MOD, socket_.Get(), &event));
  writable_watched_ = wanted;
}

// jscpd:ignore-start (a copy of the config library's engine on purpose: both
// are edges over the kit's sockets and each bundle keeps its own, as their
// pure cores keep their own backoff)
void Engine::Flush(double now_ms) {
  for (Packet &packet : session_.TakeSends()) {
    out_.push_back(std::move(packet));
  }
  if (!socket_.Valid()) {
    out_.clear();
    return;
  }
  while (!out_.empty()) {
    const auto sent = kit::Send(socket_.Get(), out_.front(), std::nullopt);
    if (!sent.has_value() && sent.error() == EAGAIN) {
      break;
    }
    if (!sent.has_value()) {
      Drop(now_ms, Loss::kUnreachable);
      return;
    }
    out_.pop_front();
  }
  if (Unsent(out_) > kMostUnsentBytes) {
    Drop(now_ms, Loss::kUnreachable);
    return;
  }
  WatchWritable(!out_.empty());
}

void Engine::ReadPackets(double now_ms, std::vector<List> &changes) {
  while (socket_.Valid()) {
    auto incoming = kit::Receive(socket_.Get(), kMostMessageBytes);
    if (!incoming.has_value() && incoming.error() == EAGAIN) {
      return;
    }
    if (Unusable(incoming)) {
      Drop(now_ms, Loss::kUnreachable);
      return;
    }
    // A message that doesn't decode or fit the conversation drops the
    // connection with no line (R34).
    const auto event = DecodeService(
        incoming->bytes, incoming->had_control || incoming->truncated);
    if (!event.has_value() || !session_.Received(*event, now_ms)) {
      Drop(now_ms, Loss::kBadMessage);
      return;
    }
    if (std::optional<List> change = session_.TakeChange()) {
      changes.push_back(std::move(*change));
    }
    Flush(now_ms);
  }
}

void Engine::Arm() {
  if (!timer_.Valid()) {
    return;
  }
  itimerspec spec{};
  if (const std::optional<double> due = session_.Due()) {
    const double delay_ms = std::max(*due - kit::NowMs(), 1.0);
    const auto delay_ns =
        static_cast<std::int64_t>(delay_ms * kit::kNanosecondsPerMillisecond);
    spec.it_value.tv_sec = delay_ns / kNanosecondsPerSecond;
    spec.it_value.tv_nsec = delay_ns % kNanosecondsPerSecond;
  }
  static_cast<void>(::timerfd_settime(timer_.Get(), 0, &spec, nullptr));
}

std::expected<bool, Refusal> Engine::Request(
    const pinned_places::Request &request) {
  const double now = kit::NowMs();
  const std::expected<bool, Refusal> changed = session_.Request(request, now);
  Flush(now);
  return changed;
}

std::vector<List> Engine::Dispatch() {
  std::vector<List> changes;
  if (!epoll_.Valid()) {
    return changes;
  }
  const double now = kit::NowMs();
  std::array<epoll_event, kEventBatch> events{};
  const int ready = ::epoll_wait(epoll_.Get(), events.data(), kEventBatch, 0);
  for (const epoll_event &event :
       std::span(events).first(static_cast<std::size_t>(std::max(ready, 0)))) {
    if (event.data.fd == timer_.Get()) {
      std::uint64_t expirations = 0;
      static_cast<void>(
          ::read(timer_.Get(), &expirations, sizeof(expirations)));
    } else if (socket_.Valid() && event.data.fd == socket_.Get()) {
      ReadPackets(now, changes);
      if (socket_.Valid() && (event.events & EPOLLOUT) != 0) {
        Flush(now);
      }
    }
  }
  if (session_.WantsConnect(now)) {
    Connect(now);
  }
  Flush(now);
  Arm();
  return changes;
}

// jscpd:ignore-end

// poll.h is the header musl and glibc both have; the check wants glibc's
// <sys/poll.h>, which musl turns into a warning.
// NOLINTBEGIN(misc-include-cleaner)
bool Engine::Block(std::chrono::steady_clock::time_point deadline) {
  while (true) {
    const std::int64_t left = MillisecondsUntil(deadline);
    if (left <= 0) {
      return false;
    }
    // With no descriptor the wait is a poll of none, which runs to its time.
    pollfd wait{.fd = epoll_.Get(), .events = POLLIN, .revents = 0};
    // At most what a poll takes: a deadline far off is waited for in steps.
    const int timeout = static_cast<int>(
        std::min<std::int64_t>(left, std::numeric_limits<int>::max()));
    // A signal ends the poll with EINTR: the time left is worked out again.
    if (::poll(&wait, epoll_.Valid() ? 1 : 0, timeout) >= 0 || errno != EINTR) {
      return true;
    }
  }
}
// NOLINTEND(misc-include-cleaner)

}  // namespace solibre::pinned_places
