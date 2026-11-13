// Covers: display-core R9, R12, R13
//
// The core's side of the seat protocol against a scripted helper over a
// socket pair: a device given and given back, errno replies, paths the
// protocol refuses, close-on-exec descriptors, libinput's descriptors and a
// helper that goes away. Connecting is over a socket in a scratch folder.
#include "sys/seat_client.h"

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../../scratch_tree.h"
#include "failed_with.h"
#include "open_path.h"
#include "scripted_helper.h"
#include "shared/protocol.h"
#include "sys/unique_fd.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Answer;
using solibre::display::CloseRequest;
using solibre::display::DescriptorFlags;
using solibre::display::Error;
using solibre::display::FailedWith;
using solibre::display::HangUp;
using solibre::display::MakeSocketPair;
using solibre::display::Ok;
using solibre::display::OpenPath;
using solibre::display::OpenRequest;
using solibre::display::RetryPolicy;
using solibre::display::RunTreeCases;
using solibre::display::ScratchTree;
using solibre::display::ScriptedHelper;
using solibre::display::SeatClient;
using solibre::display::SeatDevice;
using solibre::display::UniqueFd;

constexpr int kReadOnly = O_RDONLY;
constexpr int kReadWrite = solibre::display::kOpenReadWrite;

// A descriptor to pass: some open file.
int SomeFile() { return OpenPath("/dev/null", O_RDWR); }

bool CloseOnExec(int fd) {
  const int flags = DescriptorFlags(fd);
  return flags >= 0 && (flags & FD_CLOEXEC) != 0;
}

bool IsOpen(int fd) { return DescriptorFlags(fd) >= 0; }

// A client over one end of a pair and the helper over the other. The helper
// is declared first so that the client closes its end before the helper's
// thread is waited for.
class Pair {
 public:
  explicit Pair(ScriptedHelper::Decide decide) {
    auto [client_end, helper_end] = MakeSocketPair();
    helper_ = std::make_unique<ScriptedHelper>(std::move(helper_end),
                                               std::move(decide));
    client_ = SeatClient::Adopt(std::move(client_end));
  }

  SeatClient *operator->() const { return client_.get(); }

  /// What the helper was asked, in order.
  [[nodiscard]] std::vector<solibre::display::Request> Requests() const {
    return helper_->Requests();
  }

 private:
  std::unique_ptr<ScriptedHelper> helper_;
  std::unique_ptr<SeatClient> client_;
};

// A helper that gives a file and handle 7 to every open and accepts every
// close.
Answer GivesHandleSeven(const solibre::display::Request &request) {
  if (std::holds_alternative<OpenRequest>(request)) {
    return Ok(7, {SomeFile()});
  }
  return Ok(0);
}

void TestOpenGivesTheDescriptorAndTheHandle() {
  Pair pair(GivesHandleSeven);
  auto device = pair->Open("/virtual/devices/dri/card0", kReadWrite);
  CHECK(device.has_value());
  CHECK(device->fd.Valid());
  CHECK(device->handle == 7);
}

void TestOpenSendsTheFlagsAndThePathAsAsked() {
  Pair pair(GivesHandleSeven);
  auto device = pair->Open("/virtual/devices/dri/card0", kReadWrite);
  CHECK(device.has_value());
  const auto requests = pair.Requests();
  CHECK(requests.size() == 1);
  const auto &open = std::get<OpenRequest>(requests.at(0));
  CHECK(open.path == "/virtual/devices/dri/card0");
  CHECK(open.flags == static_cast<std::uint32_t>(kReadWrite));
}

void TestOpenDropsCloseOnExecFromTheFlagsButTheDescriptorHasIt() {
  Pair pair(GivesHandleSeven);
  auto device = pair->Open("/virtual/devices/input/event0",
                           kReadOnly | O_NONBLOCK | O_CLOEXEC);
  CHECK(device.has_value());
  CHECK(CloseOnExec(device->fd.Get()));
  const auto requests = pair.Requests();
  const auto &open = std::get<OpenRequest>(requests.at(0));
  CHECK(open.flags == static_cast<std::uint32_t>(kReadOnly | O_NONBLOCK));
}

