// Covers: scene-workers R21, R23, R31, R33
//
// The worker's driver over its real parts and socket pairs for the core and
// the app: the first handshake, protocol errors and their statuses, packets
// skipped before the app's `join`, the end of the worker, and a reconnect.
#include "sys/driver.h"

#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "../../../support/cxx/scratch_tree.h"
#include "../../socket_client.h"
#include "../../syscall_faults.h"
#include "../core/fake_unicode.h"
#include "core/worker.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "script.h"
#include "shared/transport.h"
#include "sys/buffers.h"
#include "sys/core_channel.h"
#include "sys/loop.h"
#include "sys/output.h"
#include "sys/reconnect.h"

// The ids and sizes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Buffers;
using solibre::display::ConnectWithLimit;
using solibre::display::CoreChannel;
using solibre::display::Driver;
using solibre::display::Incoming;
using solibre::display::Loop;
using solibre::display::LoopHandler;
using solibre::display::Output;
using solibre::display::Worker;
using solibre::display::testing::Call;
using solibre::display::testing::FakeUnicode;
using solibre::display::testing::Is;
using solibre::display::testing::MakeSocketPair;
// jscpd:ignore-start (the worker's sandboxed test names the same helpers)
using solibre::display::testing::NextToApp;
using solibre::display::testing::NextToCore;
using solibre::display::testing::SendBytes;
using solibre::display::testing::SendHandshake;
using solibre::display::testing::SendTo;
using solibre::display::testing::SocketPair;
using solibre::display::testing::SyscallFaults;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;
// jscpd:ignore-end
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;

// What the loop gives the driver, passed on, and the loop stopped once the
// event the case waits for has been handled.
class Watch final : public LoopHandler {
 public:
  enum class Until { kNever, kAppEnded, kReconnected, kLost, kTimeout };

  Watch(Driver &driver, Until until) : driver_(&driver), until_(until) {}
  void Attach(Loop &loop) { loop_ = &loop; }

  void OnCorePacket(Incoming &&packet) override {
    driver_->OnCorePacket(std::move(packet));
  }
  void OnAppPacket(Incoming &&packet) override {
    driver_->OnAppPacket(std::move(packet));
  }
  void OnAppEnded() override {
    driver_->OnAppEnded();
    Stop(Until::kAppEnded);
  }
  bool WantsAppWritable() override { return driver_->WantsAppWritable(); }
  void OnAppWritable() override { driver_->OnAppWritable(); }
  void OnChannelLost() override {
    driver_->OnChannelLost();
    Stop(Until::kLost);
  }
  UniqueFd TakeReconnect() override { return driver_->TakeReconnect(); }
  void OnReconnected() override {
    driver_->OnReconnected();
    Stop(Until::kReconnected);
  }
  int WaitMs() override {
    return until_ == Until::kTimeout ? wait_ms_ : driver_->WaitMs();
  }
  void OnTimeout() override {
    driver_->OnTimeout();
    Stop(Until::kTimeout);
  }
  void WaitFor(int milliseconds) { wait_ms_ = milliseconds; }

 private:
  void Stop(Until event) {
    if (event == until_) {
      loop_->Stop(0);
    }
  }

  Driver *driver_;
  Until until_;
  Loop *loop_ = nullptr;
  int wait_ms_ = -1;
};

// A worker over its real parts, a scripted core and a scripted app.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain record of the test's own ends.
struct Rig {
  SocketPair app = MakeSocketPair();
  SocketPair core = MakeSocketPair();
  CoreChannel channel;
  Buffers buffers{channel};
  Output output;
  FakeUnicode unicode;
  Worker worker;
  std::vector<std::string> printed;
  Driver driver;

  Rig()
      : output(std::move(app.mine), channel, buffers),
        worker((channel.Use(std::move(core.mine)), output), unicode),
        driver(worker, output, channel,
               [this](std::string_view line) { printed.emplace_back(line); }) {}

