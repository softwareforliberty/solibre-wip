// The seat client's system calls.
#include "sys/seat_client.h"

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "core/seat_queue.h"
#include "protocol/seat.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"
#include "sys/clock.h"

namespace solibre::display {

namespace {

namespace seat = protocol::seat;

// The longest path an `open` carries: the schema's `max` for its path.
constexpr std::size_t kMaxOpenPath = 255;

// The real clock, and the real sleep.
class SystemWaits : public Waits {
 public:
  double NowMs() override { return solibre::display::NowMs(); }
  void SleepMs(int milliseconds) override {
    std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
  }
};

}  // namespace

std::expected<std::unique_ptr<SeatClient>, int> SeatClient::Connect(
    const std::string &path, RetryPolicy retry, Waits *waits) {
  sockaddr_un address{};
  if (path.size() >= sizeof(address.sun_path)) {
    return std::unexpected(ENAMETOOLONG);
  }
  address.sun_family = AF_UNIX;
  std::ranges::copy(path, std::begin(address.sun_path));
  // The system's socket calls take the generic address type.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto *generic = reinterpret_cast<const sockaddr *>(&address);
  SystemWaits real_time;
  Waits &clock = waits != nullptr ? *waits : real_time;
  const double give_up_at = clock.NowMs() + retry.total_ms;
  while (true) {
    UniqueFd socket(::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0));
    if (!socket.Valid()) {
      return std::unexpected(errno);
    }
    int error = 0;
    if (::connect(socket.Get(), generic, sizeof(address)) == 0) {
      auto client = Adopt(std::move(socket));
      const auto greeted = client->Handshake();
      if (greeted) {
        return client;
      }
      // A first message that isn't a `hello`, or no version in common, is a
      // protocol error (R5). A helper that is ending closes the connection
      // before its `hello`: try again, as for a refusal (R16).
      if (greeted.error() != ENODEV) {
        return std::unexpected(greeted.error());
      }
      error = EPROTO;
    } else {
      error = errno;
    }
    if (clock.NowMs() + retry.retry_ms > give_up_at) {
      return std::unexpected(error);
    }
    clock.SleepMs(retry.retry_ms);
  }
}

std::unique_ptr<SeatClient> SeatClient::Adopt(UniqueFd socket) {
  return std::unique_ptr<SeatClient>(new SeatClient(std::move(socket)));
}

bool SeatClient::OnReadable() {
  while (!lost_) {
    std::byte byte{};
    const ssize_t got =
        ::recv(socket_.Get(), &byte, 1, MSG_PEEK | MSG_DONTWAIT);
    // A read that does not wait is never interrupted, so EAGAIN is all that
    // says nothing came.
    if (got == -1 && errno == EAGAIN) {
      break;
    }
    if (got <= 0) {
      // A hang-up or an error.
      lost_ = true;
      break;
    }
    if (auto message = Read()) {
      // An answer to libinput's request has no one waiting for it.
      if (Sort(*std::move(message))) {
        lost_ = true;
      }
    }
  }
  return lost_;
}

std::vector<SeatEvent> SeatClient::TakeEvents() {
  return std::exchange(events_, {});
}

std::expected<void, int> SeatClient::Transmit(
    const std::expected<Outgoing, EncodeError> &packet) {
  if (lost_) {
    return std::unexpected(ENODEV);
  }
  if (!packet) {
    return std::unexpected(EINVAL);
  }
  if (const auto sent = Send(socket_.Get(), *packet); !sent) {
    lost_ = true;
    return std::unexpected(sent.error());
  }
  return {};
}

std::expected<void, int> SeatClient::Request(
    const std::expected<Outgoing, EncodeError> &packet,
    std::optional<SeatPurpose> purpose) {
  if (const auto sent = Transmit(packet); !sent) {
    return sent;
  }
  queue_.Sent(purpose);
  return {};
}

std::expected<seat::FromHelper, int> SeatClient::Read() {
  auto received = Receive(socket_.Get(), seat::kMaxSize);
  // A read that a signal interrupted is read again.
  while (!received && received.error() == EINTR) {
    received = Receive(socket_.Get(), seat::kMaxSize);
  }
  if (!received) {
    lost_ = true;
    return std::unexpected(ENODEV);
  }
  std::optional<Incoming> incoming = *std::move(received);
  if (!incoming) {
    lost_ = true;
    return std::unexpected(ENODEV);
  }
  auto message = seat::DecodeFromHelper(*std::move(incoming));
  if (!message) {
    lost_ = true;
    return std::unexpected(EPROTO);
  }
  return std::move(*message);
}

