// Covers: seat-helper-split R3, R4, R27, R35
//
// The device helper's service over a fake port and socket pairs: the packets it
// sends decode with the devices interface's decoders, a packet the decoder
// rejects ends the connection, the devices are taken back when the connection
// ends, and a fatal exit takes nothing back.
#include "sys/service.h"

#include <sys/socket.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../../expect.h"
#include "../../socket_io.h"
#include "../fake_ops.h"
#include "helper-common/sys/serve.h"
#include "protocol/devices.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"

// The values below are the spec's own: errnos and flags.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::testing::Expect;
namespace devices = solibre::display::protocol::devices;
using solibre::display::DeviceService;
using solibre::display::FakeOps;
using solibre::display::Incoming;
using solibre::display::Reaction;
using solibre::display::UniqueFd;

constexpr std::uint32_t kReadWrite = 2;
constexpr std::size_t kLargest = 512;

constexpr std::string_view kDevicesFolder =
    solibre::display::kFakeDevicesFolder;

// The packet the core would send for a message.
template <typename Message>
Incoming FromCore(const Message &message) {
  auto packet = devices::Encode(message);
  Expect(packet.has_value());
  Incoming incoming;
  if (packet) {
    incoming.bytes = std::move(packet->bytes);
  }
  return incoming;
}

// What the core reads of a reaction's one packet, sent over a socket pair.
std::expected<devices::FromHelper, solibre::display::DecodeError> ReadOne(
    const Reaction &reaction) {
  Expect(reaction.send.size() == 1);
  std::array<int, 2> pair{};
  Expect(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair.data()) ==
         0);
  const UniqueFd helper(pair[0]);
  const UniqueFd core(pair[1]);
  Expect(
      solibre::display::Send(helper.Get(), reaction.send.front()).has_value());
  auto received = solibre::display::ReceivePacket(core.Get(), kLargest);
  Expect(received.has_value());
  if (!received) {
    return std::unexpected(solibre::display::DecodeError{"nothing"});
  }
  return devices::DecodeFromHelper(*std::move(received));
}

// Greets the service as the core does, after the helper's own `hello`.
void Connect(DeviceService &service) {
  static_cast<void>(service.Hello());
  const Reaction reaction = service.Receive(FromCore(devices::Hello{1, 1}));
  Expect(reaction.send.empty());
  Expect(!reaction.end);
}

void TestHelloIsTheHelpersHelloOverTheSocket() {
  FakeOps ops;
  DeviceService service(ops, kDevicesFolder);
  const Reaction reaction = service.Hello();
  Expect(!reaction.end);
  const auto read = ReadOne(reaction);
  Expect(read.has_value());
  if (read) {
    const auto *hello = std::get_if<devices::Hello>(&*read);
    Expect(hello != nullptr);
    if (hello != nullptr) {
      Expect(hello->min_version == devices::kMinVersion);
      Expect(hello->max_version == devices::kMaxVersion);
    }
  }
}

void TestAnOpenGivesOpenedWithAWorkingDescriptor() {
  FakeOps ops;
  ops.UseRealDescriptors();
  DeviceService service(ops, kDevicesFolder);
  Connect(service);
  const Reaction reaction = service.Receive(FromCore(
      devices::Open{kReadWrite, std::string(solibre::display::kFakeCard)}));
  Expect(!reaction.end);
  Expect(!reaction.fatal);
  Expect(reaction.send.size() == 1);
  std::array<int, 2> pair{};
  Expect(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair.data()) ==
         0);
  const UniqueFd helper(pair[0]);
  const UniqueFd core(pair[1]);
  if (reaction.send.size() == 1) {
    Expect(solibre::display::Send(helper.Get(), reaction.send.front())
               .has_value());
  }
  auto received = solibre::display::ReceivePacket(core.Get(), kLargest);
  Expect(received.has_value());
  if (received) {
    auto decoded = devices::DecodeFromHelper(*std::move(received));
    Expect(decoded.has_value());
    const auto *opened =
        decoded ? std::get_if<devices::Opened>(&*decoded) : nullptr;
    Expect(opened != nullptr);
    if (opened != nullptr) {
      Expect(opened->handle == 1);
      Expect(opened->descriptor.Valid());
    }
  }
}

