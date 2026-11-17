// Covers: display-core R9, R12, R13, scene-workers R5, R16
//
// The core's side of the seat protocol against a scripted helper over a
// socket pair: a device given and given back, errno replies, paths the
// protocol refuses, close-on-exec descriptors, libinput's descriptors and a
// helper that goes away. Connecting is over a socket in a scratch folder.
#include "sys/seat_client.h"

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../../scratch_tree.h"
#include "failed_with.h"
#include "monotonic_ms.h"
#include "open_path.h"
#include "protocol/seat.h"
#include "scripted_helper.h"
#include "shared/unique_fd.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace seat = solibre::display::protocol::seat;
using solibre::display::Answer;
using solibre::display::DescriptorFlags;
using solibre::display::Error;
using solibre::display::FailedWith;
using solibre::display::HangUp;
using solibre::display::HelloListener;
using solibre::display::MakeSocketPair;
using solibre::display::MonotonicMs;
using solibre::display::Ok;
using solibre::display::OnConnect;
using solibre::display::Opened;
using solibre::display::OpenPath;
using solibre::display::RetryPolicy;
using solibre::display::RunTreeCases;
using solibre::display::ScratchTree;
using solibre::display::ScriptedHelper;
using solibre::display::SeatClient;
using solibre::display::SeatDevice;
using solibre::display::UniqueFd;
using solibre::display::Waits;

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
  if (std::holds_alternative<seat::Open>(request)) {
    return Opened(7, SomeFile());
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
  const auto &open = std::get<seat::Open>(requests.at(0));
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
  const auto &open = std::get<seat::Open>(requests.at(0));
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
  CHECK(std::get<seat::Close>(requests.at(1)).handle == 7);
  CHECK(!IsOpen(fd));
  CHECK(!pair->Lost());
}

void TestCloseWaitsForTheHelpersReplyBeforeItReturns() {
  std::mutex mutex;
  std::vector<int> order;
  const auto note = [&](int step) {
    const std::scoped_lock lock(mutex);
    order.push_back(step);
  };
  Pair pair([&](const solibre::display::Request &request) {
    if (std::holds_alternative<seat::Close>(request)) {
      note(1);
    }
    return GivesHandleSeven(request);
  });
  auto device = pair->Open("/virtual/devices/a", kReadOnly);
  CHECK(device.has_value());
  pair->Close(std::move(*device));
  note(2);
  const std::scoped_lock lock(mutex);
  CHECK(order == (std::vector<int>{1, 2}));
}

// Opens a device and gives it back; whether the descriptor was closed.
bool CloseClosesTheDescriptor(Pair &pair) {
  auto device = pair->Open("/virtual/devices/a", kReadOnly);
  CHECK(device.has_value());
  if (!device) {
    return false;
  }
  const int fd = device->fd.Get();
  pair->Close(std::move(*device));
  return !IsOpen(fd);
}

