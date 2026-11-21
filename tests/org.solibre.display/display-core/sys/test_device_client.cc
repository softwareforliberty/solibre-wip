// Covers: seat-helper-split R16, R18, R27
//
// The core's device client against device helpers played by processes of their
// own: `open` and `close` with their replies, a refusal's errno, `ENODEV` with
// no connection, the generations that make an older connection's descriptors
// the core's alone to close (R18), an end found inside `OpenRestricted` given
// by the next `TakeChange()` with the socket open until it is unwatched and
// the pidfd after it, a reply not in by 250 ms as a protocol error, and a
// helper that sends `stopping` and exits with an `open` unread judged a stop.
#include "sys/device_client.h"

#include <fcntl.h>

#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "../../../support/check.h"
#include "../../expect.h"
#include "../../scratch_tree.h"
#include "failed_with.h"
#include "forked_helper.h"
#include "listening_helper.h"
#include "open_path.h"
#include "protocol/devices.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"
#include "sys/clock.h"
#include "sys/helper_connection.h"
#include "sys/helper_read.h"

// The values below are the spec's own: errnos, times and flags.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace devices = solibre::display::protocol::devices;
using solibre::display::AcceptCore;
using solibre::display::DescriptorFlags;
using solibre::display::DeviceClient;
using solibre::display::DevicesInterface;
using solibre::display::FailedWith;
using solibre::display::ForkedHelper;
using solibre::display::Greet;
using solibre::display::HelperBody;
using solibre::display::HelperChange;
using solibre::display::ListeningHelper;
using solibre::display::OpenPath;
using solibre::display::Reached;
using solibre::display::RunOn;
using solibre::display::RunTreeCases;
using solibre::display::ScratchTree;
using solibre::display::StoppingPacket;
using solibre::display::UniqueFd;
using solibre::display::testing::Expect;

using Change = HelperChange::Kind;
using Clock = std::chrono::steady_clock;

constexpr int kReadWrite = O_RDWR;

// A reply of the helper.
void Reply(const UniqueFd &connection, devices::ReplyStatus status,
           std::uint32_t value) {
  solibre::display::SendPacket(connection,
                               devices::Encode(devices::Reply{status, value}));
}

// What the core asked, as the helper decodes it; nothing at the end.
std::optional<devices::FromCore> Next(const UniqueFd &connection) {
  return solibre::display::NextRequest(
      connection, [](solibre::display::Incoming &&incoming) {
        return devices::DecodeFromCore(std::move(incoming));
      });
}

// The helper that serves `open` and `close` until it is killed: an `opened`
// whose handle counts the requests it has had, with a descriptor of
// `/dev/null`, and `ok` for a `close`; a path with `refuse` in it is refused
// with `EACCES`.
HelperBody Serves() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<DevicesInterface>(connection);
    std::uint32_t requests = 0;
    while (const auto request = Next(connection)) {
      ++requests;
      if (const auto *open = std::get_if<devices::Open>(&*request)) {
        if (open->path.find("refuse") != std::string::npos) {
          Reply(connection, devices::ReplyStatus::kError, EACCES);
          continue;
        }
        const UniqueFd descriptor(OpenPath("/dev/null", O_RDONLY));
        solibre::display::SendPacket(
            connection,
            devices::Encode(devices::OpenedOut{requests, descriptor.Get()}));
      } else {
        Reply(connection, devices::ReplyStatus::kOk, 0);
      }
    }
    RunOn();
  };
}

// Greets, reads one request, closes the connection and runs on.
HelperBody ClosesOnTheFirstRequest() {
  return [](const ListeningHelper &helper) {
    UniqueFd connection = AcceptCore(helper);
    Greet<DevicesInterface>(connection);
    static_cast<void>(Next(connection));
    connection.Reset();
    RunOn();
  };
}

// Greets, reads one request and never answers it.
HelperBody NeverReplies() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<DevicesInterface>(connection);
    static_cast<void>(Next(connection));
    RunOn();
  };
}