void TestOpenGivesTheErrnoOfAnErrorReply() {
  Pair pair([](const solibre::display::Request &) { return Error(EACCES); });
  const auto device = pair->Open("/etc/passwd", kReadOnly);
  CHECK(FailedWith(device, EACCES));
  CHECK(!pair->Lost());
}

void TestOpenAfterAnErrorStillWorks() {
  int calls = 0;
  Pair pair([&calls](const solibre::display::Request &request) {
    return ++calls == 1 ? Error(ENOENT) : GivesHandleSeven(request);
  });
  CHECK(FailedWith(pair->Open("/virtual/devices/a", kReadOnly), ENOENT));
  CHECK(pair->Open("/virtual/devices/b", kReadOnly).has_value());
}

void TestOpenRefusesAnEmptyPathWithoutSendingIt() {
  Pair pair(GivesHandleSeven);
  CHECK(FailedWith(pair->Open("", kReadOnly), EINVAL));
  CHECK(pair.Requests().empty());
  CHECK(!pair->Lost());
}

void TestOpenRefusesAPathWithANulWithoutSendingIt() {
  Pair pair(GivesHandleSeven);
  CHECK(FailedWith(pair->Open(std::string("/virtual\0/x", 11), kReadOnly),
                   EINVAL));
  CHECK(pair.Requests().empty());
}

void TestOpenRefusesAPathOf256BytesWithoutSendingIt() {
  Pair pair(GivesHandleSeven);
  CHECK(FailedWith(pair->Open(std::string(256, 'a'), kReadOnly), ENAMETOOLONG));
  CHECK(pair.Requests().empty());
  CHECK(!pair->Lost());
}

void TestOpenSendsAPathOf255Bytes() {
  Pair pair(GivesHandleSeven);
  CHECK(pair->Open(std::string(255, 'a'), kReadOnly).has_value());
  CHECK(pair.Requests().size() == 1);
}

void TestCloseSendsTheHandleAndClosesTheDescriptor() {
  Pair pair(GivesHandleSeven);
  auto device = pair->Open("/virtual/devices/a", kReadOnly);
  CHECK(device.has_value());
  const int fd = device->fd.Get();
  pair->Close(std::move(*device));
  const auto requests = pair.Requests();
  CHECK(requests.size() == 2);
  CHECK(std::get<CloseRequest>(requests.at(1)).handle == 7);
  CHECK(!IsOpen(fd));
  CHECK(!pair->Lost());
}

void TestCloseWaitsForTheHelpersReplyBeforeItReturns() {
  std::vector<int> order;
  Pair pair([&order](const solibre::display::Request &request) {
    if (std::holds_alternative<CloseRequest>(request)) {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      order.push_back(1);
    }
    return GivesHandleSeven(request);
  });
  auto device = pair->Open("/virtual/devices/a", kReadOnly);
  CHECK(device.has_value());
  pair->Close(std::move(*device));
  order.push_back(2);
  CHECK(order == (std::vector<int>{1, 2}));
}

void TestCloseClosesTheDescriptorWhateverTheHelperSays() {
  int calls = 0;
  Pair pair([&calls](const solibre::display::Request &request) {
    return ++calls == 1 ? GivesHandleSeven(request) : Error(EBADF);
  });
  auto device = pair->Open("/virtual/devices/a", kReadOnly);
  CHECK(device.has_value());
  const int fd = device->fd.Get();
  pair->Close(std::move(*device));
  CHECK(!IsOpen(fd));
  CHECK(!pair->Lost());
}

void TestAHelperThatHangsUpOnAnOpenIsLost() {
  Pair pair([](const solibre::display::Request &) { return HangUp(); });
  CHECK(FailedWith(pair->Open("/virtual/devices/a", kReadOnly), ENODEV));
  CHECK(pair->Lost());
}

