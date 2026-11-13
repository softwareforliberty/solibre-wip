// Covers: display-core R4, R5, R7
//
// A connection against a fake port: the `open` table's rows in the spec's
// order, the limit of 64, handles numbered from 1 and never reused, `close`,
// and taking every device back, reporting a take-back that fails.
#include "core/connection.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../support/check.h"
#include "core/policy.h"
#include "shared/devices.h"
#include "shared/protocol.h"

// The values below are the spec's own: errnos, flags and the limit.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::CloseRequest;
using solibre::display::Connection;
using solibre::display::DeviceFacts;
using solibre::display::DeviceHandle;
using solibre::display::DeviceKind;
using solibre::display::DeviceLink;
using solibre::display::DeviceOps;
using solibre::display::Handled;
using solibre::display::OpenRequest;
using solibre::display::ReplyStatus;
using solibre::display::TakeBackFailure;

constexpr std::string_view kDevices = "/virtual/devices";
constexpr std::string_view kCard = "/virtual/devices/dri/card0";
constexpr std::string_view kEvent = "/virtual/devices/input/event3";
constexpr std::string_view kMouse = "/virtual/devices/input/mouse0";
constexpr std::uint32_t kReadWrite = 2;

// A port over a fixed set of devices, recording what the connection asks.
class FakeOps : public DeviceOps {
 public:
  FakeOps() {
    AddDevice(kCard, DeviceLink{"drm", "card0"});
    AddDevice(kEvent, DeviceLink{"input", "event3"});
    AddDevice(kMouse, DeviceLink{"input", "mouse0"});
    AddDevice("/virtual/devices/dri", std::nullopt, false);
    paths_.insert("/virtual");
    paths_.insert("/virtual/devices");
    paths_.insert("/virtual/devices/input");
    paths_.insert("/etc");
    links_["/virtual/devices/by-name"] = "/virtual/devices/input/event3";
    links_["/virtual/devices/out"] = "/etc";
  }

  void AddDevice(std::string_view path, std::optional<DeviceLink> link,
                 bool character = true) {
    DeviceFacts facts;
    facts.path = std::string(path);
    facts.character_device = character;
    facts.rdev = 0x1234;
    facts.link = std::move(link);
    facts_[facts.path] = facts;
    paths_.insert(facts.path);
  }

  [[nodiscard]] std::expected<std::optional<std::string>, int> ReadLink(
      std::string_view path) const override {
    const std::string key(path);
    if (links_.contains(key)) {
      return links_.at(key);
    }
    if (paths_.contains(key)) {
      return std::nullopt;
    }
    return std::unexpected(ENOENT);
  }

  [[nodiscard]] std::expected<DeviceFacts, int> Describe(
      std::string_view path) override {
    described_.emplace_back(path);
    if (describe_error_ != 0) {
      return std::unexpected(describe_error_);
    }
    return facts_.at(std::string(path));
  }

  [[nodiscard]] std::expected<int, int> Open(DeviceHandle handle,
                                             const DeviceFacts &facts,
                                             DeviceKind kind,
                                             std::uint32_t flags) override {
    opened_.push_back(Call{handle, facts.path, kind, flags});
    if (open_error_ != 0) {
      return std::unexpected(open_error_);
    }
    return 100 + static_cast<int>(handle);
  }

  [[nodiscard]] std::optional<TakeBackFailure> TakeBack(
      DeviceHandle handle) override {
    taken_back_.push_back(handle);
    if (take_back_errors_.contains(handle)) {
      return TakeBackFailure{"device" + std::to_string(handle),
                             take_back_errors_.at(handle)};
    }
    return std::nullopt;
  }

  struct Call {
    DeviceHandle handle;
    std::string path;
    DeviceKind kind;
    std::uint32_t flags;
  };

  [[nodiscard]] const std::vector<Call> &Opened() const { return opened_; }
  [[nodiscard]] const std::vector<DeviceHandle> &TakenBack() const {
    return taken_back_;
  }
  [[nodiscard]] const std::vector<std::string> &Described() const {
    return described_;
  }
  void FailTakeBack(DeviceHandle handle, int error) {
    take_back_errors_[handle] = error;
  }
  void FailDescribe(int error) { describe_error_ = error; }
  void FailOpen(int error) { open_error_ = error; }

 private:
  std::vector<Call> opened_;
  std::vector<DeviceHandle> taken_back_;
  std::vector<std::string> described_;
  std::map<DeviceHandle, int> take_back_errors_;
  int describe_error_ = 0;
  int open_error_ = 0;
  std::map<std::string, DeviceFacts> facts_;
  std::set<std::string> paths_;
  std::map<std::string, std::string> links_;
};

Handled Open(Connection &connection, std::string_view path,
             std::uint32_t flags = kReadWrite) {
  return connection.Handle(OpenRequest{flags, std::string(path)});
}

Handled Close(Connection &connection, DeviceHandle handle) {
  return connection.Handle(CloseRequest{handle});
}

void ExpectOk(const Handled &handled, std::uint32_t value, bool descriptor) {
  CHECK(handled.reply.status == ReplyStatus::kOk);
  CHECK(handled.reply.value == value);
  CHECK(handled.descriptor.has_value() == descriptor);
}

void ExpectError(const Handled &handled, int error) {
  CHECK(handled.reply.status == ReplyStatus::kError);
  CHECK(handled.reply.value == static_cast<std::uint32_t>(error));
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
  ExpectOk(Open(connection, kCard), 1, true);
  ExpectOk(Open(connection, kEvent), 2, true);
  ExpectOk(Open(connection, kEvent), 3, true);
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
  ExpectOk(Open(connection, kCard), 1, true);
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
  ExpectOk(Open(connection, kCard), 1, true);
  ExpectOk(Open(connection, kEvent), 2, true);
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
  ExpectOk(Open(connection, kCard), 1, true);
  ExpectOk(Close(connection, 1), 0, false);
  ExpectError(Close(connection, 1), EBADF);
  CHECK(ops.TakenBack().size() == 1);
}

void TestAHandleIsNeverReused() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  ExpectOk(Open(connection, kCard), 1, true);
  ExpectOk(Close(connection, 1), 0, false);
  ExpectOk(Open(connection, kCard), 2, true);
}

void TestClosingFreesASlotUnderTheLimit() {
  FakeOps ops;
  Connection connection(ops, kDevices);
  for (int i = 0; i < 64; ++i) {
    CHECK(Open(connection, kEvent).descriptor.has_value());
  }
  ExpectOk(Close(connection, 10), 0, false);
  ExpectOk(Open(connection, kEvent), 65, true);
  ExpectError(Open(connection, kEvent), EMFILE);
}

void TestAFailedTakeBackOnCloseIsReportedButTheReplyIsOk() {
  FakeOps ops;
  ops.FailTakeBack(1, EPERM);
  Connection connection(ops, kDevices);
  ExpectOk(Open(connection, kCard), 1, true);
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
  ExpectOk(Open(connection, kCard), 1, true);
  ExpectOk(Open(connection, kEvent), 2, true);
  ExpectOk(Open(connection, kEvent), 3, true);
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
  return check_status();
}