  // Runs a loop over the app and the core until the case's event.
  int Run(Watch::Until until, int listener = -1,
          ::uid_t display_uid = ::getuid(), int wait_ms = -1) {
    auto epoll = solibre::display::MakeEpoll();
    Expect(epoll.has_value());
    Watch watch(driver, until);
    watch.WaitFor(wait_ms);
    Loop loop(*std::move(epoll), channel, watch);
    watch.Attach(loop);
    driver.Attach(loop, listener, display_uid);
    // The app's descriptor is closed once the app has ended.
    Expect(output.AppFd() < 0 || loop.WatchApp(output.AppFd()).has_value());
    // The listener is watched first, so a connection that was waiting is
    // served before the core's packets that were waiting.
    if (listener >= 0) {
      Expect(loop.WatchListener(listener).has_value());
    }
    if (channel.Valid()) {
      Expect(loop.WatchCore().has_value());
    }
    return loop.Run();
  }

  // The first handshake, which `Start` takes.
  void Begin() {
    SendHandshake(core.peer.Get(), true);
    Expect(driver.Start());
  }

  // The first handshake, and the app's `join`.
  void BeginAndJoin() {
    Begin();
    Join();
  }

  // The loop ends the worker with status 2 for a problem of the app, which it
  // printed on one line.
  void ExpectTheAppEndsTheWorker() {
    Expect(Run(Watch::Until::kNever) == 2);
    Expect(printed.size() == 1);
    Expect(printed.front().starts_with("display-worker: app: "));
  }

