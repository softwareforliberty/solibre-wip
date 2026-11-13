// A scripted seat helper for the seat client's tests: the far end of a
// socket pair, answering each request as the test says, on a thread of its
// own, and noting what it was asked.
#ifndef SOLIBRE_DISPLAY_TESTS_SCRIPTED_HELPER_H_
#define SOLIBRE_DISPLAY_TESTS_SCRIPTED_HELPER_H_

#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "shared/protocol.h"
#include "sys/unique_fd.h"

namespace solibre::display {

// The socket calls take generic byte types and a control buffer that the
// tests fill and read as the system defines them.
// NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast,cppcoreguidelines-pro-bounds-array-to-pointer-decay)

/// What the helper sends back for one request: bytes, with descriptors that
/// it closes once they are sent; or hanging up, which closes the socket
/// without a reply.
struct Answer {
  std::vector<std::byte> bytes;
  std::vector<int> descriptors;
  bool hang_up = false;
};

inline Answer Ok(std::uint32_t value, std::vector<int> descriptors = {}) {
  const auto reply = EncodeReply({ReplyStatus::kOk, value});
  return {{reply.begin(), reply.end()}, std::move(descriptors), false};
}

inline Answer Error(int error) {
  const auto reply =
      EncodeReply({ReplyStatus::kError, static_cast<std::uint32_t>(error)});
  return {{reply.begin(), reply.end()}, {}, false};
}

inline Answer HangUp() { return {{}, {}, true}; }

/// The helper's end of a socket pair, served by a thread.
class ScriptedHelper {
 public:
  using Decide = std::function<Answer(const Request &)>;

  /// Serves `socket` until the client closes its end or `decide` hangs up.
  ScriptedHelper(UniqueFd socket, Decide decide)
      : socket_(std::move(socket)),
        decide_(std::move(decide)),
        thread_([this] { Serve(); }) {}
  /// Waits for the thread, which ends when the client closes its end of the
  /// socket (so the client goes out of scope first), when `decide` hangs up,
  /// or when a request takes too long.
  ~ScriptedHelper() { thread_.join(); }
  ScriptedHelper(const ScriptedHelper &) = delete;
  ScriptedHelper &operator=(const ScriptedHelper &) = delete;
  ScriptedHelper(ScriptedHelper &&) = delete;
  ScriptedHelper &operator=(ScriptedHelper &&) = delete;

  /// The requests received so far, in order.
  [[nodiscard]] std::vector<Request> Requests() {
    const std::scoped_lock lock(mutex_);
    return requests_;
  }

 private:
  static constexpr time_t kLimitSeconds = 3;

  void Serve() {
    const timeval limit{kLimitSeconds, 0};
    ::setsockopt(socket_.Get(), SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    while (true) {
      std::array<std::byte, kMaxRequestSize + 1> buffer{};
      const ssize_t got =
          ::recv(socket_.Get(), buffer.data(), buffer.size(), 0);
      if (got <= 0) {
        return;
      }
      const auto request =
          DecodeRequest(std::span<const std::byte>(
                            buffer.data(), static_cast<std::size_t>(got)),
                        Received{});
      if (!request) {
        return;
      }
      {
        const std::scoped_lock lock(mutex_);
        requests_.push_back(*request);
      }
      const Answer answer = decide_(*request);
      if (answer.hang_up) {
        socket_.Reset();
        return;
      }
      Send(answer);
    }
  }

  void Send(const Answer &answer) {
    iovec vector{const_cast<std::byte *>(answer.bytes.data()),
                 answer.bytes.size()};
    std::vector<char> control(
        CMSG_SPACE(sizeof(int) * answer.descriptors.size()));
    msghdr header{};
    header.msg_iov = &vector;
    header.msg_iovlen = 1;
    if (!answer.descriptors.empty()) {
      header.msg_control = control.data();
      header.msg_controllen = control.size();
      cmsghdr *message = CMSG_FIRSTHDR(&header);
      message->cmsg_level = SOL_SOCKET;
      message->cmsg_type = SCM_RIGHTS;
      message->cmsg_len = CMSG_LEN(sizeof(int) * answer.descriptors.size());
      std::ranges::copy(std::as_bytes(std::span(answer.descriptors)),
                        reinterpret_cast<std::byte *>(CMSG_DATA(message)));
    }
    ::sendmsg(socket_.Get(), &header, MSG_NOSIGNAL);
    for (const int descriptor : answer.descriptors) {
      ::close(descriptor);
    }
  }

  UniqueFd socket_;
  Decide decide_;
  std::mutex mutex_;
  std::vector<Request> requests_;
  std::thread thread_;
};

/// A socket pair of the helper's kind: the client's end first.
inline std::pair<UniqueFd, UniqueFd> MakeSocketPair() {
  std::array<int, 2> ends{-1, -1};
  ::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, ends.data());
  return {UniqueFd(ends[0]), UniqueFd(ends[1])};
}

// NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast,cppcoreguidelines-pro-bounds-array-to-pointer-decay)

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_SCRIPTED_HELPER_H_