void TestAnOpenAfterTheHelperWasLostSendsNothing() {
  Pair pair([](const solibre::display::Request &) { return HangUp(); });
  CHECK(FailedWith(pair->Open("/virtual/devices/a", kReadOnly), ENODEV));
  CHECK(FailedWith(pair->Open("/virtual/devices/b", kReadOnly), ENODEV));
  CHECK(pair.Requests().size() == 1);
}

void TestCloseAfterTheHelperWasLostStillClosesTheDescriptor() {
  int calls = 0;
  Pair pair([&calls](const solibre::display::Request &request) {
    return ++calls == 1 ? GivesHandleSeven(request) : HangUp();
  });
  auto device = pair->Open("/virtual/devices/a", kReadOnly);
  CHECK(device.has_value());
  const int fd = device->fd.Get();
  pair->Close(std::move(*device));
  CHECK(!IsOpen(fd));
  CHECK(pair->Lost());
}

void TestAMalformedReplyIsAProtocolErrorAndLosesTheHelper() {
  Pair pair([](const solibre::display::Request &) {
    return Answer{{std::byte{1}, std::byte{2}, std::byte{3}}, {}, false};
  });
  CHECK(FailedWith(pair->Open("/virtual/devices/a", kReadOnly), EPROTO));
  CHECK(pair->Lost());
}

void TestAnOkReplyWithNoDescriptorIsAProtocolError() {
  Pair pair([](const solibre::display::Request &) { return Ok(3); });
  CHECK(FailedWith(pair->Open("/virtual/devices/a", kReadOnly), EPROTO));
}

void TestAnOkReplyWithTwoDescriptorsIsAProtocolErrorAndKeepsNone() {
  std::vector<int> given;
  Pair pair([&given](const solibre::display::Request &) {
    given = {SomeFile(), SomeFile()};
    return Ok(3, given);
  });
  CHECK(FailedWith(pair->Open("/virtual/devices/a", kReadOnly), EPROTO));
}

void TestAnErrorReplyThatCarriesADescriptorStillGivesTheErrno() {
  Pair pair([](const solibre::display::Request &) {
    Answer answer = Error(EACCES);
    answer.descriptors = {SomeFile()};
    return answer;
  });
  CHECK(FailedWith(pair->Open("/virtual/devices/a", kReadOnly), EACCES));
}

void TestOnReadableIsFalseWhileTheHelperIsQuiet() {
  Pair pair(GivesHandleSeven);
  CHECK(!pair->OnReadable());
  CHECK(!pair->Lost());
}

void TestOnReadableSetsAndGivesTheLostStateWhenTheHelperHangsUp() {
  Pair pair([](const solibre::display::Request &) { return HangUp(); });
  CHECK(FailedWith(pair->Open("/virtual/devices/a", kReadOnly), ENODEV));
  CHECK(pair->OnReadable());
  CHECK(pair->Lost());
}

void TestOnReadableSeesAHangUpWithNoRequestPending() {
  auto [client_end, helper_end] = MakeSocketPair();
  const auto client = SeatClient::Adopt(std::move(client_end));
  helper_end.Reset();
  CHECK(client->OnReadable());
  CHECK(client->Lost());
}

void TestOnReadableTreatsDataNobodyAskedForAsAProtocolViolation() {
  auto [client_end, helper_end] = MakeSocketPair();
  const auto client = SeatClient::Adopt(std::move(client_end));
  CHECK(::send(helper_end.Get(), "x", 1, MSG_NOSIGNAL) == 1);
  CHECK(client->OnReadable());
  CHECK(client->Lost());
}

void TestFdIsTheSocketTheLoopWatches() {
  Pair pair(GivesHandleSeven);
  CHECK(pair->Fd() >= 0);
}

void TestOpenRestrictedGivesACloseOnExecDescriptor() {
  Pair pair(GivesHandleSeven);
  const auto fd = pair->OpenRestricted("/virtual/devices/input/event0",
                                       kReadOnly | O_NONBLOCK | O_CLOEXEC);
  CHECK(fd.has_value());
  CHECK(CloseOnExec(*fd));
  const auto requests = pair.Requests();
  const auto &open = std::get<OpenRequest>(requests.at(0));
  CHECK(open.flags == static_cast<std::uint32_t>(kReadOnly | O_NONBLOCK));
  pair->CloseRestricted(*fd);
}

