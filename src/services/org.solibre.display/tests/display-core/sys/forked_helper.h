// A helper played by a process of its own, which listens on a socket and does
// what a test's body says: the far end of a `HelperConnection`, whose pidfd is
// then the pidfd of a real process that can be killed, or can end, or can run
// on after it closes its connection. The steps are what a body strings
// together: a greeting, a wait for the core's next packet, a packet sent.
#ifndef SOLIBRE_DISPLAY_TESTS_FORKED_HELPER_H_
#define SOLIBRE_DISPLAY_TESTS_FORKED_HELPER_H_

#include <fcntl.h>
#include <poll.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <array>
#include <cstddef>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "kit/unique_fd.h"
#include "listening_helper.h"
#include "protocol/devices.h"
#include "shared/transport.h"
#include "sys/helper_read.h"

namespace solibre::display {

/// What the helper process does with its listening socket.
using HelperBody = std::function<void(const ListeningHelper &)>;

class ForkedHelper {
 public:
  /// Forks the helper, which listens at `path` with `backlog` and then runs
  /// `body`, before this returns. A body that returns ends the process.
  ForkedHelper(const std::string &path, int backlog, const HelperBody &body) {
    std::array<int, 2> ends{-1, -1};
    CHECK(::pipe2(ends.data(), O_CLOEXEC) == 0);
    const kit::UniqueFd ready_read(ends[0]);
    kit::UniqueFd ready_write(ends[1]);
    pid_ = ::fork();
    CHECK(pid_ >= 0);
    if (pid_ == 0) {
      // It ends with the test whatever happens to it.
      // prctl is variadic in its C declaration.
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
      ::prctl(PR_SET_PDEATHSIG, SIGKILL);
      ::alarm(kGiveUpSeconds);
      const ListeningHelper helper(path.substr(0, path.rfind('/')),
                                   path.substr(path.rfind('/') + 1), backlog);
      const char byte = 'r';
      CHECK(::write(ready_write.Get(), &byte, 1) == 1);
      body(helper);
      ::_exit(0);
    }
    ready_write.Reset();
    char byte = 0;
    CHECK(::read(ready_read.Get(), &byte, 1) == 1);
  }

  ~ForkedHelper() {
    ::kill(pid_, SIGKILL);
    ::waitpid(pid_, nullptr, 0);
  }
  ForkedHelper(const ForkedHelper &) = delete;
  ForkedHelper &operator=(const ForkedHelper &) = delete;
  ForkedHelper(ForkedHelper &&) = delete;
  ForkedHelper &operator=(ForkedHelper &&) = delete;

  /// Ends the helper by `SIGKILL`, and waits until it has ended, which leaves
  /// it a zombie whose pidfd is readable.
  void Kill() const {
    ::kill(pid_, SIGKILL);
    WaitUntilEnded();
  }

  /// Waits until the helper has ended by itself.
  void WaitUntilEnded() const {
    siginfo_t info{};
    CHECK(::waitid(P_PID, static_cast<id_t>(pid_), &info, WEXITED | WNOWAIT) ==
          0);
  }

  static constexpr unsigned kGiveUpSeconds = 60;

 private:
  pid_t pid_ = -1;
};

// ---- What a body does ----

inline constexpr int kMillisPerSecond = 1000;
/// The most a body reads of one request.
inline constexpr std::size_t kLargestRequest = 4096;

/// Runs on until killed.
[[noreturn]] inline void RunOn() {
  while (true) {
    ::pause();
  }
}

/// Waits until `fd` is readable.
inline void WaitReadable(int fd) {
  pollfd waiting{.fd = fd, .events = POLLIN, .revents = 0};
  ::poll(&waiting, 1, -1);
}

/// The first connection, waiting for it as long as the helper lives.
inline kit::UniqueFd AcceptCore(const ListeningHelper &helper) {
  return helper.Accept(static_cast<int>(ForkedHelper::kGiveUpSeconds) *
                       kMillisPerSecond);
}

/// The helper's `hello`, then the core's, which is read and not looked at.
template <typename Iface>
void Greet(const kit::UniqueFd &connection) {
  const auto hello = Iface::OurHello();
  CHECK(hello.has_value());
  CHECK(hello && Send(connection.Get(), *hello).has_value());
  WaitReadable(connection.Get());
  static_cast<void>(Receive(connection.Get(), Iface::kMaxSize));
}

/// The core's next packet, waiting for it; nothing at the end of the
/// connection.
template <typename Decode>
auto NextRequest(const kit::UniqueFd &connection, Decode decode)
    -> std::optional<
        std::decay_t<decltype(decode(std::declval<Incoming>()).value())>> {
  WaitReadable(connection.Get());
  auto received = Receive(connection.Get(), kLargestRequest);
  if (!received) {
    return std::nullopt;
  }
  std::optional<Incoming> packet = *std::move(received);
  if (!packet) {
    return std::nullopt;
  }
  auto message = decode(*std::move(packet));
  if (!message) {
    return std::nullopt;
  }
  return *std::move(message);
}

/// Sends a packet that a body made.
inline void SendOutgoing(const kit::UniqueFd &connection,
                         const Outgoing &packet) {
  CHECK(Send(connection.Get(), packet).has_value());
}

/// Sends a packet that a codec made, which a body must have encoded.
inline void SendPacket(const kit::UniqueFd &connection,
                       const std::expected<Outgoing, EncodeError> &packet) {
  CHECK(packet.has_value());
  CHECK(packet && Send(connection.Get(), *packet).has_value());
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_FORKED_HELPER_H_
