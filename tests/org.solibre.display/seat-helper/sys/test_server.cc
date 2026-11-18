// Covers: display-core R3, R6, R7, R46; scene-workers R5, R8, R13
//
// The helper's loop over real sockets in the test's scratch folder, with the
// test's own uid as `display`: the helper's `hello` first, another uid, a
// second connection, a message that is not a request or comes before `hello`,
// devices taken back and the display's processes ended when the connection
// ends or the helper stops, with or without a connection, and a take-back that
// fails.
#include "sys/server.h"

#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../../scratch_tree.h"
#include "../../socket_io.h"
#include "../../syscall_faults.h"
#include "../fake_ops.h"
#include "../fake_process_ops.h"
#include "core/connection.h"
#include "protocol/seat.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"
#include "socket_client.h"
#include "sys/listener.h"
#include "sys/stop.h"

namespace {

namespace seat = solibre::display::protocol::seat;
using solibre::display::Bind;
using solibre::display::ConnectWithLimit;
using solibre::display::DeviceHandle;
using solibre::display::FakeOps;
using solibre::display::FakeProcessOps;
using solibre::display::Listen;
using solibre::display::MakePipe;
using solibre::display::RunTreeCases;
using solibre::display::ScratchTree;
using solibre::display::SendWith;
using solibre::display::Serve;
using solibre::display::UniqueFd;
using solibre::display::WatchSignals;
using solibre::display::testing::Call;
using solibre::display::testing::SyscallFaults;

// The mode of the helper socket.
constexpr mode_t kSocketMode = 0660;

// A handle the helper never gave.
constexpr DeviceHandle kNoSuchHandle = 999;

// The pid the fake process port gives its first start, and one it never gave.
constexpr std::int32_t kFirstPid = 100;
constexpr std::int32_t kStrangerPid = 555;

// What a reaped process that a signal ended carries.
constexpr std::int32_t kKilledBySignal = 9;

// The flags of an `open`: read and write.
constexpr std::uint32_t kReadWrite = 2;

// A running helper: the listening socket in the tree, the signals it watches,
// and the loop in a thread of its own. Stopping it and reaping a child are
// signals to the test's process, as they are to the helper.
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
    auto signals = WatchSignals();
    CHECK(signals.has_value());
    if (signals) {
      signals_ = std::move(*signals);
    }
    ops_.UseRealDescriptors();
    thread_ = std::thread([this, display_uid] {
      const auto served =
          Serve(listener_.Get(), signals_.Get(), display_uid, ops_, processes_,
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
      CHECK(::kill(::getpid(), SIGTERM) == 0);
      thread_.join();
    }
  }

  /// Sends the process the signal a child's end gives; what `Reap` returns is
  /// read when the loop takes it. It is for the process, not the calling
  /// thread, so that the loop's thread reads it.
  static void ChildEnded() { CHECK(::kill(::getpid(), SIGCHLD) == 0); }

  [[nodiscard]] UniqueFd Connect() const { return ConnectWithLimit(path_); }
  /// Sends a signal to the thread the loop runs in.
  void Signal(int number) { ::pthread_kill(thread_.native_handle(), number); }
  [[nodiscard]] std::thread::id LoopThread() const { return thread_.get_id(); }
  FakeOps &Ops() { return ops_; }
  FakeProcessOps &Processes() { return processes_; }
  [[nodiscard]] bool ServedOk() const { return served_ok_; }
  [[nodiscard]] std::vector<std::string> Log() {
    const std::lock_guard<std::mutex> lock(mutex_);
    return log_;
  }

 private:
  FakeOps ops_;
  FakeProcessOps processes_;
  std::string path_;
  UniqueFd listener_;
  UniqueFd signals_;
  std::thread thread_;
  std::mutex mutex_;
  std::vector<std::string> log_;
  bool served_ok_ = false;
};

// What came back from the helper: a decoded message, or the end of the
// connection (or a message that did not decode).
struct Answer {
  std::optional<seat::FromHelper> message;
  bool closed = false;
};

Answer Next(int client) {
  auto received = solibre::display::Receive(client, seat::kMaxSize);
  if (!received) {
    return Answer{std::nullopt, true};
  }
  std::optional<solibre::display::Incoming> incoming = *std::move(received);
  if (!incoming) {
    return Answer{std::nullopt, true};
  }
  auto message = seat::DecodeFromHelper(*std::move(incoming));
  CHECK(message.has_value());
  if (!message) {
    return Answer{std::nullopt, false};
  }
  return Answer{std::move(*message), false};
}

// Sends a message with the descriptors given.
template <typename Message>
void Say(int client, const Message &message,
         const std::vector<int> &descriptors = {}) {
  const auto packet = seat::Encode(message);
  CHECK(packet.has_value());
  if (packet) {
    CHECK(SendWith(client, packet->bytes, descriptors) > 0);
  }
}

// The helper's `hello` has arrived with its versions.
void ExpectHello(int client) {
  const Answer answer = Next(client);
  const auto *hello =
      answer.message ? std::get_if<seat::Hello>(&*answer.message) : nullptr;
  CHECK(hello != nullptr);
  if (hello != nullptr) {
    CHECK(hello->min_version == seat::kMinVersion);
    CHECK(hello->max_version == seat::kMaxVersion);
  }
}

// A connection that has taken the helper's `hello` and answered it.
UniqueFd Greeted(const Helper &helper) {
  UniqueFd client = helper.Connect();
  CHECK(client.Valid());
  ExpectHello(client.Get());
  Say(client.Get(), seat::Hello{seat::kMinVersion, seat::kMaxVersion});
  return client;
}

void ExpectReply(const Answer &answer, seat::ReplyStatus status,
                 std::uint32_t value) {
  const auto *reply =
      answer.message ? std::get_if<seat::Reply>(&*answer.message) : nullptr;
  CHECK(reply != nullptr);
  if (reply != nullptr) {
    CHECK(reply->status == status);
    CHECK(reply->value == value);
  }
}

void SendOpen(int client, std::string_view path,
              const std::vector<int> &descriptors = {}) {
  Say(client, seat::Open{kReadWrite, std::string(path)}, descriptors);
}

Answer Close(int client, DeviceHandle handle) {
  Say(client, seat::Close{handle});
  return Next(client);
}

// A greeted connection that has had a request answered, so that the helper
// waits for the next.
UniqueFd GreetedAndIdle(const Helper &helper) {
  UniqueFd client = Greeted(helper);
  ExpectReply(Close(client.Get(), kNoSuchHandle), seat::ReplyStatus::kError,
              EBADF);
  return client;
}

// The helper has logged this one line and no other.
void ExpectOneLogLine(Helper &helper, const std::string &line) {
  const std::vector<std::string> log = helper.Log();
  CHECK(log.size() == 1);
  if (log.size() == 1) {
    CHECK(log[0] == line);
  }
}

// An open that the helper grants: `opened` with the handle and a descriptor.
void ExpectOpened(const UniqueFd &client, std::string_view path,
                  std::uint32_t handle) {
  SendOpen(client.Get(), path);
  const Answer answer = Next(client.Get());
  const auto *opened =
      answer.message ? std::get_if<seat::Opened>(&*answer.message) : nullptr;
  CHECK(opened != nullptr);
  if (opened != nullptr) {
    CHECK(opened->handle == handle);
    CHECK(opened->descriptor.Valid());
  }
}

// Whether the peer has closed: the next read gives end-of-file, with no reply.
bool ClosedWithoutReply(int client) {
  const Answer answer = Next(client);
  return answer.closed && !answer.message;
}

void TestTheHelperSpeaksFirstAndARequestGetsItsReplyAndItsDescriptor(
    const ScratchTree &tree) {
  const Helper helper(tree, ::getuid());
  const UniqueFd client = Greeted(helper);
  ExpectOpened(client, solibre::display::kFakeCard, 1);
  ExpectOpened(client, solibre::display::kFakeEvent, 2);
  ExpectReply(Close(client.Get(), 1), seat::ReplyStatus::kOk, 0);
  ExpectReply(Close(client.Get(), 1), seat::ReplyStatus::kError, EBADF);
  SendOpen(client.Get(), "/etc/passwd");
  ExpectReply(Next(client.Get()), seat::ReplyStatus::kError, EACCES);
}

void TestAConnectionFromAnotherUidIsClosedUnread(const ScratchTree &tree) {
  Helper helper(tree, ::getuid() + 1);
  const UniqueFd client = helper.Connect();
  CHECK(client.Valid());
  // The helper may have closed the connection already, so the send may fail.
  const auto request = seat::Encode(
      seat::Open{kReadWrite, std::string(solibre::display::kFakeCard)});
  CHECK(request.has_value());
  if (request) {
    static_cast<void>(SendWith(client.Get(), request->bytes, {}));
  }
  CHECK(ClosedWithoutReply(client.Get()));
  helper.Stop();
  CHECK(helper.Ops().Opened().empty());
  CHECK(helper.ServedOk());
}

void TestASecondConnectionIsClosedAtOnce(const ScratchTree &tree) {
  const Helper helper(tree, ::getuid());
  const UniqueFd first = Greeted(helper);
  ExpectOpened(first, solibre::display::kFakeCard, 1);
  const UniqueFd second = helper.Connect();
  CHECK(second.Valid());
  CHECK(ClosedWithoutReply(second.Get()));
  ExpectOpened(first, solibre::display::kFakeEvent, 2);
}

void TestANewConnectionIsTakenOnceTheFirstEnds(const ScratchTree &tree) {
  const Helper helper(tree, ::getuid());
  UniqueFd first = Greeted(helper);
  ExpectOpened(first, solibre::display::kFakeCard, 1);
  first.Reset();
  const UniqueFd second = Greeted(helper);
  ExpectOpened(second, solibre::display::kFakeCard, 1);
}

void TestAMessageThatIsNoRequestEndsTheConnectionWithNoReply(
    const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  const UniqueFd client = Greeted(helper);
  ExpectOpened(client, solibre::display::kFakeCard, 1);
  const std::vector<std::byte> garbage(3, std::byte{9});
  CHECK(SendWith(client.Get(), garbage, {}) == 3);
  CHECK(ClosedWithoutReply(client.Get()));
  helper.Stop();
  CHECK(helper.Ops().TakenBack() == std::vector<DeviceHandle>{1});
}

void TestAMessageThatCarriesADescriptorEndsTheConnection(
    const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  const UniqueFd client = Greeted(helper);
  const solibre::display::Pipe pipe = MakePipe();
  SendOpen(client.Get(), solibre::display::kFakeCard, {pipe.read_end.Get()});
  CHECK(ClosedWithoutReply(client.Get()));
  CHECK(helper.Ops().Opened().empty());
}

void TestARequestBeforeHelloEndsTheConnectionAndServesNothing(
    const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  const UniqueFd client = helper.Connect();
  ExpectHello(client.Get());
  SendOpen(client.Get(), solibre::display::kFakeCard);
  CHECK(ClosedWithoutReply(client.Get()));
  CHECK(helper.Ops().Opened().empty());
}

void TestAHelloWithNoCommonVersionEndsTheConnection(const ScratchTree &tree) {
  const Helper helper(tree, ::getuid());
  const UniqueFd client = helper.Connect();
  ExpectHello(client.Get());
  Say(client.Get(), seat::Hello{seat::kMaxVersion + 1, seat::kMaxVersion + 2});
  CHECK(ClosedWithoutReply(client.Get()));
}

void TestWhenTheConnectionEndsEveryDeviceIsTakenBack(const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  UniqueFd client = Greeted(helper);
  ExpectOpened(client, solibre::display::kFakeCard, 1);
  ExpectOpened(client, solibre::display::kFakeEvent, 2);
  ExpectReply(Close(client.Get(), 1), seat::ReplyStatus::kOk, 0);
  client.Reset();
  // A new connection is taken only after the old one has been dealt with.
  const UniqueFd next = Greeted(helper);
  ExpectOpened(next, solibre::display::kFakeEvent, 1);
  CHECK(helper.Ops().TakenBack() == (std::vector<DeviceHandle>{1, 2}));
}

void TestTheDisplaysProcessesAreEndedBeforeANewConnectionIsTaken(
    const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  UniqueFd client = Greeted(helper);
  ExpectOpened(client, solibre::display::kFakeCard, 1);
  CHECK(helper.Processes().Sweeps() == 0);
  client.Reset();
  const UniqueFd next = Greeted(helper);
  CHECK(helper.Processes().Sweeps() == 1);
  helper.Stop();
  CHECK(helper.Processes().Sweeps() == 2);
}

void TestATakeBackThatFailsIsLoggedAndTheLoopCarriesOn(
    const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  helper.Ops().FailTakeBack(1, EPERM);
  UniqueFd client = Greeted(helper);
  ExpectOpened(client, solibre::display::kFakeCard, 1);
  ExpectReply(Close(client.Get(), 1), seat::ReplyStatus::kOk, 0);
  const UniqueFd other = helper.Connect();
  CHECK(ClosedWithoutReply(other.Get()));
  client.Reset();
  const UniqueFd next = Greeted(helper);
  ExpectOpened(next, solibre::display::kFakeEvent, 1);
  ExpectOneLogLine(helper,
                   "seat-helper: cannot take back device1: Operation not "
                   "permitted");
}

void TestAFailedTakeBackWhenTheConnectionEndsIsLogged(const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  helper.Ops().FailTakeBack(2, EIO);
  UniqueFd client = Greeted(helper);
  ExpectOpened(client, solibre::display::kFakeCard, 1);
  ExpectOpened(client, solibre::display::kFakeEvent, 2);
  client.Reset();
  helper.Stop();
  ExpectOneLogLine(helper,
                   "seat-helper: cannot take back device2: Input/output "
                   "error");
  CHECK(helper.Ops().TakenBack() == (std::vector<DeviceHandle>{1, 2}));
}

void TestProcessesThatRemainAreLoggedAndTheLoopCarriesOn(
    const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  helper.Processes().LeaveSomeRemaining();
  UniqueFd client = Greeted(helper);
  // A reply shows the helper has read the `hello`, so the next round sees the
  // hang-up before the next connection.
  ExpectReply(Close(client.Get(), kNoSuchHandle), seat::ReplyStatus::kError,
              EBADF);
  client.Reset();
  const UniqueFd next = Greeted(helper);
  ExpectOneLogLine(helper,
                   "seat-helper: display processes remain after 5 seconds");
}

void TestStoppingWithNoConnectionEndsTheProcessesAndReturnsOk(
    const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  helper.Stop();
  CHECK(helper.ServedOk());
  CHECK(helper.Processes().Sweeps() == 1);
  CHECK(helper.Ops().TakenBack().empty());
}

void TestStoppingShutsTheConnectionBeforeTakingDevicesBack(
    const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  const UniqueFd client = Greeted(helper);
  ExpectOpened(client, solibre::display::kFakeCard, 1);
  // As the first take-back starts, the client must already see the end, and
  // the processes must already have been ended.
  std::optional<bool> client_saw_the_end;
  std::optional<int> sweeps_then;
  const int fd = client.Get();
  helper.Ops().OnTakeBack([&](DeviceHandle) {
    std::array<char, 1> byte{};
    client_saw_the_end =
        ::recv(fd, byte.data(), byte.size(), MSG_DONTWAIT) == 0;
    sweeps_then = helper.Processes().Sweeps();
  });
  helper.Stop();
  CHECK(client_saw_the_end.has_value());
  CHECK(client_saw_the_end.value_or(false));
  CHECK(sweeps_then == 1);
  CHECK(helper.Ops().TakenBack() == std::vector<DeviceHandle>{1});
  CHECK(helper.ServedOk());
}

void TestAPeerThatHangsUpBeforeTheReplyHasItsDevicesTakenBack(
    const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  UniqueFd client = Greeted(helper);
  SendOpen(client.Get(), solibre::display::kFakeCard);
  client.Reset();
  // The next connection is taken only after this one has been dealt with.
  const UniqueFd next = Greeted(helper);
  ExpectOpened(next, solibre::display::kFakeEvent, 1);
  CHECK(helper.Ops().TakenBack() == std::vector<DeviceHandle>{1});
}

// A peer that sends requests and never reads a reply must not hold the helper:
// once the replies fill the socket the connection ends, and the next one is
// served.
void TestAPeerThatNeverReadsItsRepliesIsCutOff(const ScratchTree &tree) {
  const Helper helper(tree, ::getuid());
  const UniqueFd client = Greeted(helper);
  constexpr int kMostRequests = 100000;
  const auto request = seat::Encode(seat::Close{kNoSuchHandle});
  CHECK(request.has_value());
  bool cut_off = false;
  for (int sent = 0; sent < kMostRequests && !cut_off && request; ++sent) {
    cut_off = SendWith(client.Get(), request->bytes, {}) < 0;
  }
  CHECK(cut_off);
  const UniqueFd next = Greeted(helper);
  ExpectOpened(next, solibre::display::kFakeEvent, 1);
}

void NoteSignal(int /*number*/) {}

// A signal that interrupts the wait for a connection is no reason to stop.
void TestASignalThatInterruptsTheWaitIsNoReasonToStop(const ScratchTree &tree) {
  struct sigaction action {};
  action.sa_handler = NoteSignal;
  ::sigemptyset(&action.sa_mask);
  struct sigaction before {};
  CHECK(::sigaction(SIGUSR1, &action, &before) == 0);
  Helper helper(tree, ::getuid());
  const UniqueFd client = Greeted(helper);
  constexpr int kRounds = 50;
  for (int round = 0; round < kRounds; ++round) {
    ExpectReply(Close(client.Get(), kNoSuchHandle), seat::ReplyStatus::kError,
                EBADF);
    helper.Signal(SIGUSR1);
  }
  ExpectOpened(client, solibre::display::kFakeCard, 1);
  helper.Stop();
  CHECK(helper.ServedOk());
  CHECK(::sigaction(SIGUSR1, &before, nullptr) == 0);
}

// A receive that is interrupted, or finds nothing after all, leaves the
// connection as it is (R13): its next message is served.
void TestAReceiveThatIsInterruptedOrFindsNothingLeavesTheConnection(
    const ScratchTree &tree) {
  const Helper helper(tree, ::getuid());
  const UniqueFd client = GreetedAndIdle(helper);
  for (const int error : {EINTR, EAGAIN}) {
    SyscallFaults::Script(Call::kRecvmsg, SyscallFaults::kAnyFd, {{-1, error}},
                          helper.LoopThread());
    ExpectReply(Close(client.Get(), kNoSuchHandle), seat::ReplyStatus::kError,
                EBADF);
    CHECK(SyscallFaults::Calls(Call::kRecvmsg) == 2);
  }
  ExpectOpened(client, solibre::display::kFakeCard, 1);
}

// Any other failure to receive ends the connection.
void TestAReceiveThatFailsEndsTheConnection(const ScratchTree &tree) {
  const Helper helper(tree, ::getuid());
  const UniqueFd client = GreetedAndIdle(helper);
  SyscallFaults::Script(Call::kRecvmsg, SyscallFaults::kAnyFd,
                        {{-1, ECONNRESET}}, helper.LoopThread());
  Say(client.Get(), seat::Close{kNoSuchHandle});
  CHECK(ClosedWithoutReply(client.Get()));
}

// A listening socket that is not one fails to accept, which ends the loop with
// that errno, after the display's processes are ended.
void TestAnAcceptThatFailsEndsTheLoopWithItsErrno(const ScratchTree &tree) {
  std::array<int, 2> ends{-1, -1};
  CHECK(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, ends.data()) ==
        0);
  const UniqueFd not_listening(ends[0]);
  const UniqueFd other(ends[1]);
  const std::array<char, 1> byte{'x'};
  CHECK(::write(other.Get(), byte.data(), byte.size()) == 1);
  const solibre::display::Pipe stop = MakePipe();
  FakeOps ops;
  FakeProcessOps processes;
  const auto served = Serve(
      not_listening.Get(), stop.read_end.Get(), ::getuid(), ops, processes,
      solibre::display::kFakeDevicesFolder, [](const std::string &) {});
  CHECK(!served.has_value());
  if (!served) {
    CHECK(served.error() == EINVAL);
  }
  CHECK(processes.Sweeps() == 1);
  static_cast<void>(tree);
}

