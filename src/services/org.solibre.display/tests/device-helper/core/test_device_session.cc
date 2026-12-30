// Covers: seat-helper-split R3, R4, R27, R35; scene-workers R5
//
// The device helper's session against a fake port: the `hello` exchange and
// version agreement, a first message that is not `hello`, `opened` through
// `OpenedOut`, `stopping` first, the take-back on `Finish` with a line for
// each failure, and an open refused for a folder made after the start, which
// is a fatal step with R35's line and no reply.
#include "core/device_session.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../fake_ops.h"
#include "helper-common/core/step.h"
#include "protocol/devices.h"

// The values below are the spec's own: errnos and versions.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace devices = solibre::display::protocol::devices;
using solibre::display::DeviceMessage;
using solibre::display::DeviceSession;
using solibre::display::FakeOps;
using solibre::display::Step;

using DeviceStep = Step<DeviceMessage>;

constexpr std::uint32_t kReadWrite = 2;

// The reason text a fake gives, so that a test sees the errno it came from.
std::string ReasonOf(int error) { return "errno " + std::to_string(error); }

// A session over a fake port, which it borrows.
struct Fixture {
  FakeOps devices;
  DeviceSession session{devices, solibre::display::kFakeDevicesFolder,
                        ReasonOf};
};

// The core's `hello`, which the session must be given first.
DeviceStep Greet(Fixture &fixture) {
  return fixture.session.Receive(
      devices::Hello{.min_version = 1, .max_version = 1});
}

// A request whose step the test does not look at.
void Ask(Fixture &fixture, devices::FromCore &&request) {
  static_cast<void>(fixture.session.Receive(std::move(request)));
}

// The one message a step sends, as the type asked for, or nothing.
template <typename Message>
const Message *Only(const DeviceStep &step) {
  if (step.send.size() != 1) {
    return nullptr;
  }
  return std::get_if<Message>(&step.send.front());
}

void ExpectReply(const DeviceStep &step, devices::ReplyStatus status,
                 std::uint32_t value) {
  const auto *reply = Only<devices::Reply>(step);
  CHECK(reply != nullptr);
  if (reply != nullptr) {
    CHECK(reply->status == status);
    CHECK(reply->value == value);
  }
  CHECK(!step.end);
  CHECK(!step.fatal);
}

void ExpectError(const DeviceStep &step, int error) {
  ExpectReply(step, devices::ReplyStatus::kError,
              static_cast<std::uint32_t>(error));
}

void ExpectEnds(const DeviceStep &step) {
  CHECK(step.end);
  CHECK(!step.fatal);
  CHECK(step.send.empty());
}

void TestBeginSendsTheHelpersHelloFirst() {
  const DeviceStep step = DeviceSession::Begin();
  const auto *hello = Only<devices::Hello>(step);
  CHECK(hello != nullptr);
  if (hello != nullptr) {
    CHECK(hello->min_version == devices::kMinVersion);
    CHECK(hello->max_version == devices::kMaxVersion);
  }
  CHECK(!step.end);
}

void TestACommonVersionIsAgreedAndSendsNothing() {
  Fixture fixture;
  const DeviceStep step = Greet(fixture);
  CHECK(step.send.empty());
  CHECK(!step.end);
}

void TestAWiderRangeThatIncludesTheHelpersVersionIsAgreed() {
  Fixture fixture;
  const DeviceStep step = fixture.session.Receive(
      devices::Hello{.min_version = 1, .max_version = 7});
  CHECK(step.send.empty());
  CHECK(!step.end);
}

void TestNoCommonVersionEndsTheConnection() {
  for (const devices::Hello hello :
       {devices::Hello{.min_version = 2, .max_version = 3},
        devices::Hello{.min_version = 3, .max_version = 2}}) {
    Fixture fixture;
    ExpectEnds(fixture.session.Receive(hello));
    // It is over: nothing that follows is served.
    ExpectEnds(fixture.session.Receive(
        devices::Open{.flags = kReadWrite, .path = "/x"}));
    CHECK(fixture.devices.Opened().empty());
  }
}

void TestAFirstMessageThatIsNotHelloEndsTheConnection() {
  Fixture fixture;
  ExpectEnds(fixture.session.Receive(devices::Open{
      .flags = kReadWrite, .path = std::string(solibre::display::kFakeCard)}));
  CHECK(fixture.devices.Opened().empty());
  Fixture other;
  ExpectEnds(other.session.Receive(devices::Close{1}));
}

void TestASecondHelloEndsTheConnection() {
  Fixture fixture;
  static_cast<void>(Greet(fixture));
  ExpectEnds(Greet(fixture));
}

void TestStoppingIsTheStoppingMessageAndTakesNothingBack() {
  Fixture fixture;
  Ask(fixture, devices::Hello{.min_version = 1, .max_version = 1});
  Ask(fixture, devices::Open{.flags = kReadWrite,
                             .path = std::string(solibre::display::kFakeCard)});
  const DeviceStep step = DeviceSession::Stopping();
  CHECK(Only<devices::Stopping>(step) != nullptr);
  CHECK(!step.end);
  CHECK(!step.fatal);
  CHECK(fixture.devices.TakenBack().empty());
}

