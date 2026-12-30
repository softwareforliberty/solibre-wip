// Covers: scene-workers R6, R33
//
// The one sender to the core and the loop that owns the watches, over socket
// pairs: a full channel is waited for, a channel that ends during the wait is
// lost, and the loop tells the worker once, after the handler that sent has
// returned, with none of the lost channel's queued packets.
#include "sys/core_channel.h"

#include <fcntl.h>
#include <sys/socket.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../syscall_faults.h"
#include "kit/unique_fd.h"
#include "shared/transport.h"
#include "sys/loop.h"

// The sizes and delays are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::CoreChannel;
using solibre::display::Incoming;
using solibre::display::Loop;
using solibre::display::LoopHandler;
using solibre::display::Outgoing;
using solibre::display::testing::Call;
using solibre::display::testing::SyscallFaults;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;

struct Pair {
  UniqueFd mine;
  UniqueFd peer;
};

Pair MakePair() {
  std::array<int, 2> fds{};
  Expect(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, fds.data()) ==
         0);
  // The test's own end never blocks, so a read of an empty queue returns.
  // fcntl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  ::fcntl(fds[1], F_SETFL, O_NONBLOCK);
  return {.mine = UniqueFd(fds[0]), .peer = UniqueFd(fds[1])};
}

Outgoing Packet(std::size_t bytes, char fill = 'x') {
  Outgoing outgoing;
  outgoing.bytes.assign(bytes, static_cast<std::byte>(fill));
  return outgoing;
}

// Sends until the channel is full, so the next send has to wait.
int Fill(CoreChannel &channel, int fd) {
  const int small = 4096;
  ::setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &small, sizeof small);
  int sent = 0;
  while (solibre::display::Send(fd, Packet(1024))) {
    ++sent;
  }
  Expect(sent > 0);
  Expect(channel.Valid());
  return sent;
}

// Reads what is queued for the peer and counts it.
int Drain(int fd) {
  int count = 0;
  while (true) {
    auto received = solibre::display::Receive(fd, 4096);
    if (!received || !*received) {
      return count;
    }
    ++count;
  }
}

// Sends one more packet to a channel that holds `queued`, while a reader
// empties its peer a moment on: the channel stays whole, and every packet comes
// out.
void SendWhileTheReaderCatchesUp(CoreChannel &channel, int peer, int queued) {
  int read = 0;
  std::thread reader([peer, &read] {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    read = Drain(peer);
  });
  channel.Send(Packet(1024, 'z'));
  reader.join();
  Expect(channel.Valid());
  Expect(!channel.Lost());
  Expect(read + Drain(peer) == queued + 1);
}

// A channel whose peer nobody reads, filled until the next send would wait.
class FullChannel {
 public:
  FullChannel()
      : pair_(MakePair()),
        peer_(pair_.peer.Get()),
        queued_((channel_.Use(std::move(pair_.mine)),
                 Fill(channel_, channel_.Fd()))) {}

  CoreChannel &Channel() { return channel_; }
  [[nodiscard]] int Peer() const { return peer_; }
  [[nodiscard]] int Queued() const { return queued_; }

 private:
  Pair pair_;
  int peer_;
  CoreChannel channel_;
  int queued_;
};

void TestASendToAFullChannelWaitsUntilThePeerReads() {
  FullChannel full;
  SendWhileTheReaderCatchesUp(full.Channel(), full.Peer(), full.Queued());
}

void TestAWaitThatIsInterruptedIsMadeAgain() {
  FullChannel full;
  SyscallFaults::Script(
      Call::kPpoll, full.Channel().Fd(),
      {{.result = -1, .error = EINTR}, {.result = -1, .error = EINTR}});
  SendWhileTheReaderCatchesUp(full.Channel(), full.Peer(), full.Queued());
  Expect(SyscallFaults::Calls(Call::kPpoll) >= 3);
}

void TestAWaitThatFailsLosesTheChannel() {
  FullChannel full;
  SyscallFaults::Script(Call::kPpoll, full.Channel().Fd(),
                        {{.result = -1, .error = ENOMEM}});
  full.Channel().Send(Packet(1024));
  Expect(full.Channel().Lost());
  Expect(!full.Channel().Valid());
}