// A poll that fails ends the loop with its errno, as an accept does, after the
// display's processes are ended: the helper's exit must leave none behind.
void TestAPollThatFailsEndsTheLoopWithItsErrnoAfterTheProcessesAreEnded(
    const ScratchTree &tree) {
  std::array<int, 2> ends{-1, -1};
  CHECK(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, ends.data()) ==
        0);
  const UniqueFd listener(ends[0]);
  const UniqueFd other(ends[1]);
  const solibre::display::Pipe stop = MakePipe();
  FakeOps ops;
  FakeProcessOps processes;
  SyscallFaults::Script(Call::kPoll, SyscallFaults::kAnyFd, {{-1, ENOMEM}});
  const auto served =
      Serve(listener.Get(), stop.read_end.Get(), ::getuid(), ops, processes,
            solibre::display::kFakeDevicesFolder, [](const std::string &) {});
  CHECK(!served.has_value());
  if (!served) {
    CHECK(served.error() == ENOMEM);
  }
  CHECK(processes.Sweeps() == 1);
  static_cast<void>(tree);
}

// R12: a process this connection started that has been reaped is sent as
// `ended`, before the reply to the request that follows.
void TestAReapedProcessTheConnectionStartedIsSentAsEnded(
    const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  const UniqueFd client = Greeted(helper);
  Say(client.Get(), seat::StartApp{"One"});
  ExpectReply(Next(client.Get()), seat::ReplyStatus::kOk, kFirstPid);
  helper.Processes().QueueReaped(
      {kFirstPid, seat::EndedHow::kKilled, kKilledBySignal});
  Helper::ChildEnded();
  const Answer ended = Next(client.Get());
  const auto *sent =
      ended.message ? std::get_if<seat::Ended>(&*ended.message) : nullptr;
  CHECK(sent != nullptr);
  if (sent != nullptr) {
    CHECK(sent->pid == kFirstPid);
    CHECK(sent->how == seat::EndedHow::kKilled);
    CHECK(sent->value == kKilledBySignal);
  }
  helper.Stop();
  CHECK(helper.ServedOk());
}

