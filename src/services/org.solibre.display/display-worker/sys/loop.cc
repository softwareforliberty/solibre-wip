#include "sys/loop.h"

#include <sys/epoll.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <utility>

#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "shared/transport.h"
#include "sys/core_channel.h"

namespace solibre::display {

namespace {

// What an event is for, kept in the event rather than its descriptor, which a
// reconnect can reuse within one round of events.
constexpr std::uint32_t kAppTag = 1;
constexpr std::uint32_t kCoreTag = 2;
constexpr std::uint32_t kListenerTag = 3;

constexpr int kEventsPerWait = 4;

// The largest packet either interface sends.
constexpr std::size_t kMaxPacket =
    protocol::app::kMaxSize > protocol::worker::kMaxSize
        ? protocol::app::kMaxSize
        : protocol::worker::kMaxSize;

std::expected<void, int> Add(int epoll, int fd, std::uint32_t tag) {
  epoll_event event{.events = EPOLLIN, .data = {.u32 = tag}};
  if (::epoll_ctl(epoll, EPOLL_CTL_ADD, fd, &event) != 0) {
    return std::unexpected(errno);
  }
  return {};
}

// What a read of a descriptor found: a packet, nothing (a read that was
// interrupted, or found nothing after all), or that the descriptor has ended,
// which is a peer that closed or an error.
enum class Read { kNothing, kEnded, kPacket };

struct Reading {
  Read kind = Read::kNothing;
  Incoming packet;
};

Reading ReadPacket(int fd) {
  auto received = Receive(fd, kMaxPacket);
  if (!received) {
    const bool passing =
        received.error() == EINTR || received.error() == EAGAIN;
    return {.kind = passing ? Read::kNothing : Read::kEnded, .packet = {}};
  }
  std::optional<Incoming> incoming = *std::move(received);
  if (!incoming) {
    return {.kind = Read::kEnded, .packet = {}};
  }
  return {.kind = Read::kPacket, .packet = *std::move(incoming)};
}

}  // namespace

std::expected<kit::UniqueFd, int> MakeEpoll() {
  kit::UniqueFd epoll(::epoll_create1(EPOLL_CLOEXEC));
  if (!epoll.Valid()) {
    return std::unexpected(errno);
  }
  return epoll;
}

Loop::Loop(kit::UniqueFd epoll, CoreChannel &core, LoopHandler &handler)
    : epoll_(std::move(epoll)), core_(&core), handler_(&handler) {}

std::expected<void, int> Loop::WatchApp(int fd) {
  app_fd_ = fd;
  return Add(epoll_.Get(), fd, kAppTag);
}

std::expected<void, int> Loop::WatchCore() {
  return Add(epoll_.Get(), core_->Fd(), kCoreTag);
}

std::expected<void, int> Loop::WatchListener(int fd) {
  listener_fd_ = fd;
  return Add(epoll_.Get(), fd, kListenerTag);
}

void Loop::Stop(int status) {
  stopped_ = true;
  status_ = status;
}

void Loop::Unwatch(int fd) {
  ::epoll_ctl(epoll_.Get(), EPOLL_CTL_DEL, fd, nullptr);
}

// Watches the app's descriptor for writing while the handler wants to write
// to it, and for reading alone otherwise.
void Loop::WatchAppWriting() {
  const bool wanted = app_fd_ >= 0 && handler_->WantsAppWritable();
  if (wanted == app_writing_) {
    return;
  }
  std::uint32_t watched = EPOLLIN;
  if (wanted) {
    watched |= EPOLLOUT;
  }
  epoll_event event{.events = watched, .data = {.u32 = kAppTag}};
  if (::epoll_ctl(epoll_.Get(), EPOLL_CTL_MOD, app_fd_, &event) == 0) {
    app_writing_ = wanted;
  }
}

int Loop::Run() {
  std::array<epoll_event, kEventsPerWait> events{};
  while (!stopped_) {
    WatchAppWriting();
    const int ready = ::epoll_pwait(epoll_.Get(), events.data(), kEventsPerWait,
                                    handler_->WaitMs(), nullptr);
    if (ready < 0 && errno != EINTR) {
      return 1;
    }
    for (int i = 0; i < ready && !stopped_; ++i) {
      const epoll_event &event = events.at(static_cast<std::size_t>(i));
      Serve(static_cast<int>(event.data.u32), event.events);
    }
    // A deadline that has passed is served after the events too, so a socket
    // that is always readable cannot starve the timers.
    if (!stopped_ && (ready == 0 || handler_->WaitMs() == 0)) {
      handler_->OnTimeout();
      CheckLost();
    }
  }
  return status_;
}

void Loop::Serve(int tag, std::uint32_t events) {
  if (std::cmp_equal(tag, kAppTag)) {
    ServeApp(events);
  } else if (std::cmp_equal(tag, kCoreTag)) {
    ServeCore();
  } else {
    ServeListener();
  }
  CheckLost();
}

void Loop::ServeApp(std::uint32_t events) {
  if (app_fd_ < 0) {
    return;
  }
  // A connection that is writable and has nothing to read is only that.
  if ((events & ~static_cast<std::uint32_t>(EPOLLOUT)) == 0) {
    handler_->OnAppWritable();
    return;
  }
  Reading reading = ReadPacket(app_fd_);
  switch (reading.kind) {
    case Read::kPacket:
      handler_->OnAppPacket(std::move(reading.packet));
      break;
    case Read::kEnded:
      Unwatch(app_fd_);
      app_fd_ = -1;
      app_writing_ = false;
      handler_->OnAppEnded();
      break;
    case Read::kNothing:
      break;
  }
}

void Loop::ServeCore() {
  if (!core_->Valid()) {
    return;
  }
  Reading reading = ReadPacket(core_->Fd());
  switch (reading.kind) {
    case Read::kPacket:
      handler_->OnCorePacket(std::move(reading.packet));
      break;
    case Read::kEnded:
      core_->MarkLost();
      break;
    case Read::kNothing:
      break;
  }
}

void Loop::ServeListener() {
  kit::UniqueFd connection = handler_->TakeReconnect();
  // Only a worker with no core channel takes one (R33); any other connection
  // is closed here, unread.
  if (!connection.Valid() || core_->Valid()) {
    return;
  }
  core_->Use(std::move(connection));
  if (!WatchCore()) {
    core_->MarkLost();
    return;
  }
  handler_->OnReconnected();
}

// After each handler: a channel that ended, whether the read found it or a
// send did, is no longer watched or read, then is closed, then the worker is
// told once (R33), so no handler is re-entered from its own send.
void Loop::CheckLost() {
  const int fd = core_->Fd();
  if (!core_->Lost() || fd < 0) {
    return;
  }
  Unwatch(fd);
  core_->TakeLost();
  handler_->OnChannelLost();
}

}  // namespace solibre::display
