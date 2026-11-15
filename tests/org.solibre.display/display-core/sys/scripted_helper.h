// A scripted seat helper for the seat client's tests: the far end of a
// socket pair, answering each request as the test says, on a thread of its
// own, and noting what it was asked. It speaks the `seat` interface. A
// `HelloListener` is a listening helper that treats each connection as told,
// opening with its `hello`.
#ifndef SOLIBRE_DISPLAY_TESTS_SCRIPTED_HELPER_H_
#define SOLIBRE_DISPLAY_TESTS_SCRIPTED_HELPER_H_

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <future>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "../../socket_io.h"
#include "protocol/seat.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"

namespace solibre::display {

/// What the helper sends back for one request: a packet, with descriptors
/// that it closes once they are sent; or hanging up, which closes the socket
/// without a reply.
struct Answer {
  std::vector<std::byte> bytes;
  std::vector<int> descriptors;
  bool hang_up = false;
};

/// The requests a client makes that these tests look at.
using Request = std::variant<protocol::seat::Open, protocol::seat::Close>;

/// An answer of a packet that was encoded, with the descriptors it carries.
inline Answer Encoded(const std::expected<Outgoing, EncodeError> &packet,
                      std::vector<int> descriptors = {}) {
  return {packet ? packet->bytes : std::vector<std::byte>(),
          std::move(descriptors), false};
}

/// An `ok` reply.
inline Answer Ok(std::uint32_t value) {
  return Encoded(protocol::seat::Encode(
      protocol::seat::Reply{protocol::seat::ReplyStatus::kOk, value}));
}

/// An `opened`, whose descriptor the helper closes once it is sent.
inline Answer Opened(std::uint32_t handle, int descriptor) {
  return Encoded(
      protocol::seat::Encode(protocol::seat::OpenedOut{handle, descriptor}),
      {descriptor});
}

/// An `error` reply.
inline Answer Error(int error) {
  return Encoded(protocol::seat::Encode(protocol::seat::Reply{
      protocol::seat::ReplyStatus::kError, static_cast<std::uint32_t>(error)}));
}

inline Answer HangUp() { return {{}, {}, true}; }

// The socket calls take generic byte types and a control buffer that the
// tests fill and read as the system defines them.
// NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast,cppcoreguidelines-pro-bounds-array-to-pointer-decay)

/// Sends an answer, and closes the descriptors it carried.
inline void SendAnswer(int fd, const Answer &answer) {
  SendWith(fd, answer.bytes, answer.descriptors);
  for (const int descriptor : answer.descriptors) {
    ::close(descriptor);
  }
}

/// Sends a `hello`.
inline void SendHello(int fd, protocol::seat::Hello hello) {
  const auto packet = protocol::seat::Encode(hello);
  if (packet) {
    SendWith(fd, packet->bytes, {});
  }
}

/// The helper's end of a socket pair, served by a thread. It takes `open` and
/// `close` requests, and ends on any other message. The client is adopted
/// past its handshake, so no `hello` passes.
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

  // The request in a decoded message, or nothing for any other message.
  static std::optional<Request> RequestIn(
      const protocol::seat::FromCore &message) {
    if (const auto *open = std::get_if<protocol::seat::Open>(&message)) {
      return *open;
    }
    if (const auto *close = std::get_if<protocol::seat::Close>(&message)) {
      return *close;
    }
    return std::nullopt;
  }

  void Serve() {
    const timeval limit{kLimitSeconds, 0};
    ::setsockopt(socket_.Get(), SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    while (true) {
      auto received = Receive(socket_.Get(), protocol::seat::kMaxSize);
      if (!received) {
        return;
      }
      std::optional<Incoming> incoming = *std::move(received);
      if (!incoming) {
        return;
      }
      const auto message = protocol::seat::DecodeFromCore(*std::move(incoming));
      const std::optional<Request> request =
          message ? RequestIn(*message) : std::nullopt;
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
      SendAnswer(socket_.Get(), answer);
    }
  }

  UniqueFd socket_;
  Decide decide_;
  std::mutex mutex_;
  std::vector<Request> requests_;
  std::thread thread_;
};

/// What a `HelloListener` does with each connection it accepts.
enum class OnConnect {
  kHello,       // Send its `hello`, and keep the connection open.
  kHangUp,      // Close at once, as a helper that is ending does.
  kBadHello,    // Send a `hello` with no version in common.
  kWrongFirst,  // Send a reply where its `hello` should be.
};

/// A listening helper on a thread, which treats each connection as told: the
/// first as `actions` names first, and so on, the last for every one after.
/// A connection is kept open until the listener ends, so that a client can
/// finish its handshake on it.
class HelloListener {
 public:
  HelloListener(UniqueFd listener, std::vector<OnConnect> actions)
      : listener_(std::move(listener)), actions_(std::move(actions)) {
    std::array<int, 2> ends{-1, -1};
    ::pipe2(ends.data(), O_CLOEXEC);
    stop_read_ = UniqueFd(ends[0]);
    stop_write_ = UniqueFd(ends[1]);
    thread_ = std::thread([this] { Serve(); });
  }
  ~HelloListener() {
    const std::array<char, 1> byte{'x'};
    ::write(stop_write_.Get(), byte.data(), byte.size());
    thread_.join();
  }
  HelloListener(const HelloListener &) = delete;
  HelloListener &operator=(const HelloListener &) = delete;
  HelloListener(HelloListener &&) = delete;
  HelloListener &operator=(HelloListener &&) = delete;