// Greets, waits for a request to arrive, and sends `stopping` and ends with
// the request unread.
HelperBody StopsWithAnOpenUnread() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<DevicesInterface>(connection);
    solibre::display::WaitReadable(connection.Get());
    solibre::display::SendOutgoing(connection, StoppingPacket());
  };
}

// Greets, sends `stopping`, closes the connection and runs on.
HelperBody StopsAndRunsOn() {
  return [](const ListeningHelper &helper) {
    UniqueFd connection = AcceptCore(helper);
    Greet<DevicesInterface>(connection);
    solibre::display::SendOutgoing(connection, StoppingPacket());
    connection.Reset();
    RunOn();
  };
}

// Greets, sends a reply nobody asked for, and runs on.
HelperBody SendsAnUnaskedReply() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<DevicesInterface>(connection);
    Reply(connection, devices::ReplyStatus::kOk, 0);
    RunOn();
  };
}

// Greets, sends `stopping` and then a reply, and runs on.
HelperBody SendsAReplyAfterStopping() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<DevicesInterface>(connection);
    solibre::display::SendOutgoing(connection, StoppingPacket());
    Reply(connection, devices::ReplyStatus::kOk, 0);
    RunOn();
  };
}

// Greets, waits for a request, answers it with `stopping` and then a reply,
// and runs on.
HelperBody SendsAReplyAfterStoppingToARequest() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<DevicesInterface>(connection);
    solibre::display::WaitReadable(connection.Get());
    solibre::display::SendOutgoing(connection, StoppingPacket());
    Reply(connection, devices::ReplyStatus::kOk, 0);
    RunOn();
  };
}

// Greets, sends bytes no decoder accepts, and runs on.
HelperBody SendsGarbage() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<DevicesInterface>(connection);
    solibre::display::Outgoing garbage;
    garbage.bytes = {static_cast<std::byte>(0xff)};
    solibre::display::SendOutgoing(connection, garbage);
    RunOn();
  };
}

// Sends a `hello` that agrees no version with the core's, and runs on.
HelperBody SaysAHelloOfAnotherVersion() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    solibre::display::SendOutgoing(connection,
                                   solibre::display::HelloPacket(7, 8));
    RunOn();
  };
}

// Greets, closes the connection and runs on.
HelperBody ClosesAtOnce() {
  return [](const ListeningHelper &helper) {
    UniqueFd connection = AcceptCore(helper);
    Greet<DevicesInterface>(connection);
    connection.Reset();
    RunOn();
  };
}

// A client connected to the helper at `path`, the tests' clock being the
// system's.
std::unique_ptr<DeviceClient> Connected(const std::string &path) {
  auto client = DeviceClient::Create(path);
  Expect(client.has_value());
  if (!client) {
    return nullptr;
  }
  Expect((*client)->ConnectAtStart(solibre::display::NowMs()).has_value());
  return *std::move(client);
}

bool IsOpen(int fd) { return DescriptorFlags(fd) != -1; }

void TestAHelloOfAnotherVersionAtTheStartIsAProtocolError(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, SaysAHelloOfAnotherVersion());
  auto client = DeviceClient::Create(path);
  Expect(client.has_value());
  if (!client) {
    return;
  }
  Expect(
      FailedWith((*client)->ConnectAtStart(solibre::display::NowMs()), EPROTO));
  const HelperChange change = (*client)->TakeChange();
  Expect(change.kind == Change::kProtocolError);
  Expect(!change.problem.empty());
}

void TestAnOpenGivesTheDescriptorItsHandleAndItsGeneration(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, Serves());
  const auto client = Connected(path);
  auto device = client->Open("/virtual/devices/dri/card0", kReadWrite);
  Expect(device.has_value());
  if (device) {
    Expect(device->handle == 1);
    Expect(device->generation == 1);
    Expect(device->fd.Valid());
    Expect((DescriptorFlags(device->fd.Get()) & FD_CLOEXEC) != 0);
  }
  Expect(client->TakeChange().kind == Change::kNone);
}