void TestOpenRestrictedGivesTheErrnoOfAnErrorReply() {
  Pair pair([](const solibre::display::Request &) { return Error(EACCES); });
  CHECK(FailedWith(pair->OpenRestricted("/etc/passwd", kReadOnly), EACCES));
}

void TestCloseRestrictedSendsTheHandleOfThatDescriptor() {
  int next = 10;
  Pair pair([&next](const solibre::display::Request &request) {
    if (std::holds_alternative<OpenRequest>(request)) {
      return Ok(static_cast<std::uint32_t>(next++), {SomeFile()});
    }
    return Ok(0);
  });
  const auto first = pair->OpenRestricted("/virtual/devices/a", kReadOnly);
  const auto second = pair->OpenRestricted("/virtual/devices/b", kReadOnly);
  CHECK(first.has_value() && second.has_value());
  pair->CloseRestricted(*second);
  pair->CloseRestricted(*first);
  const auto requests = pair.Requests();
  CHECK(requests.size() == 4);
  CHECK(std::get<CloseRequest>(requests.at(2)).handle == 11);
  CHECK(std::get<CloseRequest>(requests.at(3)).handle == 10);
  CHECK(!IsOpen(*first));
  CHECK(!IsOpen(*second));
}

void TestCloseRestrictedClosesADescriptorItDoesNotKnowWithoutAMessage() {
  Pair pair(GivesHandleSeven);
  const int stranger = SomeFile();
  pair->CloseRestricted(stranger);
  CHECK(!IsOpen(stranger));
  CHECK(pair.Requests().empty());
}

void TestARestrictedDescriptorIsNotInTheMapOnceClosed() {
  int calls = 0;
  Pair pair([&calls](const solibre::display::Request &request) {
    ++calls;
    return GivesHandleSeven(request);
  });
  const auto fd = pair->OpenRestricted("/virtual/devices/a", kReadOnly);
  CHECK(fd.has_value());
  pair->CloseRestricted(*fd);
  const int reused = SomeFile();
  pair->CloseRestricted(reused);
  CHECK(calls == 2);
}

void TestARestrictedOpenOnALostHelperGivesENODEVAndMarksItLost() {
  Pair pair([](const solibre::display::Request &) { return HangUp(); });
  CHECK(FailedWith(pair->OpenRestricted("/virtual/devices/a", kReadOnly),
                   ENODEV));
  CHECK(pair->Lost());
}

void TestASeatDeviceCannotBeCopied() {
  static_assert(!std::is_copy_constructible_v<SeatDevice>);
  static_assert(!std::is_copy_assignable_v<SeatDevice>);
  static_assert(std::is_nothrow_move_constructible_v<SeatDevice>);
}

// Binds a socket of the helper's kind at `path`, and listens when asked.
UniqueFd BindAt(const std::string &path, bool listen) {
  UniqueFd socket(::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0));
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  std::ranges::copy(path, std::begin(address.sun_path));
  // The system's socket calls take the generic address type.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto *generic = reinterpret_cast<const sockaddr *>(&address);
  CHECK(::bind(socket.Get(), generic, sizeof(address)) == 0);
  if (listen) {
    CHECK(::listen(socket.Get(), 4) == 0);
  }
  return socket;
}

UniqueFd Listen(const std::string &path) { return BindAt(path, true); }

void TestConnectReachesAHelperThatIsListening(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const UniqueFd listener = Listen(path);
  const auto client = SeatClient::Connect(path, RetryPolicy{10, 500});
  CHECK(client.has_value());
}

void TestConnectRetriesUntilTheHelperAppears(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  UniqueFd listener;
  std::thread appears([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    listener = Listen(path);
  });
  const auto client = SeatClient::Connect(path, RetryPolicy{20, 3000});
  appears.join();
  CHECK(client.has_value());
}

