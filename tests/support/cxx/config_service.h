// A scripted config service for tests of what opens a config (the stored
// variant, Files' pinned folders and remembered windows): a socket served by a
// script in a child process, which accepts a client, speaks the config
// protocol with it and says by its exit status whether it found what it
// expected. Also the capture of what the library prints to standard error.
#ifndef SOLIBRE_TESTS_SUPPORT_CONFIG_SERVICE_H_
#define SOLIBRE_TESTS_SUPPORT_CONFIG_SERVICE_H_

#include <fcntl.h>
#include <poll.h>  // NOLINT(misc-include-cleaner): musl and glibc both have it.
#include <signal.h>  // NOLINT(modernize-deprecated-headers): kill is POSIX.
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <variant>

#include "../check.h"
#include "core/protocol.h"
#include "core/types.h"
#include "core/values.h"
#include "expect.h"
#include "kit/seqpacket.h"
#include "kit/unique_fd.h"

namespace solibre::testing::config_service {

// jscpd:ignore-start (the scripted service, which the config's own tests
// also spell out)

namespace kit = solibre::kit;

/// The mode of the scripted service's socket, and how much of the driver's
/// stderr one read takes.
inline constexpr mode_t kSocketMode = 0666;
inline constexpr std::size_t kCaptureBytes = 512;

// poll.h is the header musl and glibc both have; the check wants glibc's
// <sys/poll.h>.
// NOLINTBEGIN(misc-include-cleaner)
/// Whether `fd` is readable within `wait_ms`.
inline bool Readable(int fd, int wait_ms) {
  pollfd wait{.fd = fd, .events = POLLIN, .revents = 0};
  return ::poll(&wait, 1, wait_ms) > 0;
}
// NOLINTEND(misc-include-cleaner)

/// One accepted connection, from the script's side.
class Peer {
 public:
  explicit Peer(kit::UniqueFd fd) : fd_(std::move(fd)) {}

  /// The next message, or none when the client closed or sent nothing in time.
  std::optional<solibre::config::ClientMessage> Next(int wait_ms) {
    if (!Readable(fd_.Get(), wait_ms)) {
      return std::nullopt;
    }
    auto incoming = kit::Receive(fd_.Get(), solibre::config::kMaxMessageBytes);
    if (!incoming.has_value() || incoming->closed) {
      return std::nullopt;
    }
    auto message = solibre::config::DecodeClient(incoming->bytes);
    return message.has_value()
               ? std::optional<solibre::config::ClientMessage>(*message)
               : std::nullopt;
  }

  void Send(const solibre::config::ServiceMessage &message) {
    const auto sent =
        kit::Send(fd_.Get(), solibre::config::Encode(message), std::nullopt);
    Expect(sent.has_value(), "the service sends a message");
  }

  /// Whether the client closes, whatever it sends before.
  bool Closed(int wait_ms) {
    while (Readable(fd_.Get(), wait_ms)) {
      const auto incoming =
          kit::Receive(fd_.Get(), solibre::config::kMaxMessageBytes);
      if (!incoming.has_value() || incoming->closed) {
        return true;
      }
    }
    return false;
  }