void TestARefusedOpenGivesAnErrorReply() {
  FakeOps ops;
  DeviceService service(ops, kDevicesFolder);
  Connect(service);
  const Reaction reaction =
      service.Receive(FromCore(devices::Open{kReadWrite, "/etc/passwd"}));
  const auto read = ReadOne(reaction);
  Expect(read.has_value());
  if (read) {
    const auto *reply = std::get_if<devices::Reply>(&*read);
    Expect(reply != nullptr);
    if (reply != nullptr) {
      Expect(reply->status == devices::ReplyStatus::kError);
      Expect(reply->value == static_cast<std::uint32_t>(EACCES));
    }
  }
}

void TestAPacketTheDecoderRejectsEndsTheConnection() {
  FakeOps ops;
  DeviceService service(ops, kDevicesFolder);
  Connect(service);
  Incoming garbage;
  garbage.bytes = {static_cast<std::byte>(0xff)};
  const Reaction reaction = service.Receive(std::move(garbage));
  Expect(reaction.end);
  Expect(reaction.send.empty());
}

void TestAPacketBeforeAnyConnectionEndsIt() {
  FakeOps ops;
  DeviceService service(ops, kDevicesFolder);
  const Reaction reaction = service.Receive(FromCore(devices::Hello{1, 1}));
  Expect(reaction.end);
}

void TestAMessageThatIsNotHelloFirstEndsTheConnection() {
  FakeOps ops;
  DeviceService service(ops, kDevicesFolder);
  static_cast<void>(service.Hello());
  const Reaction reaction = service.Receive(FromCore(devices::Close{1}));
  Expect(reaction.end);
}

void TestStoppingSendsStoppingAndTakesNothingBack() {
  FakeOps ops;
  DeviceService service(ops, kDevicesFolder);
  Connect(service);
  static_cast<void>(service.Receive(FromCore(
      devices::Open{kReadWrite, std::string(solibre::display::kFakeCard)})));
  const Reaction reaction = service.Stopping();
  const auto read = ReadOne(reaction);
  Expect(read.has_value());
  if (read) {
    Expect(std::get_if<devices::Stopping>(&*read) != nullptr);
  }
  Expect(ops.TakenBack().empty());
}

void TestTheDevicesAreTakenBackWhenTheConnectionEnds() {
  FakeOps ops;
  ops.FailTakeBack(2, EIO);
  DeviceService service(ops, kDevicesFolder);
  Connect(service);
  static_cast<void>(service.Receive(FromCore(
      devices::Open{kReadWrite, std::string(solibre::display::kFakeCard)})));
  static_cast<void>(service.Receive(FromCore(
      devices::Open{kReadWrite, std::string(solibre::display::kFakeEvent)})));
  const std::vector<std::string> lines = service.Ended();
  Expect(ops.TakenBack() == (std::vector<std::uint32_t>{1, 2}));
  Expect(lines.size() == 1);
  // The next connection starts with nothing held.
  Expect(service.Ended().empty());
  Expect(ops.TakenBack().size() == 2);
}

void TestEndedWithNoConnectionHasNothingToTakeBack() {
  FakeOps ops;
  DeviceService service(ops, kDevicesFolder);
  Expect(service.Ended().empty());
  Expect(ops.TakenBack().empty());
}

void TestAFatalExitTakesNothingBack() {
  FakeOps ops;
  DeviceService service(ops, kDevicesFolder);
  Connect(service);
  static_cast<void>(service.Receive(FromCore(
      devices::Open{kReadWrite, std::string(solibre::display::kFakeCard)})));
  ops.FailOpenMadeLater(EACCES, "/virtual/devices/input");
  const Reaction reaction = service.Receive(FromCore(
      devices::Open{kReadWrite, std::string(solibre::display::kFakeEvent)}));
  Expect(reaction.fatal);
  Expect(reaction.send.empty());
  Expect(reaction.lines ==
         std::vector<std::string>{"device-helper: /virtual/devices/input was "
                                  "made after its start"});
  // The helper ends here: nothing was revoked, and nothing after it is.
  Expect(ops.TakenBack().empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestHelloIsTheHelpersHelloOverTheSocket();
  TestAnOpenGivesOpenedWithAWorkingDescriptor();
  TestARefusedOpenGivesAnErrorReply();
  TestAPacketTheDecoderRejectsEndsTheConnection();
  TestAPacketBeforeAnyConnectionEndsIt();
  TestAMessageThatIsNotHelloFirstEndsTheConnection();
  TestStoppingSendsStoppingAndTakesNothingBack();
  TestTheDevicesAreTakenBackWhenTheConnectionEnds();
  TestEndedWithNoConnectionHasNothingToTakeBack();
  TestAFatalExitTakesNothingBack();
  return check_status();
}