void TestCloseClosesTheDescriptorWhateverTheHelperSays() {
  int calls = 0;
  Pair pair([&calls](const solibre::display::Request &request) {
    return ++calls == 1 ? GivesHandleSeven(request) : Error(EBADF);
  });
  CHECK(CloseClosesTheDescriptor(pair));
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
  CHECK(CloseClosesTheDescriptor(pair));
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

// A pipe whose read end shows end-of-file once every copy of the write end is
// closed, which the helper's reply passes on and the client must close.
// poll.h is the header musl and glibc both have; the check wants glibc's
// <sys/poll.h>.
// NOLINTBEGIN(misc-include-cleaner,misc-non-private-member-variables-in-classes)
struct WatchedPipe {
  WatchedPipe() {
    std::array<int, 2> ends{-1, -1};
    CHECK(::pipe2(ends.data(), O_CLOEXEC | O_NONBLOCK) == 0);
    read_end = UniqueFd(ends[0]);
    write_end = ends[1];
  }
  // The helper closes its copy just after it sends, so the hang-up may come a
  // moment after the call that gave the descriptor returns.
  [[nodiscard]] bool WriteEndIsGone() const {
    constexpr int kPatienceMs = 2000;
    pollfd entry{read_end.Get(), POLLIN, 0};
    return ::poll(&entry, 1, kPatienceMs) == 1 &&
           (entry.revents & POLLHUP) != 0;
  }
  UniqueFd read_end;
  int write_end = -1;  // The helper closes it once it has sent it.
};
// NOLINTEND(misc-include-cleaner,misc-non-private-member-variables-in-classes)

void TestAnOpenedWithTwoDescriptorsIsAProtocolErrorAndKeepsNone() {
  const WatchedPipe first;
  const WatchedPipe second;
  Pair pair([&](const solibre::display::Request &) {
    Answer answer = Opened(3, first.write_end);
    answer.descriptors.push_back(second.write_end);
    return answer;
  });
  CHECK(FailedWith(pair->Open("/virtual/devices/a", kReadOnly), EPROTO));
  CHECK(pair->Lost());
  CHECK(first.WriteEndIsGone());
  CHECK(second.WriteEndIsGone());
}

void TestAnErrorReplyThatCarriesADescriptorIsAProtocolErrorAndKeepsNone() {
  const WatchedPipe pipe;
  Pair pair([&](const solibre::display::Request &) {
    Answer answer = Error(EACCES);
    answer.descriptors = {pipe.write_end};
    return answer;
  });
  CHECK(FailedWith(pair->Open("/virtual/devices/a", kReadOnly), EPROTO));
  CHECK(pair->Lost());
  CHECK(pipe.WriteEndIsGone());
}

// A path that is 255 bytes long but holds a NUL is refused as invalid, not as
// too long.
void TestAPathOf255BytesWithANulIsInvalidNotTooLong() {
  Pair pair(GivesHandleSeven);
  std::string path(255, 'a');
  path[10] = '\0';
  CHECK(FailedWith(pair->Open(path, kReadOnly), EINVAL));
  CHECK(pair.Requests().empty());
}

// The retry on an interrupted read is for a read that failed with EINTR, not
// for an errno left behind, whether the read gave a reply or the end.
void TestAStaleInterruptedErrnoIsNoReasonToReadAgain() {
  Pair answers(GivesHandleSeven);
  errno = EINTR;
  CHECK(answers->Open("/virtual/devices/a", kReadOnly).has_value());
  Pair hangs_up([](const solibre::display::Request &) { return HangUp(); });
  errno = EINTR;
  CHECK(FailedWith(hangs_up->Open("/virtual/devices/a", kReadOnly), ENODEV));
}

// A read that fails with anything but EINTR is the end of the helper, not a
// reason to read again: here the wait for the reply times out.
void TestAReadThatFailsForAnotherReasonLosesTheHelper() {
  auto [client_end, helper_end] = solibre::display::MakeSocketPair();
  const timeval limit{0, 50000};
  // SOL_SOCKET and SO_RCVTIMEO come from the headers behind <sys/socket.h>.
  // NOLINTNEXTLINE(misc-include-cleaner)
  ::setsockopt(client_end.Get(), SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
  const auto client = SeatClient::Adopt(std::move(client_end));
  CHECK(FailedWith(client->Open("/virtual/devices/a", kReadOnly), ENODEV));
  CHECK(client->Lost());
  CHECK(helper_end.Valid());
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
  const auto &open = std::get<seat::Open>(requests.at(0));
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
    if (std::holds_alternative<seat::Open>(request)) {
      return Opened(static_cast<std::uint32_t>(next++), SomeFile());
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
  CHECK(std::get<seat::Close>(requests.at(2)).handle == 11);
  CHECK(std::get<seat::Close>(requests.at(3)).handle == 10);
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

// A clock that only the waits move, and the waits it was asked for, in place of
// the real time.
class FakeTime : public Waits {
 public:
  double NowMs() override { return now_; }
  void SleepMs(int milliseconds) override {
    waits_.push_back(milliseconds);
    now_ += milliseconds;
    if (on_wait_) {
      on_wait_(waits_.size());
    }
  }

  /// Calls `act` with the number of waits so far after each wait.
  void AfterEachWait(std::function<void(std::size_t)> act) {
    on_wait_ = std::move(act);
  }
  [[nodiscard]] const std::vector<int> &Waited() const { return waits_; }

 private:
  double now_ = 0;
  std::vector<int> waits_;
  std::function<void(std::size_t)> on_wait_;
};

// A helper listening at `path` that treats each connection as `action` says.
std::unique_ptr<HelloListener> ListenAt(const std::string &path,
                                        std::vector<OnConnect> actions) {
  return std::make_unique<HelloListener>(Listen(path), std::move(actions));
}

void TestConnectReachesAHelperThatIsListening(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const auto helper = ListenAt(path, {OnConnect::kHello});
  const auto client = SeatClient::Connect(path, RetryPolicy{10, 500});
  CHECK(client.has_value());
}

void TestConnectAnswersTheHelpersHelloWithItsOwn(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const auto helper = ListenAt(path, {OnConnect::kHello});
  const auto client = SeatClient::Connect(path, RetryPolicy{10, 500});
  CHECK(client.has_value());
  const auto hello = helper->ClientHello();
  CHECK(hello.has_value());
  if (hello) {
    CHECK(hello->min_version == seat::kMinVersion);
    CHECK(hello->max_version == seat::kMaxVersion);
  }
}

void TestConnectTriesAgainWhenTheConnectionEndsBeforeTheHello(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const auto helper = ListenAt(path, {OnConnect::kHangUp, OnConnect::kHello});
  FakeTime time;
  const auto client = SeatClient::Connect(path, RetryPolicy{20, 3000}, &time);
  CHECK(client.has_value());
  CHECK(time.Waited() == (std::vector<int>{20}));
  CHECK(helper->Accepted() == 2);
}

void TestConnectKeepsTryingWhileTheConnectionEndsBeforeTheHello(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const auto helper = ListenAt(path, {OnConnect::kHangUp});
  FakeTime time;
  CHECK(FailedWith(SeatClient::Connect(path, RetryPolicy{10, 30}, &time),
                   EPROTO));
  // It kept trying within the total, as it does for a refusal (R16).
  CHECK(time.Waited() == (std::vector<int>{10, 10, 10}));
}

// R5: a first message that is not `hello`, or one with no version in common, is
// a protocol error, which trying again does not mend.
void TestConnectGivesProtocolErrorAtOnceForAHelperThatGreetsWrong(
    const ScratchTree &tree) {
  for (const OnConnect action :
       {OnConnect::kBadHello, OnConnect::kWrongFirst}) {
    const std::string path =
        tree.Root() + "/socket" + std::to_string(static_cast<int>(action));
    const auto helper = ListenAt(path, {action});
    FakeTime time;
    CHECK(FailedWith(SeatClient::Connect(path, RetryPolicy{10, 30}, &time),
                     EPROTO));
    CHECK(time.Waited().empty());
    CHECK(helper->Accepted() == 1);
  }
}

void TestConnectRetriesUntilTheHelperAppears(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  std::unique_ptr<HelloListener> listener;
  FakeTime time;
  time.AfterEachWait([&](std::size_t waited) {
    if (waited == 3) {
      listener = ListenAt(path, {OnConnect::kHello});
    }
  });
  const auto client = SeatClient::Connect(path, RetryPolicy{20, 3000}, &time);
  CHECK(client.has_value());
  CHECK(time.Waited() == (std::vector<int>{20, 20, 20}));
}

void TestConnectGivesTheLastErrnoAfterTheTotalTime(const ScratchTree &tree) {
  FakeTime time;
  const auto client = SeatClient::Connect(tree.Root() + "/absent",
                                          RetryPolicy{100, 250}, &time);
  CHECK(FailedWith(client, ENOENT));
  // Tries at 0, 100 and 200 ms: a fourth would start after the 250.
  CHECK(time.Waited() == (std::vector<int>{100, 100}));
}

void TestConnectTriesAgainWhenTheNextTryEndsExactlyAtTheTotal(
    const ScratchTree &tree) {
  FakeTime time;
  const auto client = SeatClient::Connect(tree.Root() + "/absent",
                                          RetryPolicy{100, 300}, &time);
  CHECK(FailedWith(client, ENOENT));
  CHECK(time.Waited() == (std::vector<int>{100, 100, 100}));
}

void TestConnectUsesTheSystemsTimeWhenGivenNone(const ScratchTree &tree) {
  const double start = MonotonicMs();
  const std::clock_t cpu_start = std::clock();
  const auto client =
      SeatClient::Connect(tree.Root() + "/absent", RetryPolicy{10, 30});
  const double elapsed_ms = MonotonicMs() - start;
  const double cpu_ms =
      1000.0 * static_cast<double>(std::clock() - cpu_start) / CLOCKS_PER_SEC;
  CHECK(FailedWith(client, ENOENT));
  // Two waits of 10 ms fit before the 30 ms total, and a sleep never returns
  // early, so this lower bound holds on any machine. The process was asleep for
  // most of it: a wait that spins until the clock passes burns the same time
  // as CPU time.
  CHECK(elapsed_ms >= 20);
  CHECK(cpu_ms < 10);
}

void TestConnectGivesConnectionRefusedForASocketNobodyListensOn(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const UniqueFd bound = BindAt(path, false);
  FakeTime time;
  CHECK(FailedWith(SeatClient::Connect(path, RetryPolicy{10, 60}, &time),
                   ECONNREFUSED));
}

void TestConnectTriesOnceWhenTheTotalIsShorterThanTheRetry(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/socket";
  const auto listener = ListenAt(path, {OnConnect::kHello});
  CHECK(SeatClient::Connect(path, RetryPolicy{100, 50}).has_value());
}

void TestConnectTakesAPathOfTheLongestLengthAndRefusesOneByteMore(
    const ScratchTree &tree) {
  const std::string base = tree.Root() + "/";
  const std::size_t longest = sizeof(sockaddr_un::sun_path) - 1;
  const std::string fits = base + std::string(longest - base.size(), 's');
  const auto listener = ListenAt(fits, {OnConnect::kHello});
  CHECK(SeatClient::Connect(fits, RetryPolicy{10, 10}).has_value());
  const std::string too_long = fits + "s";
  CHECK(FailedWith(SeatClient::Connect(too_long, RetryPolicy{10, 10}),
                   ENAMETOOLONG));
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
  TestAnOpenedWithTwoDescriptorsIsAProtocolErrorAndKeepsNone();
  TestAnErrorReplyThatCarriesADescriptorIsAProtocolErrorAndKeepsNone();
  TestAPathOf255BytesWithANulIsInvalidNotTooLong();
  TestAStaleInterruptedErrnoIsNoReasonToReadAgain();
  TestAReadThatFailsForAnotherReasonLosesTheHelper();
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
                TestConnectAnswersTheHelpersHelloWithItsOwn,
                TestConnectTriesAgainWhenTheConnectionEndsBeforeTheHello,
                TestConnectKeepsTryingWhileTheConnectionEndsBeforeTheHello,
                TestConnectGivesProtocolErrorAtOnceForAHelperThatGreetsWrong,
                TestConnectRetriesUntilTheHelperAppears,
                TestConnectGivesTheLastErrnoAfterTheTotalTime,
                TestConnectTriesAgainWhenTheNextTryEndsExactlyAtTheTotal,
                TestConnectUsesTheSystemsTimeWhenGivenNone,
                TestConnectTakesAPathOfTheLongestLengthAndRefusesOneByteMore,
                TestConnectGivesConnectionRefusedForASocketNobodyListensOn,
                TestConnectTriesOnceWhenTheTotalIsShorterThanTheRetry,
                TestConnectRefusesAPathThatDoesNotFitTheAddress});
  return check_status();
}
