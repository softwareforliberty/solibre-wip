// Covers: display-core R4, R5, R7; seat-helper-split R3, R4, R35
//
// A connection against a fake port: the `open` table's rows in the spec's
// order, the limit of 64, handles numbered from 1 and never reused, `close`,
// and taking every device back, reporting a take-back that fails.
#include "core/connection.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../fake_ops.h"
#include "protocol/devices.h"
#include "shared/devices.h"

// The values below are the spec's own: errnos, flags and the limit.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Connection;
using solibre::display::DeviceHandle;
using solibre::display::DeviceKind;
using solibre::display::Handled;
using solibre::display::protocol::devices::ReplyStatus;
namespace devices = solibre::display::protocol::devices;
using solibre::display::TakeBackFailure;

constexpr std::string_view kDevices = solibre::display::kFakeDevicesFolder;
constexpr std::string_view kCard = solibre::display::kFakeCard;
constexpr std::string_view kEvent = solibre::display::kFakeEvent;
constexpr std::string_view kMouse = solibre::display::kFakeMouse;
using solibre::display::FakeOps;
constexpr std::uint32_t kReadWrite = 2;

Handled Open(Connection &connection, std::string_view path,
             std::uint32_t flags = kReadWrite) {
  return connection.Handle(
      devices::Open{.flags = flags, .path = std::string(path)});
}

Handled Close(Connection &connection, DeviceHandle handle) {
  return connection.Handle(devices::Close{handle});
}

void ExpectOk(const Handled &handled, std::uint32_t value, bool descriptor) {
  CHECK(handled.reply.status == ReplyStatus::kOk);
  CHECK(handled.reply.value == value);
  CHECK(handled.descriptor.has_value() == descriptor);
}

// An open that the connection grants, with the handle it gives.
void ExpectOpen(Connection &connection, std::string_view path,
                DeviceHandle handle) {
  ExpectOk(Open(connection, path), handle, true);
}

void ExpectError(const Handled &handled, int error) {
  CHECK(handled.reply.status == ReplyStatus::kError);
  CHECK(std::cmp_equal(handled.reply.value, error));
  CHECK(!handled.descriptor.has_value());
}

void TestAnAllowedDeviceIsOpenedAndItsDescriptorIsGiven() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  const Handled handled = Open(connection, kCard);
  ExpectOk(handled, 1, true);
  CHECK(handled.descriptor == std::optional<int>(101));
  CHECK(ops.Opened().size() == 1);
}

void ExpectCall(const FakeOps &ops, std::size_t index, DeviceHandle handle,
                std::string_view path, DeviceKind kind, std::uint32_t flags) {
  CHECK(ops.Opened().size() > index);
  if (ops.Opened().size() > index) {
    const FakeOps::Call &call = ops.Opened()[index];
    CHECK(call.handle == handle);
    CHECK(call.path == path);
    CHECK(call.kind == kind);
    CHECK(call.flags == flags);
  }
}

void TestThePortIsToldTheKindTheFlagsAndTheResolvedPath() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  ExpectOk(Open(connection, "/virtual/devices/by-name", 04002), 1, true);
  ExpectCall(ops, 0, 1, kEvent, DeviceKind::kInput, 04002);
  ExpectOk(Open(connection, kCard, 0), 2, true);
  ExpectCall(ops, 1, 2, kCard, DeviceKind::kScreen, 0);
  CHECK(ops.Opened().size() == 2);
}

void TestHandlesCountFromOne() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  ExpectOpen(connection, kCard, 1);
  ExpectOpen(connection, kEvent, 2);
  ExpectOpen(connection, kEvent, 3);
}

void TestRowOneRefusesFlagsBeforeAnythingElse() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  ExpectError(Open(connection, "/etc/missing", 0100), EINVAL);
  ExpectError(Open(connection, kCard, 3), EINVAL);
  CHECK(ops.Described().empty());
  CHECK(ops.Opened().empty());
}