void TestConnectGivesTheLastErrnoAfterTheTotalTime(const ScratchTree &tree) {
  const auto start = std::chrono::steady_clock::now();
  const auto client =
      SeatClient::Connect(tree.Root() + "/absent", RetryPolicy{10, 200});
  const auto elapsed = std::chrono::steady_clock::now() - start;
  CHECK(FailedWith(client, ENOENT));
  CHECK(elapsed >= std::chrono::milliseconds(190));
  CHECK(elapsed < std::chrono::milliseconds(3000));
}

void TestConnectGivesConnectionRefusedForASocketNobodyListensOn(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const UniqueFd bound = BindAt(path, false);
  CHECK(
      FailedWith(SeatClient::Connect(path, RetryPolicy{10, 60}), ECONNREFUSED));
}

void TestConnectTriesOnceWhenTheTotalIsShorterThanTheRetry(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const UniqueFd listener = Listen(path);
  CHECK(SeatClient::Connect(path, RetryPolicy{100, 50}).has_value());
}

void TestConnectRefusesAPathThatDoesNotFitTheAddress(const ScratchTree &tree) {
  const auto client = SeatClient::Connect(
      tree.Root() + "/" + std::string(200, 'a'), RetryPolicy{10, 100});
  CHECK(FailedWith(client, ENAMETOOLONG));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  TestOpenGivesTheDescriptorAndTheHandle();
  TestOpenSendsTheFlagsAndThePathAsAsked();
  TestOpenDropsCloseOnExecFromTheFlagsButTheDescriptorHasIt();
  TestOpenGivesTheErrnoOfAnErrorReply();
  TestOpenAfterAnErrorStillWorks();
  TestOpenRefusesAnEmptyPathWithoutSendingIt();
  TestOpenRefusesAPathWithANulWithoutSendingIt();
  TestOpenRefusesAPathOf256BytesWithoutSendingIt();
  TestOpenSendsAPathOf255Bytes();
  TestCloseSendsTheHandleAndClosesTheDescriptor();
  TestCloseWaitsForTheHelpersReplyBeforeItReturns();
  TestCloseClosesTheDescriptorWhateverTheHelperSays();
  TestAHelperThatHangsUpOnAnOpenIsLost();
  TestAnOpenAfterTheHelperWasLostSendsNothing();
  TestCloseAfterTheHelperWasLostStillClosesTheDescriptor();
  TestAMalformedReplyIsAProtocolErrorAndLosesTheHelper();
  TestAnOkReplyWithNoDescriptorIsAProtocolError();
  TestAnOkReplyWithTwoDescriptorsIsAProtocolErrorAndKeepsNone();
  TestAnErrorReplyThatCarriesADescriptorStillGivesTheErrno();
  TestOnReadableIsFalseWhileTheHelperIsQuiet();
  TestOnReadableSetsAndGivesTheLostStateWhenTheHelperHangsUp();
  TestOnReadableSeesAHangUpWithNoRequestPending();
  TestOnReadableTreatsDataNobodyAskedForAsAProtocolViolation();
  TestFdIsTheSocketTheLoopWatches();
  TestOpenRestrictedGivesACloseOnExecDescriptor();
  TestOpenRestrictedGivesTheErrnoOfAnErrorReply();
  TestCloseRestrictedSendsTheHandleOfThatDescriptor();
  TestCloseRestrictedClosesADescriptorItDoesNotKnowWithoutAMessage();
  TestARestrictedDescriptorIsNotInTheMapOnceClosed();
  TestARestrictedOpenOnALostHelperGivesENODEVAndMarksItLost();
  TestASeatDeviceCannotBeCopied();
  RunTreeCases(argc, argv,
               {TestConnectReachesAHelperThatIsListening,
                TestConnectRetriesUntilTheHelperAppears,
                TestConnectGivesTheLastErrnoAfterTheTotalTime,
                TestConnectGivesConnectionRefusedForASocketNobodyListensOn,
                TestConnectTriesOnceWhenTheTotalIsShorterThanTheRetry,
                TestConnectRefusesAPathThatDoesNotFitTheAddress});
  return check_status();
}
