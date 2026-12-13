// Covers: gui-toolchain R23, R24
//
// The kernel's uevent socket: a second socket of the same kind stands in for
// the sender, as the kernel's own events can't be made in a test.
#include <fcntl.h>
#include <linux/netlink.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "../../../../../tests/support/check.h"
#include "core/ports.h"
#include "sys/netlink.h"
#include "sys/unique_fd.h"

namespace {

using solibre::udev::NetlinkSource;
using solibre::udev::UniqueFd;

// A message longer than the source's buffer.
constexpr std::size_t kOversized = 20000;

// The kernel's group for uevents, and no group at all.
constexpr unsigned kKernelGroup = 1;
constexpr unsigned kNoGroup = 0;

// Opens a source that hears no group, so only the test's messages reach it.
NetlinkSource OpenQuiet() {
  auto source = NetlinkSource::Open(kNoGroup);
  CHECK(source.has_value());
  return std::move(*source);
}

// A netlink address as the socket calls take it.
const sockaddr *Generic(const sockaddr_nl &address) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<const sockaddr *>(&address);
}

// The address of the socket `fd`.
sockaddr_nl AddressOf(int fd) {
  sockaddr_nl address{};
  socklen_t length = sizeof(address);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  ::getsockname(fd, reinterpret_cast<sockaddr *>(&address), &length);
  return address;
}

// Whether this identity may send to another socket's port. The kernel allows it
// to root with CAP_NET_ADMIN alone, so the cases that send are skipped for the
// non-root identity of Q3, which still runs the others.
bool MaySend() {
  const NetlinkSource target = OpenQuiet();
  const UniqueFd sender(
      ::socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_KOBJECT_UEVENT));
  sockaddr_nl address = AddressOf(target.Fd());
  address.nl_groups = 0;
  return sender.Valid() && ::sendto(sender.Get(), "x", 1, 0, Generic(address),
                                    sizeof(address)) == 1;
}

// Sends `message` from a socket of its own to the source's port, and gives
// that socket's port id. The socket stays open until the end of the call.
std::uint32_t SendTo(const NetlinkSource &source, std::string_view message) {
  const UniqueFd sender(
      ::socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_KOBJECT_UEVENT));
  CHECK(sender.Valid());
  sockaddr_nl own{};
  own.nl_family = AF_NETLINK;
  CHECK(::bind(sender.Get(), Generic(own), sizeof(own)) == 0);
  sockaddr_nl target = AddressOf(source.Fd());
  target.nl_groups = 0;
  const ssize_t sent = ::sendto(sender.Get(), message.data(), message.size(), 0,
                                Generic(target), sizeof(target));
  CHECK(sent == static_cast<ssize_t>(message.size()));
  return AddressOf(sender.Get()).nl_pid;
}

// What a receive gave, with the bytes copied out of the source's buffer.
struct Got {
  bool failed = false;
  bool present = false;
  std::string bytes;
  std::uint32_t sender = 0;
  bool truncated = false;
};

Got Next(NetlinkSource &source) {
  const auto result = source.Receive();
  Got got;
  if (!result.has_value()) {
    got.failed = true;
    return got;
  }
  const std::optional<solibre::udev::Datagram> &datagram = *result;
  if (datagram.has_value()) {
    got.present = true;
    got.bytes = std::string(datagram->bytes);
    got.sender = datagram->sender;
    got.truncated = datagram->truncated;
  }
  return got;
}

void TestTheSocketIsNonBlockingAndCloseOnExec() {
  const NetlinkSource source = OpenQuiet();
  CHECK(source.Fd() >= 0);
  CHECK((::fcntl(source.Fd(), F_GETFL) & O_NONBLOCK) != 0);
  CHECK((::fcntl(source.Fd(), F_GETFD) & FD_CLOEXEC) != 0);
}

void TestTheSocketIsBoundToTheGroupGiven() {
  const auto kernel = NetlinkSource::Open(kKernelGroup);
  CHECK(kernel.has_value());
  if (kernel.has_value()) {
    CHECK(AddressOf(kernel->Fd()).nl_groups == kKernelGroup);
  }
  const NetlinkSource quiet = OpenQuiet();
  CHECK(AddressOf(quiet.Fd()).nl_groups == kNoGroup);
}

void TestNothingPendingIsNotAnError() {
  NetlinkSource source = OpenQuiet();
  const Got got = Next(source);
  CHECK(!got.failed);
  CHECK(!got.present);
}

void TestADatagramShowsItsSenderAndBytes() {
  NetlinkSource source = OpenQuiet();
  const std::uint32_t sender = SendTo(source, "ACTION=add");
  const Got got = Next(source);
  CHECK(got.present);
  CHECK(got.bytes == "ACTION=add");
  CHECK(got.sender != 0);
  CHECK(got.sender == sender);
  CHECK(!got.truncated);
}

void TestAnOversizedDatagramIsTruncated() {
  NetlinkSource source = OpenQuiet();
  SendTo(source, std::string(kOversized, 'x'));
  const Got got = Next(source);
  CHECK(got.present);
  CHECK(got.truncated);
  CHECK(got.bytes.size() < kOversized);
}

void TestDatagramsComeInTheOrderSent() {
  NetlinkSource source = OpenQuiet();
  SendTo(source, "first");
  SendTo(source, "second");
  CHECK(Next(source).bytes == "first");
  CHECK(Next(source).bytes == "second");
  CHECK(!Next(source).present);
}

void TestAStaleErrnoDoesNotChangeWhatArrives() {
  NetlinkSource source = OpenQuiet();
  SendTo(source, "x");
  errno = EINTR;
  CHECK(Next(source).bytes == "x");
  SendTo(source, "y");
  errno = ENOBUFS;
  CHECK(Next(source).bytes == "y");
}

void TestAFailedReceiveGivesItsErrno() {
  NetlinkSource source = OpenQuiet();
  // The descriptor now leads to a file that is not a socket, and is still
  // closed once, by the source.
  // open is variadic.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const int null = ::open("/dev/null", O_RDONLY | O_CLOEXEC);
  CHECK(null >= 0);
  CHECK(::dup2(null, source.Fd()) == source.Fd());
  ::close(null);
  const auto result = source.Receive();
  CHECK(!result.has_value());
  CHECK(result.error() == ENOTSOCK);
}

void TestAMovedSourceKeepsItsSocket() {
  NetlinkSource first = OpenQuiet();
  const int fd = first.Fd();
  NetlinkSource second(std::move(first));
  CHECK(second.Fd() == fd);
  SendTo(second, "moved");
  CHECK(Next(second).bytes == "moved");
}

}  // namespace

int main() {
  TestTheSocketIsNonBlockingAndCloseOnExec();
  TestTheSocketIsBoundToTheGroupGiven();
  TestNothingPendingIsNotAnError();
  TestAFailedReceiveGivesItsErrno();
  // Root must be able to send: a gate container that lost CAP_NET_ADMIN would
  // otherwise skip these cases unseen.
  const bool may_send = MaySend();
  const bool root_sends = ::geteuid() != 0 || may_send;
  CHECK(root_sends);
  if (may_send) {
    TestADatagramShowsItsSenderAndBytes();
    TestAnOversizedDatagramIsTruncated();
    TestDatagramsComeInTheOrderSent();
    TestAStaleErrnoDoesNotChangeWhatArrives();
    TestAMovedSourceKeepsItsSocket();
  }
  return check_status();
}
