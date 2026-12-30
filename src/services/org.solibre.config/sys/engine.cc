#include "engine.h"

#include <poll.h>  // NOLINT(misc-include-cleaner): musl and glibc both have it.
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/timerfd.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "config.h"
#include "core/client.h"
#include "core/names.h"
#include "core/protocol.h"
#include "core/schema.h"
#include "core/types.h"
#include "kit/clock.h"
#include "kit/seqpacket.h"
#include "kit/unique_fd.h"

namespace solibre::config {

namespace {

// How long Open waits for the config's values (R5), in milliseconds.
constexpr double kOpenWaitMs = 1000;

// The most epoll events one Dispatch takes at a time.
constexpr std::size_t kEventBatch = 8;

// The most bytes kept for a socket that won't take them (R16, R17).
constexpr std::size_t kMaxUnsent = std::size_t{256} * 1024;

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

// Whether what a receive gave is a lost connection, whatever the message:
// nothing came, it was cut short, or it carried a descriptor.
bool Unusable(const std::expected<kit::Incoming, int> &incoming) {
  return !incoming.has_value() || incoming->closed || incoming->truncated ||
         incoming->had_control;
}

}  // namespace

SessionOptions SessionOptionsOf(const Options &options) {
  return SessionOptions{.scope = options.scope,
                        .app = std::string(options.app),
                        .name = std::string(options.name),
                        .autosave = options.autosave};
}

Engine::Engine(SchemaTree tree, SessionOptions options, std::string socket_path)
    : session_(std::move(tree), std::move(options)),
      path_(std::move(socket_path)) {}

std::expected<std::unique_ptr<Engine>, Error> Engine::Open(
    const SchemaTree &tree, const Options &options,
    const std::string &socket_path) {
  if (!IsAppId(options.app)) {
    return std::unexpected(Error{.refusal = Refusal::kInvalidName,
                                 .message = "the app id breaks its rule"});
  }
  if (!IsConfigName(options.name)) {
    return std::unexpected(Error{.refusal = Refusal::kInvalidName,
                                 .message = "the config name breaks its rule"});
  }
  std::unique_ptr<Engine> engine(
      new Engine(tree, SessionOptionsOf(options), socket_path));
  if (!engine->MakeDescriptors()) {
    return std::unexpected(
        Error{.refusal = Refusal::kLimit,
              .message = "no descriptor for the event loop"});
  }
  engine->Connect(kit::NowMs());
  engine->WaitForOpen();
  const OpenResult outcome = engine->session_.OpenOutcome();
  if (outcome.state == OpenState::kFailed) {
    return std::unexpected(outcome.error);
  }
  return engine;
}

Engine::~Engine() {
  session_.Closing(kit::NowMs());
  QueueSends();
  while (socket_.Valid() && !out_.empty() &&
         kit::Send(socket_.Get(), out_.front(), std::nullopt).has_value()) {
    out_.pop_front();
  }
  DiscardUnread();
}

void Engine::DiscardUnread() {
  if (!socket_.Valid()) {
    return;
  }
  // A socket closed with a message still unread resets the connection, and
  // the service then loses what it hasn't read of ours (R12). Nothing more may
  // arrive once reading is shut, and what has is read away.
  static_cast<void>(::shutdown(socket_.Get(), SHUT_RD));
  while (true) {
    const auto incoming = kit::Receive(socket_.Get(), kMaxMessageBytes);
    if (!incoming.has_value() || incoming->closed) {
      return;
    }
  }
}

bool Engine::MakeDescriptors() {
  epoll_.Reset(::epoll_create1(EPOLL_CLOEXEC));
  // CLOCK_MONOTONIC comes with <time.h>, which `kit/clock.h` includes.
  // NOLINTNEXTLINE(misc-include-cleaner)
  timer_.Reset(::timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK));
  if (!epoll_.Valid() || !timer_.Valid()) {
    return false;
  }
  epoll_event event = Interest(timer_.Get(), EPOLLIN);
  return ::epoll_ctl(epoll_.Get(), EPOLL_CTL_ADD, timer_.Get(), &event) == 0;
}

void Engine::Connect(double now_ms) {
  auto connected = kit::Connect(path_);
  if (!connected.has_value()) {
    // No service, or no socket to ask one with: the reconnect is due (R16).
    session_.Lost(now_ms);
    Arm();
    return;
  }
  socket_ = std::move(*connected);
  epoll_event event = Interest(socket_.Get(), EPOLLIN);
  ::epoll_ctl(epoll_.Get(), EPOLL_CTL_ADD, socket_.Get(), &event);
  writable_watched_ = false;
  session_.Connected(now_ms);
  Flush(now_ms);
}

void Engine::Drop(double now_ms) {
  if (socket_.Valid()) {
    ::epoll_ctl(epoll_.Get(), EPOLL_CTL_DEL, socket_.Get(), nullptr);
    socket_.Reset();
  }
  out_.clear();
  writable_watched_ = false;
  session_.Lost(now_ms);
}

void Engine::QueueSends() {
  for (const ClientMessage &message : session_.TakeSends()) {
    out_.push_back(Encode(message));
  }
}

std::size_t Engine::Unsent() const {
  std::size_t bytes = 0;
  for (const std::vector<std::byte> &message : out_) {
    bytes += message.size();
  }
  return bytes;
}

void Engine::WatchWritable(bool wanted) {
  if (wanted == writable_watched_) {
    return;
  }
  epoll_event event =
      Interest(socket_.Get(), wanted ? EPOLLIN | EPOLLOUT : EPOLLIN);
  ::epoll_ctl(epoll_.Get(), EPOLL_CTL_MOD, socket_.Get(), &event);
  writable_watched_ = wanted;
}

