// Covers: display-core R3, R6, R7, R46
//
// The helper's loop over real sockets in the test's scratch folder, with the
// test's own uid as `display`: another uid, a second connection, a message
// that is not a request, devices taken back when the connection ends or the
// helper stops, and a take-back that fails.
#include "sys/server.h"

#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "../../../support/check.h"
#include "../../scratch_tree.h"
#include "../fake_ops.h"
#include "core/connection.h"
#include "shared/protocol.h"
#include "socket_client.h"
#include "sys/listener.h"
#include "sys/unique_fd.h"

namespace {

using solibre::display::Bind;
using solibre::display::ClientReply;
using solibre::display::ConnectTo;
using solibre::display::DecodeReply;
using solibre::display::DeviceHandle;
using solibre::display::EncodeClose;
using solibre::display::EncodeOpen;
using solibre::display::FakeOps;
using solibre::display::Listen;
using solibre::display::MakePipe;
using solibre::display::ReceiveReply;
using solibre::display::ReplyStatus;
using solibre::display::RunTreeCases;
using solibre::display::ScratchTree;
using solibre::display::SendWith;
using solibre::display::Serve;
using solibre::display::UniqueFd;

// The mode of the helper socket.
constexpr mode_t kSocketMode = 0660;

// A running helper: the listening socket in the tree, a stop pipe, and the
// loop in a thread of its own.
class Helper {
 public:
  Helper(const ScratchTree &tree, uid_t display_uid) {
    path_ = tree.Root() + "/socket";
    auto bound = Bind(path_, kSocketMode, ::getgid());
    CHECK(bound.has_value());
    CHECK(bound && Listen(bound->Get()).has_value());
    if (bound) {
      listener_ = std::move(*bound);
    }
    stop_ = MakePipe();
    ops_.UseRealDescriptors();
    thread_ = std::thread([this, display_uid] {
      const auto served =
          Serve(listener_.Get(), stop_.read_end.Get(), display_uid, ops_,
                solibre::display::kFakeDevicesFolder,
                [this](const std::string &line) {
                  const std::lock_guard<std::mutex> lock(mutex_);
                  log_.push_back(line);
                });
      served_ok_ = served.has_value();
    });
  }
  ~Helper() { Stop(); }
  Helper(const Helper &) = delete;
  Helper &operator=(const Helper &) = delete;
  Helper(Helper &&) = delete;
  Helper &operator=(Helper &&) = delete;

  void Stop() {
    if (thread_.joinable()) {
      const std::array<char, 1> byte{'x'};
      CHECK(::write(stop_.write_end.Get(), byte.data(), byte.size()) == 1);
      thread_.join();
    }
  }

  [[nodiscard]] UniqueFd Connect() const { return ConnectTo(path_); }
  FakeOps &Ops() { return ops_; }
  [[nodiscard]] bool ServedOk() const { return served_ok_; }
  [[nodiscard]] std::vector<std::string> Log() {
    const std::lock_guard<std::mutex> lock(mutex_);
    return log_;
  }