// R12: a reaped process the connection did not start is not reported to it,
// and the loop carries on.
void TestAReapedProcessOfAnotherConnectionIsNotSent(const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  const UniqueFd client = Greeted(helper);
  helper.Processes().QueueReaped({kStrangerPid, seat::EndedHow::kExited, 0});
  Helper::ChildEnded();
  ExpectReply(Close(client.Get(), kNoSuchHandle), seat::ReplyStatus::kError,
              EBADF);
  helper.Stop();
  CHECK(helper.ServedOk());
}

// A child that ends with no connection open is reaped all the same.
void TestAChildThatEndsWithNoConnectionIsReaped(const ScratchTree &tree) {
  Helper helper(tree, ::getuid());
  helper.Processes().QueueReaped({kStrangerPid, seat::EndedHow::kExited, 0});
  Helper::ChildEnded();
  // A connection that is served after the signal shows the loop has run it.
  const UniqueFd client = Greeted(helper);
  ExpectReply(Close(client.Get(), kNoSuchHandle), seat::ReplyStatus::kError,
              EBADF);
  helper.Stop();
  CHECK(helper.Processes().Reaps() >= 1);
}

}  // namespace

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestTheHelperSpeaksFirstAndARequestGetsItsReplyAndItsDescriptor,
       TestAConnectionFromAnotherUidIsClosedUnread,
       TestASecondConnectionIsClosedAtOnce,
       TestANewConnectionIsTakenOnceTheFirstEnds,
       TestAMessageThatIsNoRequestEndsTheConnectionWithNoReply,
       TestAMessageThatCarriesADescriptorEndsTheConnection,
       TestARequestBeforeHelloEndsTheConnectionAndServesNothing,
       TestAHelloWithNoCommonVersionEndsTheConnection,
       TestWhenTheConnectionEndsEveryDeviceIsTakenBack,
       TestTheDisplaysProcessesAreEndedBeforeANewConnectionIsTaken,
       TestATakeBackThatFailsIsLoggedAndTheLoopCarriesOn,
       TestAFailedTakeBackWhenTheConnectionEndsIsLogged,
       TestProcessesThatRemainAreLoggedAndTheLoopCarriesOn,
       TestStoppingWithNoConnectionEndsTheProcessesAndReturnsOk,
       TestStoppingShutsTheConnectionBeforeTakingDevicesBack,
       TestAPeerThatHangsUpBeforeTheReplyHasItsDevicesTakenBack,
       TestAPeerThatNeverReadsItsRepliesIsCutOff,
       TestASignalThatInterruptsTheWaitIsNoReasonToStop,
       TestAReceiveThatIsInterruptedOrFindsNothingLeavesTheConnection,
       TestAReceiveThatFailsEndsTheConnection,
       TestAnAcceptThatFailsEndsTheLoopWithItsErrno,
       TestAPollThatFailsEndsTheLoopWithItsErrnoAfterTheProcessesAreEnded,
       TestAReapedProcessTheConnectionStartedIsSentAsEnded,
       TestAReapedProcessOfAnotherConnectionIsNotSent,
       TestAChildThatEndsWithNoConnectionIsReaped});
  return check_status();
}
