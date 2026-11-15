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
      if (client->Handshake()) {
        return client;
      }
      // A helper that is ending closes the connection before its `hello`:
      // try again, as for a refusal (R16).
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
  std::byte byte{};
  const ssize_t got = ::recv(socket_.Get(), &byte, 1, MSG_PEEK | MSG_DONTWAIT);
  // A read that does not wait is never interrupted, so EAGAIN is all that
  // says nothing came.
  const bool nothing_yet = got == -1 && errno == EAGAIN;
  if (!nothing_yet) {
    // A hang-up, an error, or a message that no request asked for.
    lost_ = true;
  }
  return lost_;
}

bool SeatClient::Send(const std::expected<Outgoing, EncodeError> &packet) {
  if (!packet || !solibre::display::Send(socket_.Get(), *packet)) {
    lost_ = true;
    return false;
  }
  return true;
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
bool SeatClient::Handshake() {
  const auto message = Read();
  if (!message) {
    return false;
  }
  const auto *hello = std::get_if<seat::Hello>(&*message);
  if (hello == nullptr || !seat::Agree(*hello)) {
    lost_ = true;
    return false;
  }
  return Send(seat::Encode(seat::Hello{seat::kMinVersion, seat::kMaxVersion}));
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
  if (lost_ || !Send(request)) {
    return std::unexpected(ENODEV);
  }
  auto answer = Read();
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

void SeatClient::GiveBack(std::uint32_t handle) {
  if (lost_ || !Send(seat::Encode(seat::Close{handle}))) {
    return;
  }
  const auto answer = Read();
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