void TestACloseGivesTheDeviceBackAndTheDescriptorIsClosed(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, Serves());
  const auto client = Connected(path);
  auto device = client->Open("/virtual/devices/dri/card0", kReadWrite);
  Expect(device.has_value());
  if (!device) {
    return;
  }
  const int fd = device->fd.Get();
  client->Close(*std::move(device));
  Expect(!IsOpen(fd));
  // The `close` was a request and was answered: the next handle counts it.
  const auto next = client->Open("/virtual/devices/input/event3", kReadWrite);
  Expect(next.has_value() && next->handle == 3);
  Expect(client->TakeChange().kind == Change::kNone);
}

void TestARefusedOpenGivesTheHelpersErrno(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, Serves());
  const auto client = Connected(path);
  Expect(FailedWith(client->Open("/refuse", kReadWrite), EACCES));
  Expect(client->TakeChange().kind == Change::kNone);
}

void TestAPathTheProtocolCannotCarryGivesAnErrnoAndSendsNothing(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, Serves());
  const auto client = Connected(path);
  Expect(FailedWith(client->Open(std::string(256, 'x'), kReadWrite),
                    ENAMETOOLONG));
  Expect(FailedWith(client->Open("", kReadWrite), EINVAL));
  // Nothing was sent: the first request the helper counts is this one.
  const auto device = client->Open("/virtual/devices/dri/card0", kReadWrite);
  Expect(device.has_value() && device->handle == 1);
}

void TestWithNoConnectionAnOpenGivesEnodev(const ScratchTree &tree) {
  auto client = DeviceClient::Create(tree.Root() + "/none");
  Expect(client.has_value());
  if (client) {
    Expect(FailedWith((*client)->Open("/virtual/devices/dri/card0", kReadWrite),
                      ENODEV));
    Expect(FailedWith((*client)->OpenRestricted("/x", kReadWrite), ENODEV));
    Expect((*client)->TakeChange().kind == Change::kNone);
  }
}

void TestRestrictedDescriptorsAreGivenBackByDescriptorAndOthersJustClosed(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, Serves());
  const auto client = Connected(path);
  const auto fd =
      client->OpenRestricted("/virtual/devices/input/event3", kReadWrite);
  Expect(fd.has_value());
  if (!fd) {
    return;
  }
  Expect(IsOpen(*fd));
  client->CloseRestricted(*fd);
  Expect(!IsOpen(*fd));
  // A descriptor it does not know is closed, and the helper is not told.
  const int unknown = OpenPath("/dev/null", O_RDONLY);
  client->CloseRestricted(unknown);
  Expect(!IsOpen(unknown));
  // The helper counted the open and the close of the first, and nothing else.
  const auto next = client->Open("/virtual/devices/dri/card0", kReadWrite);
  Expect(next.has_value() && next->handle == 3);
}

// R18: a descriptor an older connection opened is closed locally, with no
// `close` for the helper that now runs, which never gave it.
void TestADeviceOfAnOlderConnectionIsClosedLocallyWithNoClose(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  auto first = std::make_unique<ForkedHelper>(path, 4, Serves());
  const auto client = Connected(path);
  client->Survive();
  auto old_device = client->Open("/virtual/devices/dri/card0", kReadWrite);
  Expect(old_device.has_value());
  auto restricted =
      client->OpenRestricted("/virtual/devices/input/event3", kReadWrite);
  Expect(restricted.has_value());
  first->Kill();
  client->OnReadable();
  Expect(client->TakeChange().kind == Change::kEnded);
  client->SocketUnwatched();
  Expect(client->OnPidFd().kind == Reached::Kind::kCrashed);
  client->PidFdUnwatched();
  const ForkedHelper second(path, 4, Serves());
  Expect(client->OnTimer().kind == Reached::Kind::kConnected);
  Expect(client->Generation() == 2);
  if (!old_device || !restricted) {
    return;
  }
  const int old_fd = old_device->fd.Get();
  client->Close(*std::move(old_device));
  client->CloseRestricted(*restricted);
  Expect(!IsOpen(old_fd));
  Expect(!IsOpen(*restricted));
  // The new helper has had no request: the next handle is the first.
  const auto device = client->Open("/virtual/devices/dri/card0", kReadWrite);
  Expect(device.has_value());
  Expect(device && device->handle == 1 && device->generation == 2);
}