void TestAPeerThatClosesDuringTheWaitLosesTheChannel() {
  Pair pair = MakePair();
  CoreChannel channel;
  channel.Use(std::move(pair.mine));
  Fill(channel, channel.Fd());
  std::thread closer([peer = std::move(pair.peer)] mutable {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    peer.Reset();
  });
  channel.Send(Packet(1024));
  closer.join();
  Expect(channel.Lost());
  Expect(!channel.Valid());
  // A later send is dropped: it returns at once and changes nothing.
  channel.Send(Packet(8));
  Expect(channel.Lost());
  Expect(channel.TakeLost());
  Expect(channel.Fd() == -1);
  Expect(!channel.TakeLost());
  Expect(channel.Lost());
}

// Covers: desktop R22: a menu message that finds the channel full is not
// taken and is not waited for; the channel stays whole.
void TestATrySendToAFullChannelIsRefusedAndNotWaitedFor() {
  FullChannel full;
  Expect(!full.Channel().TrySend(Packet(1024)));
  Expect(full.Channel().Valid());
  Expect(Drain(full.Peer()) == full.Queued());
  Expect(full.Channel().TrySend(Packet(1024)));
}

// Covers: desktop R22: a message with no channel, or a channel that ended,
// has nothing to wait for and is taken (dropped).
void TestATrySendWithNoChannelOrAClosedPeerIsTaken() {
  CoreChannel none;
  Expect(none.TrySend(Packet(8)));
  Pair pair = MakePair();
  CoreChannel channel;
  channel.Use(std::move(pair.mine));
  pair.peer.Reset();
  Expect(channel.TrySend(Packet(8)));
  Expect(channel.Lost());
}

void TestASendToAClosedPeerLosesTheChannelAtOnce() {
  Pair pair = MakePair();
  CoreChannel channel;
  channel.Use(std::move(pair.mine));
  pair.peer.Reset();
  channel.Send(Packet(8));
  Expect(channel.Lost());
}

void TestASendWithNoChannelIsDropped() {
  CoreChannel channel;
  channel.Send(Packet(8));
  Expect(!channel.Valid());
  Expect(!channel.Lost());
  Expect(channel.Fd() == -1);
}

void TestTheNextChannelEndsTheLoss() {
  Pair first = MakePair();
  CoreChannel channel;
  channel.Use(std::move(first.mine));
  channel.MarkLost();
  Expect(channel.Lost());
  Pair second = MakePair();
  channel.Use(std::move(second.mine));
  Expect(!channel.Lost());
  Expect(channel.Valid());
}

// Plain records that the cases read and set, and a handler that takes a packet
// by reference to look at, not to keep.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,cppcoreguidelines-rvalue-reference-param-not-moved)

// Records what the loop gives it, and does what the case says on the first
// app packet.
class Recorder : public LoopHandler {
 public:
  Recorder(Loop *&loop, CoreChannel &channel)
      : loop_(loop), channel_(channel) {}

  void OnCorePacket(Incoming &&packet) override {
    events.push_back("core " + std::to_string(packet.bytes.size()));
    if (stop_on_core) {
      loop_->Stop(7);
    }
  }
  void OnAppPacket(Incoming &&packet) override {
    events.push_back("app " + std::to_string(packet.bytes.size()));
    ++apps;
    if (send_on_app) {
      channel_.Send(Packet(8));
      events.emplace_back(channel_.Lost() ? "sent, lost" : "sent");
    }
    if (apps == stop_at_app) {
      loop_->Stop(8);
    }
  }
  void OnAppEnded() override { events.emplace_back("app ended"); }
  bool WantsAppWritable() override { return wants_writable; }
  void OnAppWritable() override {
    events.emplace_back("writable");
    // The worker has nothing more to send once it has sent what it kept.
    wants_writable = false;
    if (stop_on_writable) {
      loop_->Stop(9);
    }
  }
  int WaitMs() override { return wait_ms; }
  void OnTimeout() override {
    events.emplace_back("timeout");
    if (stop_on_timeout) {
      loop_->Stop(10);
    }
  }
  void OnChannelLost() override {
    events.emplace_back("lost");
    lost_fd = channel_.Fd();
    if (stop_on_lost) {
      loop_->Stop(3);
    }
  }
  UniqueFd TakeReconnect() override {
    events.emplace_back("take");
    return std::move(reconnect);
  }
  void OnReconnected() override {
    events.emplace_back("reconnected");
    loop_->Stop(4);
  }