  void Join() const {
    SendTo(app.peer.Get(), app::Hello{2, 2});
    SendTo(app.peer.Get(), app::Join{3});
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestTheCoresFirstHandshakeGivesTheWorkerItsThemeAndTheAppItsSession() {
  Rig rig;
  rig.Begin();
  Expect(rig.worker.Ready());
  Expect(Is<worker::Hello>(NextToCore(rig.core.peer.Get())));
  Expect(Is<app::Hello>(NextToApp(rig.app.peer.Get())));
  const auto session = NextToApp(rig.app.peer.Get());
  Expect(Is<app::Session>(session));
  Expect(rig.printed.empty());
}

void TestAProblemOfTheCoreBeforeTheThemeIsPrintedAndFailsTheStart() {
  Rig rig;
  SendTo(rig.core.peer.Get(), worker::Start{3});
  Expect(!rig.driver.Start());
  Expect(rig.printed ==
         std::vector<std::string>{"display-worker: core: expected hello"});
  Expect(rig.driver.ExitStatus() == 1);
}

void TestAPacketTheDecoderRejectsBeforeTheThemeFailsTheStart() {
  Rig rig;
  SendBytes(rig.core.peer.Get(), {0xFF});
  Expect(!rig.driver.Start());
  Expect(rig.printed.size() == 1);
  Expect(rig.printed.front().starts_with("display-worker: core: "));
  Expect(rig.driver.ExitStatus() == 1);
}

void TestACoreThatEndsBeforeItsThemeFailsTheStart() {
  Rig rig;
  rig.core.peer.Reset();
  Expect(!rig.driver.Start());
  Expect(rig.printed == std::vector<std::string>{
                            "display-worker: core: the channel ended before "
                            "the theme"});
}

// The theme's packets are queued, and the first calls that read the core's
// channel give these errors before the real ones.
bool StartAfter(
    const std::vector<solibre::display::testing::FaultStep> &steps) {
  Rig rig;
  SendHandshake(rig.core.peer.Get(), true);
  SyscallFaults::Script(Call::kRecvmsg, rig.channel.Fd(), steps);
  return rig.driver.Start();
}

void TestAReceiveThatIsInterruptedOrFindsNothingIsReadAgain() {
  Expect(StartAfter({{-1, EINTR}}));
  Expect(StartAfter({{-1, EAGAIN}}));
  Expect(StartAfter({{-1, EINTR}, {-1, EAGAIN}, {-1, EINTR}}));
}

void TestAReceiveThatFailsForAnotherReasonLosesTheChannel() {
  Rig rig;
  SendHandshake(rig.core.peer.Get(), true);
  SyscallFaults::Script(Call::kRecvmsg, rig.channel.Fd(), {{-1, ECONNRESET}});
  Expect(!rig.driver.Start());
  Expect(rig.printed ==
         std::vector<std::string>{"display-worker: core: the channel ended "
                                  "before the theme"});
}

// How many times the start waited for the core's channel to be readable.
int WaitsOfAStart(
    const std::vector<solibre::display::testing::FaultStep> &steps) {
  Rig rig;
  SendHandshake(rig.core.peer.Get(), true);
  SyscallFaults::Script(Call::kPoll, rig.channel.Fd(), steps);
  Expect(rig.driver.Start());
  return SyscallFaults::Calls(Call::kPoll);
}

void TestAWaitThatIsInterruptedIsMadeAgain() {
  const int plain = WaitsOfAStart({});
  Expect(plain >= 1);
  Expect(WaitsOfAStart({{-1, EINTR}}) == plain + 1);
  Expect(WaitsOfAStart({{-1, EINTR}, {-1, EINTR}}) == plain + 2);
}

// Covers: toolkit-demo R46: the loop waits with a timeout to the handler's
// deadline, and with none waits for ever.
void TestTheLoopWaitsToTheHandlersDeadlineAndThenSaysSo() {
  Rig rig;
  rig.Begin();
  const auto started = std::chrono::steady_clock::now();
  Expect(rig.Run(Watch::Until::kTimeout, -1, ::getuid(), 40) == 0);
  const auto waited = std::chrono::steady_clock::now() - started;
  Expect(waited >= std::chrono::milliseconds(35));
  Expect(waited < std::chrono::seconds(10));
}

// A worker with nothing moving has no deadline for the loop.
void TestADriverOfAWorkerWithNothingMovingHasNoWait() {
  Rig rig;
  rig.Begin();
  Expect(rig.driver.WaitMs() == -1);
}

// Covers: toolkit-demo R34, R48: a worker with nothing kept for its app does
// not ask the loop to watch the app for writing.
void TestADriverOfAWorkerWithNothingKeptDoesNotWantTheAppWritable() {
  Rig rig;
  rig.BeginAndJoin();
  Expect(!rig.driver.WantsAppWritable());
  rig.driver.OnAppWritable();
  Expect(rig.printed.empty());
}

void TestAProblemOfTheCoreInTheLoopEndsTheWorkerWithOne() {
  Rig rig;
  rig.Begin();
  SendBytes(rig.core.peer.Get(), {0xFF});
  Expect(rig.Run(Watch::Until::kNever) == 1);
  Expect(rig.printed.size() == 1);
  Expect(rig.printed.front().starts_with("display-worker: core: "));
}

void TestAProblemOfTheAppEndsTheWorkerWithTwo() {
  Rig rig;
  rig.BeginAndJoin();
  SendBytes(rig.app.peer.Get(), {0xFF});
  rig.ExpectTheAppEndsTheWorker();
}

void TestAnAppRuleBrokenAfterTheJoinEndsTheWorkerWithTwo() {
  Rig rig;
  rig.BeginAndJoin();
  SendTo(rig.app.peer.Get(), app::NodeAdd{1, 5, 0, app::NodeKind::kBox, 0, 0});
  rig.ExpectTheAppEndsTheWorker();
}

void TestPacketsBeforeTheJoinAreSkippedUndecoded() {
  Rig rig;
  rig.Begin();
  // Neither is a message a decoder takes, and neither is read as one.
  SendBytes(rig.app.peer.Get(), {0xFF, 1, 2});
  SendTo(rig.app.peer.Get(), app::Commit{});
  rig.Join();
  SendBytes(rig.app.peer.Get(), {0xFF});
  rig.ExpectTheAppEndsTheWorker();
}

void TestTheWorkerEndsWithZeroWhenItsAppIsGoneAndItsLastWindowIsClosed() {
  Rig rig;
  rig.BeginAndJoin();
  SendTo(rig.app.peer.Get(), app::CreateWindow{1, "t", 100, 80, 64, 64, false});
  SendTo(rig.app.peer.Get(), app::Commit{});
  // A peer that closes with the worker's `hello` and `session` unread would
  // reset the connection and lose what it sent.
  Expect(Is<app::Hello>(NextToApp(rig.app.peer.Get())));
  Expect(Is<app::Session>(NextToApp(rig.app.peer.Get())));
  rig.app.peer.Reset();
  Expect(rig.Run(Watch::Until::kAppEnded) == 0);
  // The worker closed its end of the connection.
  Expect(rig.output.AppFd() == -1);
  // The core saw the window, its two buffers, a first frame and the app gone.
  const int core = rig.core.peer.Get();
  Expect(Is<worker::Hello>(NextToCore(core)));
  Expect(Is<worker::Window>(NextToCore(core)));
  Expect(Is<worker::Buffer>(NextToCore(core)));
  Expect(Is<worker::Buffer>(NextToCore(core)));
  Expect(Is<worker::Frame>(NextToCore(core)));
  Expect(Is<worker::AppGone>(NextToCore(core)));
  // The core closes the window: the worker tells it so and ends.
  SendTo(core, worker::Close{1});
  Expect(rig.Run(Watch::Until::kNever) == 0);
  Expect(Is<worker::WindowGone>(NextToCore(core)));
  Expect(rig.printed.empty());
}

// The worker's reconnect socket in the tree, bound for this process.
std::optional<UniqueFd> BoundReconnect(const ScratchTree &tree) {
  auto listener = solibre::display::BindReconnect(tree.Root(), ::getpid());
  Expect(listener.has_value());
  if (!listener) {
    return std::nullopt;
  }
  return *std::move(listener);
}

// A client connected to that socket.
UniqueFd ConnectedToReconnect(const ScratchTree &tree) {
  UniqueFd client =
      ConnectWithLimit(tree.Root() + '/' + std::to_string(::getpid()));
  Expect(client.Valid());
  return client;
}

void TestALostChannelIsToldToTheWorkerAndAReconnectStartsAHandshake(
    const ScratchTree &tree) {
  Rig rig;
  rig.Begin();
  const auto listener = BoundReconnect(tree);
  if (!listener) {
    return;
  }
  rig.core.peer.Reset();
  Expect(rig.Run(Watch::Until::kLost, listener->Get()) == 0);
  const UniqueFd client = ConnectedToReconnect(tree);
  Expect(rig.Run(Watch::Until::kReconnected, listener->Get()) == 0);
  // The worker's hello is the first thing the new channel carries.
  const auto first = NextToCore(client.Get());
  Expect(Is<worker::Hello>(first));
  Expect(rig.channel.Valid());
}

void TestAConnectionOfAnotherUidIsRefusedAndTheWorkerGoesOn(
    const ScratchTree &tree) {
  Rig rig;
  rig.Begin();
  const auto listener = BoundReconnect(tree);
  if (!listener) {
    return;
  }
  const UniqueFd client = ConnectedToReconnect(tree);
  SendBytes(rig.core.peer.Get(), {0xFF});
  Expect(rig.Run(Watch::Until::kNever, listener->Get(), ::getuid() + 1) == 1);
  // The stranger saw its connection end; the core's problem is all that was
  // printed.
  std::array<char, 4> byte{};
  Expect(::recv(client.Get(), byte.data(), byte.size(), 0) == 0);
  Expect(rig.printed.size() == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  TestTheCoresFirstHandshakeGivesTheWorkerItsThemeAndTheAppItsSession();
  TestAProblemOfTheCoreBeforeTheThemeIsPrintedAndFailsTheStart();
  TestAPacketTheDecoderRejectsBeforeTheThemeFailsTheStart();
  TestACoreThatEndsBeforeItsThemeFailsTheStart();
  TestAReceiveThatIsInterruptedOrFindsNothingIsReadAgain();
  TestAReceiveThatFailsForAnotherReasonLosesTheChannel();
  TestAWaitThatIsInterruptedIsMadeAgain();
  TestTheLoopWaitsToTheHandlersDeadlineAndThenSaysSo();
  TestADriverOfAWorkerWithNothingMovingHasNoWait();
  TestADriverOfAWorkerWithNothingKeptDoesNotWantTheAppWritable();
  TestAProblemOfTheCoreInTheLoopEndsTheWorkerWithOne();
  TestAProblemOfTheAppEndsTheWorkerWithTwo();
  TestAnAppRuleBrokenAfterTheJoinEndsTheWorkerWithTwo();
  TestPacketsBeforeTheJoinAreSkippedUndecoded();
  TestTheWorkerEndsWithZeroWhenItsAppIsGoneAndItsLastWindowIsClosed();
  RunTreeCases(argc, argv,
               {TestALostChannelIsToldToTheWorkerAndAReconnectStartsAHandshake,
                TestAConnectionOfAnotherUidIsRefusedAndTheWorkerGoesOn});
  return check_status();
}
