#include "sys/driver.h"

#include <poll.h>
#include <sys/types.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "shared/transport.h"
#include "sys/loop.h"
#include "sys/reconnect.h"

// poll.h is the header musl and glibc both have; the check wants glibc's
// <sys/poll.h>, which musl turns into a warning.
// NOLINTBEGIN(misc-include-cleaner)
namespace solibre::display {

namespace {

constexpr std::string_view kPrefix = "display-worker: ";

// Protocol errors end the worker with the status of R21's Messages table: 2
// for the app's, 1 for the core's.
constexpr int kAppStatus = 2;
constexpr int kCoreStatus = 1;

constexpr std::int64_t kMicrosecondsPerMillisecond = 1000;

// Waits until the descriptor has something to read or has ended.
void WaitReadable(int fd) {
  pollfd watched{.fd = fd, .events = POLLIN, .revents = 0};
  while (::poll(&watched, 1, -1) < 0 && errno == EINTR) {
  }
}

}  // namespace

int Driver::ExitStatus() const {
  if (failed_) {
    return *failed_;
  }
  return output_->ExitStatus().value_or(kCoreStatus);
}

void Driver::Attach(Loop &loop, int listener, uid_t display_uid) {
  loop_ = &loop;
  listener_ = listener;
  display_uid_ = display_uid;
}

void Driver::Fail(std::string_view side, std::string_view problem, int status) {
  print_(std::string(kPrefix) + std::string(side) + ": " +
         std::string(problem));
  if (!failed_) {
    failed_ = status;
  }
}

void Driver::Finish() {
  if (loop_ == nullptr) {
    return;
  }
  if (failed_) {
    loop_->Stop(*failed_);
  } else if (const auto status = output_->ExitStatus()) {
    loop_->Stop(*status);
  }
}

void Driver::Core(Incoming &&packet) {
  auto message = protocol::worker::DecodeFromCore(std::move(packet));
  if (!message) {
    Fail("core", message.error().problem, kCoreStatus);
    return;
  }
  if (auto handled = worker_->OnCore(*std::move(message)); !handled) {
    Fail("core", handled.error(), kCoreStatus);
  }
}

bool Driver::Start() {
  while (!worker_->Ready()) {
    if (!core_->Valid()) {
      Fail("core", "the channel ended before the theme", kCoreStatus);
      return false;
    }
    WaitReadable(core_->Fd());
    auto received = Receive(core_->Fd(), protocol::worker::kMaxSize);
    if (!received) {
      if (received.error() != EINTR && received.error() != EAGAIN) {
        core_->MarkLost();
      }
    } else if (std::optional<Incoming> packet = *std::move(received)) {
      Core(*std::move(packet));
    } else {
      core_->MarkLost();
    }
    if (failed_ || output_->ExitStatus()) {
      return false;
    }
  }
  return true;
}

void Driver::OnCorePacket(Incoming &&packet) {
  Core(std::move(packet));
  Finish();
}

void Driver::OnAppPacket(Incoming &&packet) {
  if (worker_->Decodes(protocol::app::PeekId(packet.bytes))) {
    auto message = protocol::app::DecodeFromApp(std::move(packet));
    if (!message) {
      Fail("app", message.error().problem, kAppStatus);
    } else if (auto handled = worker_->OnApp(*std::move(message)); !handled) {
      Fail("app", handled.error(), kAppStatus);
    }
  }
  Finish();
}

void Driver::OnAppEnded() {
  worker_->OnAppGone();
  output_->DropApp();
  Finish();
}

bool Driver::WantsAppWritable() { return worker_->WantsAppWritable(); }

void Driver::OnAppWritable() {
  worker_->OnAppWritable();
  Finish();
}

void Driver::OnChannelLost() {
  worker_->OnChannelLost();
  Finish();
}

kit::UniqueFd Driver::TakeReconnect() {
  auto taken = AcceptCore(listener_, display_uid_);
  if (!taken) {
    print_(std::string(kPrefix) +
           "accept: " + std::generic_category().message(taken.error()));
    return {};
  }
  return *std::move(taken);
}

void Driver::OnReconnected() {
  worker_->OnReconnected();
  Finish();
}

int Driver::MillisecondsUntil(std::int64_t deadline, std::int64_t now) {
  const std::int64_t microseconds = std::max<std::int64_t>(deadline - now, 0);
  // Rounded up, so the wait never ends before the deadline.
  const std::int64_t milliseconds =
      microseconds / kMicrosecondsPerMillisecond +
      (microseconds % kMicrosecondsPerMillisecond == 0 ? 0 : 1);
  return static_cast<int>(
      std::min<std::int64_t>(milliseconds, std::numeric_limits<int>::max()));
}

int Driver::WaitMs() {
  const std::optional<std::int64_t> deadline = worker_->NextDeadline();
  if (!deadline) {
    return -1;
  }
  return MillisecondsUntil(*deadline, output_->Now());
}

void Driver::OnTimeout() {
  worker_->OnTime();
  Finish();
}

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