  std::vector<std::string> events;
  bool send_on_app = false;
  bool stop_on_core = false;
  bool stop_on_lost = true;
  bool wants_writable = false;
  bool stop_on_writable = false;
  bool stop_on_timeout = false;
  int wait_ms = -1;
  std::size_t stop_at_app = 0;
  std::size_t apps = 0;
  int lost_fd = 0;
  UniqueFd reconnect;

 private:
  Loop *&loop_;
  CoreChannel &channel_;
};

struct Rig {
  Pair app = MakePair();
  Pair core = MakePair();
  CoreChannel channel;
  Loop *loop = nullptr;
  Recorder recorder{loop, channel};
  std::optional<Loop> storage;

  Rig() {
    auto epoll = solibre::display::MakeEpoll();
    Expect(epoll.has_value());
    channel.Use(std::move(core.mine));
    storage.emplace(*std::move(epoll), channel, recorder);
    loop = &*storage;
    Expect(loop->WatchApp(app.mine.Get()).has_value());
    Expect(loop->WatchCore().has_value());
  }

  // A listener for the worker's reconnects, which the loop watches.
  [[nodiscard]] Pair Listener() const {
    Pair listener = MakePair();
    Expect(loop->WatchListener(listener.mine.Get()).has_value());
    return listener;
  }

  // A connection comes in at the listener, and a packet from the core; the
  // loop runs until the core's packet is handled.
  void ConnectWhileTheCoreSpeaks(const Pair &listener) {
    Expect(solibre::display::Send(listener.peer.Get(), Packet(1)).has_value());
    Expect(solibre::display::Send(core.peer.Get(), Packet(2)).has_value());
    recorder.stop_on_core = true;
    Expect(loop->Run() == 7);
  }
};

// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,cppcoreguidelines-rvalue-reference-param-not-moved)

void TestThePacketsOfEachDescriptorReachTheHandlerOnePerWake() {
  Rig rig;
  rig.recorder.stop_on_core = true;
  Expect(solibre::display::Send(rig.app.peer.Get(), Packet(5)).has_value());
  Expect(solibre::display::Send(rig.core.peer.Get(), Packet(6)).has_value());
  Expect(rig.loop->Run() == 7);
  Expect(rig.recorder.events.size() == 2);
  Expect(rig.recorder.events.front() == "app 5");
  Expect(rig.recorder.events.back() == "core 6");
}

// Covers: toolkit-demo R34, R48: the app's connection is watched for writing
// only while the handler has something kept for it.
void TestTheAppIsNotWatchedForWritingWhileTheHandlerWantsNothingSent() {
  Rig rig;
  // A connection with room is always writable, so a watch that were on would
  // report at once.
  rig.recorder.stop_at_app = 1;
  Expect(solibre::display::Send(rig.app.peer.Get(), Packet(5)).has_value());
  Expect(rig.loop->Run() == 8);
  Expect(rig.recorder.events == (std::vector<std::string>{"app 5"}));
}

void TestTheAppIsWatchedForWritingWhileTheHandlerWantsSomethingSent() {
  Rig rig;
  rig.recorder.wants_writable = true;
  rig.recorder.stop_on_writable = true;
  Expect(rig.loop->Run() == 9);
  Expect(rig.recorder.events == (std::vector<std::string>{"writable"}));
}

// Covers: toolkit-demo R46, R48: a deadline that has passed is served after
// the packets of the same wake, so a socket that is always readable never
// starves the timers.
void TestADeadlinePassedIsServedEvenWhileAPacketIsWaiting() {
  Rig rig;
  rig.recorder.wait_ms = 0;
  rig.recorder.stop_on_timeout = true;
  Expect(solibre::display::Send(rig.app.peer.Get(), Packet(5)).has_value());
  Expect(solibre::display::Send(rig.app.peer.Get(), Packet(6)).has_value());
  Expect(rig.loop->Run() == 10);
  Expect(rig.recorder.events == (std::vector<std::string>{"app 5", "timeout"}));
}

void TestAnAppThatEndsIsReportedOnceAndNoLongerWatched() {
  Rig rig;
  rig.app.peer.Reset();
  Expect(solibre::display::Send(rig.core.peer.Get(), Packet(2)).has_value());
  rig.recorder.stop_on_core = true;
  Expect(rig.loop->Run() == 7);
  std::size_t ended = 0;
  for (const std::string &event : rig.recorder.events) {
    ended += event == "app ended" ? 1 : 0;
  }
  Expect(ended == 1);
}