void TestAnEndFoundInsideOpenRestrictedIsGivenByTheNextTakeChange(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, ClosesOnTheFirstRequest());
  const auto client = Connected(path);
  client->Survive();
  Expect(FailedWith(
      client->OpenRestricted("/virtual/devices/input/event3", kReadWrite),
      ENODEV));
  // The change is kept for `display.cc`, which takes it after the callback.
  const HelperChange change = client->TakeChange();
  Expect(change.kind == Change::kEnded);
  Expect(client->TakeChange().kind == Change::kNone);
  // With the connection ended, an `open` gives `ENODEV` without sending.
  Expect(FailedWith(client->Open("/x", kReadWrite), ENODEV));
}

void TestTheSocketStaysOpenUntilItIsUnwatchedAndThePidfdAfterIt(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, ClosesOnTheFirstRequest());
  const auto client = Connected(path);
  client->Survive();
  Expect(FailedWith(client->Open("/virtual/devices/dri/card0", kReadWrite),
                    ENODEV));
  Expect(client->TakeChange().kind == Change::kEnded);
  Expect(client->Fd() >= 0);
  Expect(client->PidFd() >= 0);
  client->SocketUnwatched();
  Expect(client->Fd() == -1);
  Expect(client->PidFd() >= 0);
  client->PidFdUnwatched();
  Expect(client->PidFd() == -1);
}

void TestAReplyNotInBy250MillisecondsIsAProtocolError(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, NeverReplies());
  const auto client = Connected(path);
  const auto start = Clock::now();
  const auto device = client->Open("/virtual/devices/dri/card0", kReadWrite);
  const auto waited = Clock::now() - start;
  Expect(FailedWith(device, ETIMEDOUT));
  Expect(waited >= std::chrono::milliseconds(250));
  Expect(waited < std::chrono::milliseconds(1000));
  const HelperChange change = client->TakeChange();
  Expect(change.kind == Change::kProtocolError);
  Expect(change.problem == "no reply within 250 ms");
}

void TestAHelperThatStopsWithAnOpenUnreadIsJudgedAStop(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, StopsWithAnOpenUnread());
  const auto client = Connected(path);
  client->Survive();
  Expect(FailedWith(client->Open("/virtual/devices/dri/card0", kReadWrite),
                    ENODEV));
  Expect(client->TakeChange().kind == Change::kStopped);
}

void TestAnEndBeforeTheScreenIsHeldIsAStopWhateverTheHelperDid(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, ClosesOnTheFirstRequest());
  const auto client = Connected(path);
  Expect(FailedWith(client->Open("/virtual/devices/dri/card0", kReadWrite),
                    ENODEV));
  Expect(client->TakeChange().kind == Change::kStopped);
}

void TestAFailedSendFindsTheEnd(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, ClosesAtOnce());
  const auto client = Connected(path);
  client->Survive();
  // Wait until the helper has closed: its end of the connection is readable.
  Expect(solibre::display::PollReadable(client->Fd(), 2000));
  Expect(FailedWith(client->Open("/virtual/devices/dri/card0", kReadWrite),
                    ENODEV));
  Expect(client->TakeChange().kind == Change::kEnded);
}

void TestAnEndIsFoundOnceWhateverReadsFollow(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, ClosesAtOnce());
  const auto client = Connected(path);
  client->Survive();
  Expect(solibre::display::PollReadable(client->Fd(), 2000));
  client->OnReadable();
  Expect(client->TakeChange().kind == Change::kEnded);
  // The socket stays open and readable until it is unwatched.
  client->OnReadable();
  Expect(client->TakeChange().kind == Change::kNone);
}