 private:
  FakeOps ops_;
  std::string path_;
  UniqueFd listener_;
  solibre::display::Pipe stop_;
  std::thread thread_;
  std::mutex mutex_;
  std::vector<std::string> log_;
  bool served_ok_ = false;
};

// Sends an open request, with the given descriptors.
void SendOpen(int client, std::string_view path,
              const std::vector<int> &descriptors = {}) {
  const auto message = EncodeOpen(2, path);
  CHECK(message.has_value());
  if (message) {
    CHECK(SendWith(client, *message, descriptors) > 0);
  }
}

// Sends an open and gives the reply.
ClientReply Open(int client, std::string_view path) {
  SendOpen(client, path);
  return ReceiveReply(client);
}

ClientReply Close(int client, DeviceHandle handle) {
  CHECK(SendWith(client, EncodeClose(handle), {}) > 0);
  return ReceiveReply(client);
}

void ExpectReply(const ClientReply &reply, ReplyStatus status,
                 std::uint32_t value, bool descriptor) {
  CHECK(!reply.closed);
  const auto decoded = DecodeReply(reply.bytes);
  CHECK(decoded.has_value());
  if (decoded) {
    CHECK(decoded->status == status);
    CHECK(decoded->value == value);
  }
  CHECK(reply.descriptor.has_value() == descriptor);
  if (reply.descriptor) {
    ::close(*reply.descriptor);
  }
}

// Whether the peer has closed: the next read gives end-of-file, with no reply.
bool ClosedWithoutReply(int client) {
  const ClientReply reply = ReceiveReply(client);
  return reply.closed && reply.bytes.empty();
}

void TestARequestGetsItsReplyAndItsDescriptor(const ScratchTree &tree) {
  const Helper helper(tree, ::getuid());
  const UniqueFd client = helper.Connect();
  ExpectReply(Open(client.Get(), solibre::display::kFakeCard), ReplyStatus::kOk,
              1, true);
  ExpectReply(Open(client.Get(), solibre::display::kFakeEvent),
              ReplyStatus::kOk, 2, true);
  ExpectReply(Close(client.Get(), 1), ReplyStatus::kOk, 0, false);
  ExpectReply(Close(client.Get(), 1), ReplyStatus::kError, EBADF, false);
  ExpectReply(Open(client.Get(), "/etc/passwd"), ReplyStatus::kError, EACCES,
              false);
}

void TestAConnectionFromAnotherUidIsClosedUnread(const ScratchTree &tree) {
  Helper helper(tree, ::getuid() + 1);
  const UniqueFd client = helper.Connect();
  CHECK(client.Valid());
  SendOpen(client.Get(), solibre::display::kFakeCard);
  CHECK(ClosedWithoutReply(client.Get()));
  helper.Stop();
  CHECK(helper.Ops().Opened().empty());
  CHECK(helper.ServedOk());
}

void TestASecondConnectionIsClosedAtOnce(const ScratchTree &tree) {
  const Helper helper(tree, ::getuid());
  const UniqueFd first = helper.Connect();
  ExpectReply(Open(first.Get(), solibre::display::kFakeCard), ReplyStatus::kOk,
              1, true);
  const UniqueFd second = helper.Connect();
  CHECK(second.Valid());
  CHECK(ClosedWithoutReply(second.Get()));
  ExpectReply(Open(first.Get(), solibre::display::kFakeEvent), ReplyStatus::kOk,
              2, true);
}

void TestANewConnectionIsTakenOnceTheFirstEnds(const ScratchTree &tree) {
  const Helper helper(tree, ::getuid());
  UniqueFd first = helper.Connect();
  ExpectReply(Open(first.Get(), solibre::display::kFakeCard), ReplyStatus::kOk,
              1, true);
  first.Reset();
  const UniqueFd second = helper.Connect();
  ExpectReply(Open(second.Get(), solibre::display::kFakeCard), ReplyStatus::kOk,
              1, true);
}

void TestAMessageThatIsNoRequestEndsTheConnectionWithNoReply(
    const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  const UniqueFd client = helper.Connect();
  ExpectReply(Open(client.Get(), solibre::display::kFakeCard), ReplyStatus::kOk,
              1, true);
  const std::vector<std::byte> garbage(3, std::byte{9});
  CHECK(SendWith(client.Get(), garbage, {}) == 3);
  CHECK(ClosedWithoutReply(client.Get()));
  helper.Stop();
  CHECK(helper.Ops().TakenBack() == std::vector<DeviceHandle>{1});
}

void TestAMessageThatCarriesADescriptorEndsTheConnection(
    const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  const UniqueFd client = helper.Connect();
  const solibre::display::Pipe pipe = MakePipe();
  SendOpen(client.Get(), solibre::display::kFakeCard, {pipe.read_end.Get()});
  CHECK(ClosedWithoutReply(client.Get()));
  CHECK(helper.Ops().Opened().empty());
}

void TestWhenTheConnectionEndsEveryDeviceIsTakenBack(const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  UniqueFd client = helper.Connect();
  ExpectReply(Open(client.Get(), solibre::display::kFakeCard), ReplyStatus::kOk,
              1, true);
  ExpectReply(Open(client.Get(), solibre::display::kFakeEvent),
              ReplyStatus::kOk, 2, true);
  ExpectReply(Close(client.Get(), 1), ReplyStatus::kOk, 0, false);
  client.Reset();
  // A new connection is taken only after the old one has been dealt with.
  const UniqueFd next = helper.Connect();
  ExpectReply(Open(next.Get(), solibre::display::kFakeEvent), ReplyStatus::kOk,
              1, true);
  CHECK(helper.Ops().TakenBack() == (std::vector<DeviceHandle>{1, 2}));
}

void TestATakeBackThatFailsIsLoggedAndTheLoopCarriesOn(
    const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  helper.Ops().FailTakeBack(1, EPERM);
  UniqueFd client = helper.Connect();
  ExpectReply(Open(client.Get(), solibre::display::kFakeCard), ReplyStatus::kOk,
              1, true);
  ExpectReply(Close(client.Get(), 1), ReplyStatus::kOk, 0, false);
  const UniqueFd other = helper.Connect();
  CHECK(ClosedWithoutReply(other.Get()));
  client.Reset();
  const UniqueFd next = helper.Connect();
  ExpectReply(Open(next.Get(), solibre::display::kFakeEvent), ReplyStatus::kOk,
              1, true);
  const std::vector<std::string> log = helper.Log();
  CHECK(log.size() == 1);
  if (log.size() == 1) {
    CHECK(log[0] ==
          "seat-helper: cannot take back device1: Operation not permitted");
  }
}

void TestAFailedTakeBackWhenTheConnectionEndsIsLogged(const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  helper.Ops().FailTakeBack(2, EIO);
  UniqueFd client = helper.Connect();
  ExpectReply(Open(client.Get(), solibre::display::kFakeCard), ReplyStatus::kOk,
              1, true);
  ExpectReply(Open(client.Get(), solibre::display::kFakeEvent),
              ReplyStatus::kOk, 2, true);
  client.Reset();
  helper.Stop();
  const std::vector<std::string> log = helper.Log();
  CHECK(log.size() == 1);
  if (log.size() == 1) {
    CHECK(log[0] ==
          "seat-helper: cannot take back device2: Input/output error");
  }
  CHECK(helper.Ops().TakenBack() == (std::vector<DeviceHandle>{1, 2}));
}

void TestStoppingWithNoConnectionReturnsOk(const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  helper.Stop();
  CHECK(helper.ServedOk());
}

void TestStoppingShutsTheConnectionBeforeTakingDevicesBack(
    const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  const UniqueFd client = helper.Connect();
  ExpectReply(Open(client.Get(), solibre::display::kFakeCard), ReplyStatus::kOk,
              1, true);
  // As the first take-back starts, the client must already see the end.
  std::optional<bool> client_saw_the_end;
  const int fd = client.Get();
  helper.Ops().OnTakeBack([&](DeviceHandle) {
    std::array<char, 1> byte{};
    client_saw_the_end =
        ::recv(fd, byte.data(), byte.size(), MSG_DONTWAIT) == 0;
  });
  helper.Stop();
  CHECK(client_saw_the_end.has_value());
  CHECK(client_saw_the_end.value_or(false));
  CHECK(helper.Ops().TakenBack() == std::vector<DeviceHandle>{1});
  CHECK(helper.ServedOk());
}

}  // namespace

int main(int argc, char **argv) {
  RunTreeCases(argc, argv,
               {TestARequestGetsItsReplyAndItsDescriptor,
                TestAConnectionFromAnotherUidIsClosedUnread,
                TestASecondConnectionIsClosedAtOnce,
                TestANewConnectionIsTakenOnceTheFirstEnds,
                TestAMessageThatIsNoRequestEndsTheConnectionWithNoReply,
                TestAMessageThatCarriesADescriptorEndsTheConnection,
                TestWhenTheConnectionEndsEveryDeviceIsTakenBack,
                TestATakeBackThatFailsIsLoggedAndTheLoopCarriesOn,
                TestAFailedTakeBackWhenTheConnectionEndsIsLogged,
                TestStoppingWithNoConnectionReturnsOk,
                TestStoppingShutsTheConnectionBeforeTakingDevicesBack});
  return check_status();
}