void TestRowTwoRefusesAPathOutsideTheDevices() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  ExpectError(Open(connection, "/etc/missing"), EACCES);
  ExpectError(Open(connection, "/virtual/devices/out/passwd"), EACCES);
  ExpectError(Open(connection, "relative"), EACCES);
  CHECK(ops.Opened().empty());
}

void TestRowThreeSaysWhenNothingIsThere() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  ExpectError(Open(connection, "/virtual/devices/dri/card9"), ENOENT);
  CHECK(ops.Described().empty());
}

void TestARaceAfterTheResolveGivesTheErrnoOfDescribe() {
  FakeOps ops;
  ops.FailDescribe(ENODEV);
  Connection connection(ops, kDevices);
  ExpectError(Open(connection, kCard), ENODEV);
  CHECK(ops.Opened().empty());
}

void TestRowFourRefusesWhatIsNotAnAllowedDevice() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  ExpectError(Open(connection, kMouse), EACCES);
  ExpectError(Open(connection, "/virtual/devices/dri"), EACCES);
  CHECK(ops.Described().size() == 2);
  CHECK(ops.Opened().empty());
}

void TestRowSixGivesTheErrnoOfAFailedOpenAndKeepsTheNumber() {
  FakeOps ops;
  ops.FailOpen(EBUSY);
  Connection connection(ops, kDevices);
  ExpectError(Open(connection, kCard), EBUSY);
  ops.FailOpen(0);
  ExpectOpen(connection, kCard, 1);
}

void TestRowFiveRefusesTheSixtyFifthDevice() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  for (std::uint32_t handle = 1; handle <= 64; ++handle) {
    ExpectOk(Open(connection, kEvent), handle, true);
  }
  ExpectError(Open(connection, kEvent), EMFILE);
  CHECK(ops.Opened().size() == 64);
}

void TestTheLimitComesAfterTheAllowCheck() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  for (int i = 0; i < 64; ++i) {
    CHECK(Open(connection, kEvent).descriptor.has_value());
  }
  ExpectError(Open(connection, kMouse), EACCES);
  ExpectError(Open(connection, "/etc/missing"), EACCES);
}

void TestCloseTakesTheDeviceBackAndRepliesOk() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  ExpectOpen(connection, kCard, 1);
  ExpectOpen(connection, kEvent, 2);
  const Handled closed = Close(connection, 2);
  ExpectOk(closed, 0, false);
  CHECK(!closed.take_back_failure.has_value());
  CHECK(ops.TakenBack() == std::vector<DeviceHandle>{2});
}

void TestAnyOtherHandleGetsEbadf() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  ExpectError(Close(connection, 1), EBADF);
  ExpectError(Close(connection, 0), EBADF);
  ExpectOpen(connection, kCard, 1);
  ExpectOk(Close(connection, 1), 0, false);
  ExpectError(Close(connection, 1), EBADF);
  CHECK(ops.TakenBack().size() == 1);
}

void TestAHandleIsNeverReused() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  ExpectOpen(connection, kCard, 1);
  ExpectOk(Close(connection, 1), 0, false);
  ExpectOpen(connection, kCard, 2);
}

void TestClosingFreesASlotUnderTheLimit() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  for (int i = 0; i < 64; ++i) {
    CHECK(Open(connection, kEvent).descriptor.has_value());
  }
  ExpectOk(Close(connection, 10), 0, false);
  ExpectOpen(connection, kEvent, 65);
  ExpectError(Open(connection, kEvent), EMFILE);
}

void TestAFailedTakeBackOnCloseIsReportedButTheReplyIsOk() {
  FakeOps ops;
  ops.FailTakeBack(1, EPERM);
  Connection connection(ops, kDevices);
  ExpectOpen(connection, kCard, 1);
  const Handled closed = Close(connection, 1);
  ExpectOk(closed, 0, false);
  CHECK(closed.take_back_failure.has_value());
  if (closed.take_back_failure) {
    CHECK(closed.take_back_failure->path == "device1");
    CHECK(closed.take_back_failure->error == EPERM);
  }
}