 private:
  kit::UniqueFd fd_;
};

/// The client that connects to `listener` within `wait_ms`.
inline std::optional<Peer> AcceptWithin(int listener, int wait_ms) {
  if (!Readable(listener, wait_ms)) {
    return std::nullopt;
  }
  auto accepted = kit::Accept(listener);
  if (!accepted.has_value()) {
    return std::nullopt;
  }
  return Peer(std::move(accepted->fd));
}

/// Answers hello, then the open with `values`, sent `delay_ms` after the
/// open. False when the client sent neither.
inline bool Handshake(Peer &peer, solibre::config::Values values,
                      int delay_ms = 0) {
  const auto hello = peer.Next(3000);
  if (!hello.has_value() ||
      !std::holds_alternative<solibre::config::Hello>(*hello)) {
    return false;
  }
  peer.Send(solibre::config::ServiceMessage(solibre::config::Welcome{1}));
  const auto open = peer.Next(3000);
  if (!open.has_value() ||
      !std::holds_alternative<solibre::config::Open>(*open)) {
    return false;
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
  peer.Send(solibre::config::ServiceMessage(
      solibre::config::Opened{.handle = 1, .values = std::move(values)}));
  return true;
}

/// A service that runs `script` on its listener in a child process, whose exit
/// status says whether it found what it expected.
class ScriptedService {
 public:
  using Script = std::function<bool(int listener)>;

  ScriptedService(const std::string &path, const Script &script)
      : listener_(Listening(path)), child_(::fork()) {
    if (child_ == 0) {
      const bool found = script(listener_.Get());
      ::_exit(found && check_status() == 0 ? 0 : 1);
    }
    Expect(child_ > 0, "the service forks");
    // The child holds the listener from here.
    listener_.Reset();
  }

  ~ScriptedService() {
    if (child_ > 0) {
      ::kill(child_, SIGKILL);
      ::waitpid(child_, nullptr, 0);
    }
  }
  ScriptedService(const ScriptedService &) = delete;
  ScriptedService &operator=(const ScriptedService &) = delete;
  ScriptedService(ScriptedService &&) = delete;
  ScriptedService &operator=(ScriptedService &&) = delete;

  /// Waits for the script to end, and says whether it found what it expected.
  bool Finished() {
    if (child_ > 0) {
      Expect(::waitpid(child_, &status_, 0) == child_, "the service ends");
      child_ = -1;
    }
    // The wait macros come from headers behind <sys/wait.h>.
    // NOLINTBEGIN(misc-include-cleaner)
    return WIFEXITED(status_) && WEXITSTATUS(status_) == 0;
    // NOLINTEND(misc-include-cleaner)
  }

 private:
  static kit::UniqueFd Listening(const std::string &path) {
    auto bound = kit::Bind(path, kSocketMode, std::nullopt);
    Expect(bound.has_value() && kit::Listen(bound->Get()).has_value(),
           "the service listens");
    return bound.has_value() ? std::move(*bound) : kit::UniqueFd();
  }

  kit::UniqueFd listener_;
  pid_t child_;
  int status_ = 0;
};

/// What the library prints to standard error while this lives, for the case
/// where it prints.
class CapturedError {
 public:
  CapturedError() {
    std::array<int, 2> ends{};
    CHECK(::pipe2(ends.data(), O_CLOEXEC | O_NONBLOCK) == 0);
    read_end_.Reset(ends[0]);
    write_end_.Reset(ends[1]);
    saved_.Reset(::dup(STDERR_FILENO));
    ::dup2(write_end_.Get(), STDERR_FILENO);
  }
  ~CapturedError() { Restore(); }
  CapturedError(const CapturedError &) = delete;
  CapturedError &operator=(const CapturedError &) = delete;
  CapturedError(CapturedError &&) = delete;
  CapturedError &operator=(CapturedError &&) = delete;

  /// Everything written so far.
  std::string Text() {
    Restore();
    std::array<char, kCaptureBytes> text{};
    const ssize_t length = ::read(read_end_.Get(), text.data(), text.size());
    return {text.data(),
            static_cast<std::size_t>(std::max<ssize_t>(length, 0))};
  }

 private:
  void Restore() {
    if (saved_.Get() >= 0) {
      ::dup2(saved_.Get(), STDERR_FILENO);
      saved_.Reset();
    }
  }

  kit::UniqueFd read_end_;
  kit::UniqueFd write_end_;
  kit::UniqueFd saved_;
};

// jscpd:ignore-end

}  // namespace solibre::testing::config_service

#endif  // SOLIBRE_TESTS_SUPPORT_CONFIG_SERVICE_H_