void TestOnReadableTakesStoppingAndTheEnd(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, StopsAndRunsOn());
  const auto client = Connected(path);
  client->Survive();
  // The helper sends `stopping` and closes: the end may follow a read later.
  HelperChange change;
  for (int reads = 0; reads < 50 && change.kind == Change::kNone; ++reads) {
    Expect(solibre::display::PollReadable(client->Fd(), 2000));
    client->OnReadable();
    change = client->TakeChange();
  }
  Expect(change.kind == Change::kStopped);
}

void TestAMessageNobodyAskedForIsAProtocolError(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, SendsAnUnaskedReply());
  const auto client = Connected(path);
  Expect(solibre::display::PollReadable(client->Fd(), 2000));
  client->OnReadable();
  const HelperChange change = client->TakeChange();
  Expect(change.kind == Change::kProtocolError);
  Expect(!change.problem.empty());
}

void TestAPacketTheDecoderRejectsIsAProtocolError(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, SendsGarbage());
  const auto client = Connected(path);
  Expect(solibre::display::PollReadable(client->Fd(), 2000));
  client->OnReadable();
  const HelperChange change = client->TakeChange();
  Expect(change.kind == Change::kProtocolError);
  Expect(!change.problem.empty());
}

// R16: `stopping` is the last message a helper sends, so any other after it
// is a protocol error.
void TestAMessageAfterStoppingIsAProtocolError(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, SendsAReplyAfterStopping());
  const auto client = Connected(path);
  // The two messages may come in two reads.
  HelperChange change;
  for (int reads = 0; reads < 20 && change.kind == Change::kNone; ++reads) {
    Expect(solibre::display::PollReadable(client->Fd(), 2000));
    client->OnReadable();
    change = client->TakeChange();
  }
  Expect(change.kind == Change::kProtocolError);
  Expect(change.problem == "a message after stopping");
}

// R16: a reply that follows `stopping` while a request waits for its answer is
// not the answer.
void TestAReplyAfterStoppingIsNotTheAnswerToARequest(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/devices";
  const ForkedHelper helper(path, 4, SendsAReplyAfterStoppingToARequest());
  const auto client = Connected(path);
  Expect(FailedWith(client->Open("/virtual/devices/dri/card0", kReadWrite),
                    EPROTO));
  const HelperChange change = client->TakeChange();
  Expect(change.kind == Change::kProtocolError);
  Expect(change.problem == "a message after stopping");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestAHelloOfAnotherVersionAtTheStartIsAProtocolError,
       TestAnOpenGivesTheDescriptorItsHandleAndItsGeneration,
       TestACloseGivesTheDeviceBackAndTheDescriptorIsClosed,
       TestARefusedOpenGivesTheHelpersErrno,
       TestAPathTheProtocolCannotCarryGivesAnErrnoAndSendsNothing,
       TestWithNoConnectionAnOpenGivesEnodev,
       TestRestrictedDescriptorsAreGivenBackByDescriptorAndOthersJustClosed,
       TestADeviceOfAnOlderConnectionIsClosedLocallyWithNoClose,
       TestAnEndFoundInsideOpenRestrictedIsGivenByTheNextTakeChange,
       TestTheSocketStaysOpenUntilItIsUnwatchedAndThePidfdAfterIt,
       TestAReplyNotInBy250MillisecondsIsAProtocolError,
       TestAHelperThatStopsWithAnOpenUnreadIsJudgedAStop,
       TestAnEndBeforeTheScreenIsHeldIsAStopWhateverTheHelperDid,
       TestAFailedSendFindsTheEnd,
       TestAnEndIsFoundOnceWhateverReadsFollow,
       TestOnReadableTakesStoppingAndTheEnd,
       TestAMessageNobodyAskedForIsAProtocolError,
       TestAPacketTheDecoderRejectsIsAProtocolError,
       TestAMessageAfterStoppingIsAProtocolError,
       TestAReplyAfterStoppingIsNotTheAnswerToARequest});
  return check_status();
}