void TestTakeBackAllTakesEveryDeviceBackOnceInOrder() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  ExpectOpen(connection, kCard, 1);
  ExpectOpen(connection, kEvent, 2);
  ExpectOpen(connection, kEvent, 3);
  ExpectOk(Close(connection, 2), 0, false);
  CHECK(connection.TakeBackAll().empty());
  CHECK(ops.TakenBack() == (std::vector<DeviceHandle>{2, 1, 3}));
  CHECK(connection.TakeBackAll().empty());
  CHECK(ops.TakenBack().size() == 3);
  ExpectError(Close(connection, 1), EBADF);
}

void TestTakeBackAllGivesEveryFailure() {
  FakeOps ops;
  ops.FailTakeBack(1, EPERM);
  ops.FailTakeBack(3, EIO);
  Connection connection(ops, kDevices);
  for (int i = 0; i < 3; ++i) {
    CHECK(Open(connection, kEvent).descriptor.has_value());
  }
  const std::vector<TakeBackFailure> failures = connection.TakeBackAll();
  CHECK(failures.size() == 2);
  if (failures.size() == 2) {
    CHECK(failures[0].error == EPERM);
    CHECK(failures[1].error == EIO);
  }
  CHECK(ops.TakenBack().size() == 3);
}

void TestAnOpenRefusedForAFolderMadeLaterSaysSoAndKeepsTheNumber() {
  FakeOps ops;
  ops.FailOpenMadeLater(EACCES, "/virtual/devices/input");
  Connection connection(ops, kDevices);
  const Handled handled = Open(connection, kEvent);
  ExpectError(handled, EACCES);
  CHECK(handled.made_later ==
        std::optional<std::string>("/virtual/devices/input"));
  CHECK(!handled.descriptor.has_value());
  ops.FailOpen(0);
  ExpectOpen(connection, kCard, 1);
}

void TestAnOrdinaryRefusalSaysNothingOfAFolder() {
  FakeOps ops;
  ops.FailOpen(EBUSY);
  Connection connection(ops, kDevices);
  const Handled handled = Open(connection, kCard);
  ExpectError(handled, EBUSY);
  CHECK(!handled.made_later.has_value());
  CHECK(!Open(connection, kMouse).made_later.has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnAllowedDeviceIsOpenedAndItsDescriptorIsGiven();
  TestThePortIsToldTheKindTheFlagsAndTheResolvedPath();
  TestHandlesCountFromOne();
  TestRowOneRefusesFlagsBeforeAnythingElse();
  TestRowTwoRefusesAPathOutsideTheDevices();
  TestRowThreeSaysWhenNothingIsThere();
  TestARaceAfterTheResolveGivesTheErrnoOfDescribe();
  TestRowFourRefusesWhatIsNotAnAllowedDevice();
  TestRowSixGivesTheErrnoOfAFailedOpenAndKeepsTheNumber();
  TestRowFiveRefusesTheSixtyFifthDevice();
  TestTheLimitComesAfterTheAllowCheck();
  TestCloseTakesTheDeviceBackAndRepliesOk();
  TestAnyOtherHandleGetsEbadf();
  TestAHandleIsNeverReused();
  TestClosingFreesASlotUnderTheLimit();
  TestAFailedTakeBackOnCloseIsReportedButTheReplyIsOk();
  TestTakeBackAllTakesEveryDeviceBackOnceInOrder();
  TestTakeBackAllGivesEveryFailure();
  TestAnOpenRefusedForAFolderMadeLaterSaysSoAndKeepsTheNumber();
  TestAnOrdinaryRefusalSaysNothingOfAFolder();
  return check_status();
}