void Engine::Flush(double now_ms) {
  QueueSends();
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
      Drop(now_ms);
      return;
    }
    out_.pop_front();
  }
  if (Unsent() > kMaxUnsent) {
    // The service isn't reading: the connection is dropped, and the merged
    // Edits go again on the next one (R16, R17).
    Drop(now_ms);
    return;
  }
  WatchWritable(!out_.empty());
}

bool Engine::Take(const std::vector<std::byte> &bytes, double now_ms) {
  const auto message = DecodeService(bytes);
  return message.has_value() && session_.Received(*message, now_ms);
}

bool Engine::ReadMessages(double now_ms, bool until_open_ends) {
  while (socket_.Valid()) {
    auto incoming = kit::Receive(socket_.Get(), kMaxMessageBytes);
    if (!incoming.has_value() && incoming.error() == EAGAIN) {
      return true;
    }
    // A message that can't be read, decoded or fitted to the schema is a lost
    // connection, with no line (R16).
    if (Unusable(incoming) || !Take(incoming->bytes, now_ms)) {
      Drop(now_ms);
      return false;
    }
    Flush(now_ms);
    if (session_.Stopped() ||
        session_.OpenOutcome().state == OpenState::kFailed) {
      return false;
    }
    if (until_open_ends &&
        session_.OpenOutcome().state != OpenState::kWaiting) {
      // What follows the values is for Dispatch, as change events.
      return true;
    }
  }
  return false;
}

void Engine::Arm() {
  itimerspec spec{};
  if (const std::optional<double> due = session_.Due()) {
    const double delay_ms = std::max(*due - kit::NowMs(), 1.0);
    const auto delay_ns =
        static_cast<std::int64_t>(delay_ms * kit::kNanosecondsPerMillisecond);
    spec.it_value.tv_sec = delay_ns / kNanosecondsPerSecond;
    spec.it_value.tv_nsec = delay_ns % kNanosecondsPerSecond;
  }
  ::timerfd_settime(timer_.Get(), 0, &spec, nullptr);
}

void Engine::PrintStopLine() {
  if (const std::optional<std::string> line = session_.TakeStopLine()) {
    std::fputs(line->c_str(), stderr);
    std::fputc('\n', stderr);
    socket_.Reset();
    out_.clear();
  }
}

void Engine::Pump(double now_ms) {
  std::array<epoll_event, kEventBatch> events{};
  const int ready = ::epoll_wait(epoll_.Get(), events.data(), kEventBatch, 0);
  for (const epoll_event &event :
       std::span(events).first(static_cast<std::size_t>(std::max(ready, 0)))) {
    if (event.data.fd == timer_.Get()) {
      std::uint64_t expirations = 0;
      static_cast<void>(
          ::read(timer_.Get(), &expirations, sizeof(expirations)));
    } else if (socket_.Valid() && event.data.fd == socket_.Get()) {
      ReadMessages(now_ms, false);
      if (socket_.Valid() && (event.events & EPOLLOUT) != 0) {
        Flush(now_ms);
      }
    }
  }
  session_.Tick(now_ms);
  if (session_.WantsConnect(now_ms)) {
    Connect(now_ms);
  }
  Flush(now_ms);
  PrintStopLine();
  Arm();
}

// poll.h is the header musl and glibc both have; the check wants glibc's
// <sys/poll.h>, which musl turns into a warning.
// NOLINTBEGIN(misc-include-cleaner)
void Engine::WaitForOpen() {
  const double deadline = kit::NowMs() + kOpenWaitMs;
  while (socket_.Valid() &&
         session_.OpenOutcome().state == OpenState::kWaiting) {
    const double left = deadline - kit::NowMs();
    if (left <= 0) {
      break;
    }
    pollfd wait{.fd = socket_.Get(), .events = POLLIN, .revents = 0};
    if (::poll(&wait, 1, static_cast<int>(left) + 1) > 0) {
      ReadMessages(kit::NowMs(), true);
    }
  }
  session_.OpenReturned();
  // What arrived for Open is in Get already, so it is no event.
  static_cast<void>(session_.TakeChanges());
  PrintStopLine();
  Arm();
}
// NOLINTEND(misc-include-cleaner)

std::vector<std::string> Engine::Edit(std::span<const KeyChange> changes) {
  const double now = kit::NowMs();
  std::vector<std::string> kept = session_.Edit(changes, now);
  Flush(now);
  Arm();
  return kept;
}

void Engine::Save() {
  const double now = kit::NowMs();
  session_.Save(now);
  Flush(now);
  Arm();
}

// NOLINTBEGIN(misc-include-cleaner)
bool Engine::Block(std::chrono::steady_clock::time_point deadline) {
  while (true) {
    const std::int64_t left = MillisecondsUntil(deadline);
    if (left <= 0) {
      return false;
    }
    pollfd wait{.fd = epoll_.Get(), .events = POLLIN, .revents = 0};
    // A signal ends the poll with EINTR: the time left is worked out again.
    // At most what a poll takes: a deadline far off is waited for in steps.
    const int timeout = static_cast<int>(
        std::min<std::int64_t>(left, std::numeric_limits<int>::max()));
    if (::poll(&wait, 1, timeout) >= 0 || errno != EINTR) {
      return true;
    }
  }
}
// NOLINTEND(misc-include-cleaner)

std::vector<ChangeEvent> Engine::Dispatch() {
  Pump(kit::NowMs());
  return session_.TakeChanges();
}

}  // namespace solibre::config