void TestAnOpenGivesOpenedWithTheHandleAndTheDescriptor() {
  Fixture fixture;
  static_cast<void>(Greet(fixture));
  const DeviceStep step = fixture.session.Receive(devices::Open{
      .flags = kReadWrite, .path = std::string(solibre::display::kFakeCard)});
  const auto *opened = Only<devices::OpenedOut>(step);
  CHECK(opened != nullptr);
  if (opened != nullptr) {
    CHECK(opened->handle == 1);
    CHECK(opened->descriptor == solibre::display::kFakeDescriptorBase + 1);
  }
  CHECK(!step.end);
}

void TestARefusedOpenGivesAnErrorReply() {
  Fixture fixture;
  static_cast<void>(Greet(fixture));
  ExpectError(fixture.session.Receive(
                  devices::Open{.flags = kReadWrite, .path = "/etc/passwd"}),
              EACCES);
}

void TestACloseGivesAnOkReplyAndTakesTheDeviceBack() {
  Fixture fixture;
  static_cast<void>(Greet(fixture));
  Ask(fixture, devices::Open{.flags = kReadWrite,
                             .path = std::string(solibre::display::kFakeCard)});
  ExpectReply(fixture.session.Receive(devices::Close{1}),
              devices::ReplyStatus::kOk, 0);
  CHECK(fixture.devices.TakenBack() == std::vector<std::uint32_t>{1});
  ExpectError(fixture.session.Receive(devices::Close{1}), EBADF);
}

void TestAFailedTakeBackOnCloseIsALineAndTheReplyIsStillOk() {
  Fixture fixture;
  fixture.devices.FailTakeBack(1, EPERM);
  static_cast<void>(Greet(fixture));
  Ask(fixture, devices::Open{.flags = kReadWrite,
                             .path = std::string(solibre::display::kFakeCard)});
  const DeviceStep step = fixture.session.Receive(devices::Close{1});
  ExpectReply(step, devices::ReplyStatus::kOk, 0);
  CHECK(step.lines == std::vector<std::string>{
                          "device-helper: cannot take back device1: errno 1"});
}

void TestAnOpenRefusedForAFolderMadeLaterIsFatalWithR35sLineAndNoReply() {
  Fixture fixture;
  fixture.devices.FailOpenMadeLater(EACCES, "/virtual/devices/input");
  static_cast<void>(Greet(fixture));
  const DeviceStep step = fixture.session.Receive(devices::Open{
      .flags = kReadWrite, .path = std::string(solibre::display::kFakeEvent)});
  CHECK(step.fatal);
  CHECK(step.send.empty());
  CHECK(step.lines == std::vector<std::string>{
                          "device-helper: /virtual/devices/input was made "
                          "after its start"});
}

// Greets, and opens the card and then the event device, as handles 1 and 2.
void OpenTheCardAndTheEvent(Fixture &fixture) {
  static_cast<void>(Greet(fixture));
  Ask(fixture, devices::Open{.flags = kReadWrite,
                             .path = std::string(solibre::display::kFakeCard)});
  Ask(fixture,
      devices::Open{.flags = kReadWrite,
                    .path = std::string(solibre::display::kFakeEvent)});
}

void TestFinishTakesEveryDeviceBackInOrderWithNoLine() {
  Fixture fixture;
  OpenTheCardAndTheEvent(fixture);
  const DeviceStep step = fixture.session.Finish();
  CHECK(fixture.devices.TakenBack() == (std::vector<std::uint32_t>{1, 2}));
  CHECK(step.lines.empty());
  CHECK(step.send.empty());
  CHECK(!step.fatal);
}

void TestFinishWithNoDevicesTakesNothingBack() {
  Fixture fixture;
  const DeviceStep step = fixture.session.Finish();
  CHECK(fixture.devices.TakenBack().empty());
  CHECK(step.lines.empty());
}

void TestFinishGivesALineForEachTakeBackThatFailed() {
  Fixture fixture;
  fixture.devices.FailTakeBack(1, EPERM);
  fixture.devices.FailTakeBack(2, EIO);
  OpenTheCardAndTheEvent(fixture);
  const DeviceStep step = fixture.session.Finish();
  CHECK(step.lines == (std::vector<std::string>{
                          "device-helper: cannot take back device1: errno 1",
                          "device-helper: cannot take back device2: errno 5"}));
  CHECK(fixture.devices.TakenBack() == (std::vector<std::uint32_t>{1, 2}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestBeginSendsTheHelpersHelloFirst();
  TestACommonVersionIsAgreedAndSendsNothing();
  TestAWiderRangeThatIncludesTheHelpersVersionIsAgreed();
  TestNoCommonVersionEndsTheConnection();
  TestAFirstMessageThatIsNotHelloEndsTheConnection();
  TestASecondHelloEndsTheConnection();
  TestStoppingIsTheStoppingMessageAndTakesNothingBack();
  TestAnOpenGivesOpenedWithTheHandleAndTheDescriptor();
  TestARefusedOpenGivesAnErrorReply();
  TestACloseGivesAnOkReplyAndTakesTheDeviceBack();
  TestAFailedTakeBackOnCloseIsALineAndTheReplyIsStillOk();
  TestAnOpenRefusedForAFolderMadeLaterIsFatalWithR35sLineAndNoReply();
  TestFinishTakesEveryDeviceBackInOrderWithNoLine();
  TestFinishWithNoDevicesTakesNothingBack();
  TestFinishGivesALineForEachTakeBackThatFailed();
  return check_status();
}