  /// How many connections it has accepted.
  [[nodiscard]] int Accepted() const { return accepted_; }

  /// The `hello` that the client answered the first greeting with, or nothing
  /// when it answered with another message. Waits for it, once.
  [[nodiscard]] std::optional<protocol::seat::Hello> ClientHello() {
    return client_hello_.get_future().get();
  }

 private:
  void Serve() {
    while (true) {
      std::array<pollfd, 2> fds = {
          {{stop_read_.Get(), POLLIN, 0}, {listener_.Get(), POLLIN, 0}}};
      ::poll(fds.data(), fds.size(), -1);
      if ((fds[0].revents & POLLIN) != 0) {
        return;
      }
      UniqueFd connection(
          ::accept4(listener_.Get(), nullptr, nullptr, SOCK_CLOEXEC));
      if (connection.Valid()) {
        const auto index = static_cast<std::size_t>(accepted_++);
        const OnConnect action = actions_[std::min(index, actions_.size() - 1)];
        Treat(connection, action);
        if (action != OnConnect::kHangUp) {
          kept_.push_back(std::move(connection));
        }
      }
    }
  }

  void Treat(const UniqueFd &connection, OnConnect action) {
    switch (action) {
      case OnConnect::kHello:
        SendHello(connection.Get(),
                  {protocol::seat::kMinVersion, protocol::seat::kMaxVersion});
        TakeClientHello(connection);
        break;
      case OnConnect::kBadHello:
        SendHello(connection.Get(), {protocol::seat::kMaxVersion + 1,
                                     protocol::seat::kMaxVersion + 2});
        break;
      case OnConnect::kWrongFirst:
        SendAnswer(connection.Get(), Ok(0));
        break;
      case OnConnect::kHangUp:
        break;  // The caller closes it.
    }
  }

  // The `hello` that the client answers with, or nothing for any other answer.
  static std::optional<protocol::seat::Hello> ReadHello(
      const UniqueFd &connection) {
    auto received = Receive(connection.Get(), protocol::seat::kMaxSize);
    if (!received) {
      return std::nullopt;
    }
    std::optional<Incoming> incoming = *std::move(received);
    if (!incoming) {
      return std::nullopt;
    }
    const auto message = protocol::seat::DecodeFromCore(*std::move(incoming));
    if (!message) {
      return std::nullopt;
    }
    const auto *greeting = std::get_if<protocol::seat::Hello>(&*message);
    return greeting != nullptr ? std::optional(*greeting) : std::nullopt;
  }

  // Reads the client's answer to the greeting, for the first greeting.
  void TakeClientHello(const UniqueFd &connection) {
    const timeval limit{kLimitSeconds, 0};
    ::setsockopt(connection.Get(), SOL_SOCKET, SO_RCVTIMEO, &limit,
                 sizeof limit);
    const std::optional<protocol::seat::Hello> hello = ReadHello(connection);
    if (!greeted_) {
      greeted_ = true;
      client_hello_.set_value(hello);
    }
  }

  static constexpr time_t kLimitSeconds = 3;

  UniqueFd listener_;
  std::vector<OnConnect> actions_;
  std::atomic<int> accepted_ = 0;
  bool greeted_ = false;
  std::promise<std::optional<protocol::seat::Hello>> client_hello_;
  UniqueFd stop_read_;
  UniqueFd stop_write_;
  std::vector<UniqueFd> kept_;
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
