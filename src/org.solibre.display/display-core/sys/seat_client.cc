// The seat client's system calls.
#include "sys/seat_client.h"

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "shared/protocol.h"
#include "shared/unique_fd.h"
#include "sys/clock.h"

namespace solibre::display {

namespace {

/// A reply's bytes and the descriptors it carried, which the caller owns.
struct ReplyMessage {
  std::vector<std::byte> bytes;
  std::vector<UniqueFd> descriptors;
  bool damaged = false;  // Cut short, or its control data was.
  bool closed = false;   // The helper hung up or the read failed.
};

// The control buffer's room for descriptors: one more than the protocol
// allows, so that a second one shows.
constexpr std::size_t kMostDescriptors = 2;

// The socket calls take the system's generic byte and address types and a
// control buffer laid out by macros.
// NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-bounds-array-to-pointer-decay,misc-include-cleaner)

ReplyMessage ReceiveReply(int socket) {
  std::array<std::byte, kReplySize + 1> buffer{};
  alignas(cmsghdr) std::array<char, CMSG_SPACE(sizeof(int) * kMostDescriptors)>
      control{};
  iovec vector{buffer.data(), buffer.size()};
  msghdr header{};
  header.msg_iov = &vector;
  header.msg_iovlen = 1;
  header.msg_control = control.data();
  header.msg_controllen = control.size();
  ssize_t got = ::recvmsg(socket, &header, MSG_CMSG_CLOEXEC);
  while (got == -1 && errno == EINTR) {
    got = ::recvmsg(socket, &header, MSG_CMSG_CLOEXEC);
  }
  ReplyMessage received;
  received.closed = got <= 0;
  const auto length = static_cast<std::ptrdiff_t>(std::max<ssize_t>(got, 0));
  received.bytes.assign(buffer.begin(), buffer.begin() + length);
  received.damaged = (header.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) != 0;
  // The helper sends one control message at most: the first is the one that
  // counts, and a longer one is `damaged` by `MSG_CTRUNC`.
  const cmsghdr *const message = CMSG_FIRSTHDR(&header);
  if (message != nullptr && message->cmsg_level == SOL_SOCKET &&
      message->cmsg_type == SCM_RIGHTS) {
    std::vector<int> fds((message->cmsg_len - CMSG_LEN(0)) / sizeof(int));
    std::memcpy(fds.data(), CMSG_DATA(message), fds.size() * sizeof(int));
    for (const int fd : fds) {
      received.descriptors.emplace_back(fd);
    }
  }
  return received;
}

// NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-bounds-array-to-pointer-decay,misc-include-cleaner)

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
    if (::connect(socket.Get(), generic, sizeof(address)) == 0) {
      return Adopt(std::move(socket));
    }
    const int error = errno;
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

bool SeatClient::Send(const std::byte *bytes, std::size_t size) {
  const ssize_t put = ::send(socket_.Get(), bytes, size, MSG_NOSIGNAL);
  if (put != static_cast<ssize_t>(size)) {
    lost_ = true;
    return false;
  }
  return true;
}

std::expected<SeatDevice, int> SeatClient::Open(const std::string &path,
                                                int flags) {
  const auto request =
      EncodeOpen(static_cast<std::uint32_t>(flags & ~O_CLOEXEC), path);
  if (!request) {
    return std::unexpected(path.size() > kMaxPathLength ? ENAMETOOLONG
                                                        : EINVAL);
  }
  if (lost_ || !Send(request->data(), request->size())) {
    return std::unexpected(ENODEV);
  }
  ReplyMessage received = ReceiveReply(socket_.Get());
  if (received.closed) {
    lost_ = true;
    return std::unexpected(ENODEV);
  }
  const auto reply =
      received.damaged ? std::nullopt : DecodeReply(received.bytes);
  if (!reply) {
    lost_ = true;
    return std::unexpected(EPROTO);
  }
  if (reply->status != ReplyStatus::kOk) {
    return std::unexpected(static_cast<int>(reply->value));
  }
  if (received.descriptors.size() != 1) {
    return std::unexpected(EPROTO);
  }
  return SeatDevice{std::move(received.descriptors.front()), reply->value};
}

void SeatClient::GiveBack(std::uint32_t handle) {
  if (lost_) {
    return;
  }
  const auto request = EncodeClose(handle);
  if (!Send(request.data(), request.size())) {
    return;
  }
  if (ReceiveReply(socket_.Get()).closed) {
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