void TestAChannelThatEndsDuringAHandlerIsLostAfterItReturnsWithNoPacketsAfter() {
  Rig rig;
  rig.recorder.send_on_app = true;
  rig.recorder.stop_on_lost = false;
  rig.recorder.stop_at_app = 2;
  // The app's packet is read first. The core has gone, leaving a packet that
  // the worker never reads, in the same round of events as the app's.
  Expect(solibre::display::Send(rig.app.peer.Get(), Packet(5)).has_value());
  Expect(solibre::display::Send(rig.core.peer.Get(), Packet(3)).has_value());
  rig.core.peer.Reset();
  Expect(solibre::display::Send(rig.app.peer.Get(), Packet(6)).has_value());
  Expect(rig.loop->Run() == 8);
  const std::vector<std::string> wanted{"app 5", "sent, lost", "lost", "app 6",
                                        "sent, lost"};
  Expect(rig.recorder.events == wanted);
  Expect(rig.recorder.lost_fd == -1);
  Expect(rig.channel.Lost());
  Expect(!rig.channel.Valid());
}

void TestAChannelThatEndsWhenReadIsLostOnceWithNoPacketsAfter() {
  Rig rig;
  rig.core.peer.Reset();
  Expect(rig.loop->Run() == 3);
  Expect(rig.recorder.events.size() == 1);
  Expect(rig.recorder.events.front() == "lost");
}

void TestAReconnectAfterTheLossGivesTheHandlerTheNewChannel() {
  Rig rig;
  const Pair listener = rig.Listener();
  Pair next = MakePair();
  rig.recorder.reconnect = std::move(next.mine);
  rig.recorder.stop_on_lost = false;
  const int next_peer = next.peer.Get();
  rig.core.peer.Reset();
  Expect(solibre::display::Send(listener.peer.Get(), Packet(1)).has_value());
  Expect(rig.loop->Run() == 4);
  const std::vector<std::string> wanted{"lost", "take", "reconnected"};
  Expect(rig.recorder.events == wanted);
  Expect(rig.channel.Valid());
  // The new channel carries the worker's sends.
  rig.channel.Send(Packet(9));
  auto received = solibre::display::Receive(next_peer, 4096);
  Expect(received.has_value() && received->has_value());
}

void TestAConnectionWhileTheChannelIsUpIsClosed() {
  Rig rig;
  const Pair listener = rig.Listener();
  Pair next = MakePair();
  rig.recorder.reconnect = std::move(next.mine);
  const int core_fd = rig.channel.Fd();
  rig.ConnectWhileTheCoreSpeaks(listener);
  Expect(rig.channel.Fd() == core_fd);
  // The refused connection is closed: its peer sees the end.
  auto received = solibre::display::Receive(next.peer.Get(), 4096);
  Expect(received.has_value() && !received->has_value());
}

void TestARefusedReconnectChangesNothing() {
  Rig rig;
  const Pair listener = rig.Listener();
  rig.ConnectWhileTheCoreSpeaks(listener);
  Expect(rig.recorder.events.front() == "take");
  Expect(rig.channel.Valid());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestASendToAFullChannelWaitsUntilThePeerReads();
  TestAWaitThatIsInterruptedIsMadeAgain();
  TestAWaitThatFailsLosesTheChannel();
  TestAPeerThatClosesDuringTheWaitLosesTheChannel();
  TestATrySendToAFullChannelIsRefusedAndNotWaitedFor();
  TestATrySendWithNoChannelOrAClosedPeerIsTaken();
  TestASendToAClosedPeerLosesTheChannelAtOnce();
  TestASendWithNoChannelIsDropped();
  TestTheNextChannelEndsTheLoss();
  TestThePacketsOfEachDescriptorReachTheHandlerOnePerWake();
  TestTheAppIsNotWatchedForWritingWhileTheHandlerWantsNothingSent();
  TestTheAppIsWatchedForWritingWhileTheHandlerWantsSomethingSent();
  TestADeadlinePassedIsServedEvenWhileAPacketIsWaiting();
  TestAnAppThatEndsIsReportedOnceAndNoLongerWatched();
  TestAChannelThatEndsDuringAHandlerIsLostAfterItReturnsWithNoPacketsAfter();
  TestAChannelThatEndsWhenReadIsLostOnceWithNoPacketsAfter();
  TestAReconnectAfterTheLossGivesTheHandlerTheNewChannel();
  TestAConnectionWhileTheChannelIsUpIsClosed();
  TestARefusedReconnectChangesNothing();
  return check_status();
}