// R5: the helper speaks first, and the core answers with its own `hello`.
std::expected<void, int> SeatClient::Handshake() {
  const auto message = Read();
  if (!message) {
    return std::unexpected(message.error() == EPROTO ? EPROTO : ENODEV);
  }
  const auto *hello = std::get_if<seat::Hello>(&*message);
  if (hello == nullptr || !seat::Agree(*hello)) {
    lost_ = true;
    return std::unexpected(EPROTO);
  }
  if (!Transmit(
          seat::Encode(seat::Hello{seat::kMinVersion, seat::kMaxVersion}))) {
    return std::unexpected(ENODEV);
  }
  return {};
}

std::optional<seat::FromHelper> SeatClient::Sort(seat::FromHelper message) {
  if (std::holds_alternative<seat::Ended>(message)) {
    events_.emplace_back(std::get<seat::Ended>(message));
    return std::nullopt;
  }
  if (std::holds_alternative<seat::Hello>(message) || queue_.Waiting() == 0) {
    // A `hello` again, or an answer when none is asked for.
    lost_ = true;
    return std::nullopt;
  }
  const std::optional<SeatPurpose> purpose = queue_.Answered();
  if (!purpose) {
    return message;
  }
  if (const auto *reply = std::get_if<seat::Reply>(&message)) {
    events_.emplace_back(SeatAnswer{*purpose, *reply});
  } else {
    // An `opened` for a request that opens nothing.
    lost_ = true;
  }
  return std::nullopt;
}

std::expected<seat::FromHelper, int> SeatClient::AwaitOwnAnswer() {
  while (true) {
    auto message = Read();
    if (!message) {
      return std::unexpected(message.error());
    }
    if (auto own = Sort(*std::move(message))) {
      return *std::move(own);
    }
    if (lost_) {
      return std::unexpected(EPROTO);
    }
  }
}

std::expected<SeatDevice, int> SeatClient::Open(const std::string &path,
                                                int flags) {
  if (path.size() > kMaxOpenPath) {
    return std::unexpected(ENAMETOOLONG);
  }
  const auto request = seat::Encode(
      seat::Open{static_cast<std::uint32_t>(flags & ~O_CLOEXEC), path});
  if (!request) {
    return std::unexpected(EINVAL);
  }
  if (!Request(request, std::nullopt)) {
    return std::unexpected(ENODEV);
  }
  auto answer = AwaitOwnAnswer();
  if (!answer) {
    return std::unexpected(answer.error());
  }
  if (auto *opened = std::get_if<seat::Opened>(&*answer)) {
    return SeatDevice{std::move(opened->descriptor), opened->handle};
  }
  const auto *reply = std::get_if<seat::Reply>(&*answer);
  if (reply != nullptr && reply->status == seat::ReplyStatus::kError) {
    return std::unexpected(static_cast<int>(reply->value));
  }
  // An `ok` where `opened` belongs, or a message of another kind.
  lost_ = true;
  return std::unexpected(EPROTO);
}

std::expected<void, int> SeatClient::StartWorker(const SeatPurpose &purpose,
                                                 UniqueFd app,
                                                 UniqueFd channel) {
  // The descriptors are closed when this returns, sent or not.
  return Request(seat::Encode(seat::StartWorkerOut{app.Get(), channel.Get()}),
                 purpose);
}

std::expected<void, int> SeatClient::Signal(const SeatPurpose &purpose,
                                            const seat::Signal &signal) {
  return Request(seat::Encode(signal), purpose);
}

std::expected<void, int> SeatClient::StartApp(const SeatPurpose &purpose,
                                              const std::string &title) {
  return Request(seat::Encode(seat::StartApp{title}), purpose);
}

void SeatClient::GiveBack(std::uint32_t handle) {
  if (!Request(seat::Encode(seat::Close{handle}), std::nullopt)) {
    return;
  }
  const auto answer = AwaitOwnAnswer();
  if (answer && !std::holds_alternative<seat::Reply>(*answer)) {
    lost_ = true;
  }
}

void SeatClient::Close(SeatDevice device) { GiveBack(device.handle); }

std::expected<int, int> SeatClient::OpenRestricted(const std::string &path,
                                                   int flags) {
  auto device = Open(path, flags);
  if (!device) {
    return std::unexpected(device.error());
  }
  const int fd = device->fd.Release();
  restricted_[fd] = device->handle;
  return fd;
}

void SeatClient::CloseRestricted(int fd) {
  const auto found = restricted_.find(fd);
  if (found != restricted_.end()) {
    GiveBack(found->second);
    restricted_.erase(found);
  }
  ::close(fd);
}

}  // namespace solibre::display
