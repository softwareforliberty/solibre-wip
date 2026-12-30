// Covers: seat-helper-split R3, R4, R9, R12, R13, R35
//
// The helpers' loop over real sockets in the test's scratch folder, with a
// scripted service. The peers' actions are made by the service's own calls, so
// the loop, which blocks, runs on the test's one thread: each call records
// what the loop did and, where a case needs it, does what the peer would.
#include "helper-common/sys/serve.h"

#include <sys/resource.h>
#include <sys/types.h>
#include <unistd.h>

// raise is POSIX, not in <csignal> on every libc.
#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "../../../../../../tests/support/cxx/socket_client.h"
#include "../../socket_client.h"
#include "../../socket_io.h"
#include "helper-common/sys/signals.h"
#include "helper-common/sys/socket.h"
#include "kit/unique_fd.h"
#include "shared/transport.h"

namespace {

using solibre::display::BindHelperSocket;
using solibre::display::ConnectWithLimit;
using solibre::display::Incoming;
using solibre::display::Listen;
using solibre::display::Outgoing;
using solibre::display::Reaction;
using solibre::display::Receive;
using solibre::display::Send;
// jscpd:ignore-start (the device helper's sandboxed test names the same
// helpers and the same shared test support)
using solibre::display::Serve;
using solibre::display::ServeEnd;
using solibre::display::Service;
using solibre::display::TakeStop;
using solibre::display::WatchStop;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::testing::MakePipe;
using solibre::testing::Pipe;
// jscpd:ignore-end
using solibre::testing::ScratchTree;

constexpr std::size_t kLargest = 512;

std::vector<std::byte> Bytes(const std::string &text) {
  std::vector<std::byte> bytes;
  for (const char letter : text) {
    bytes.push_back(static_cast<std::byte>(letter));
  }
  return bytes;
}

std::string Text(const std::vector<std::byte> &bytes) {
  std::string text;
  for (const std::byte letter : bytes) {
    text += static_cast<char>(letter);
  }
  return text;
}

// Stops the run, as a signal does, and reacts with nothing.
Reaction StopsTheRun() {
  Expect(::raise(SIGTERM) == 0);
  return Reaction{};
}

// Makes the pipe's read end readable.
void MakeReadable(const Pipe &pipe) {
  Expect(::write(pipe.write_end.Get(), "x", 1) == 1);
}

// The client sends the helper a packet that says `text`.
void ClientSends(const UniqueFd &client, const std::string &text) {
  Expect(Send(client.Get(), Outgoing{.bytes = Bytes(text), .fds = {}})
             .has_value());
}

// Reacts to a greeting by making the pipe readable, and with nothing else.
Reaction ReadableAfterHello(const Pipe &pipe) {
  MakeReadable(pipe);
  return Reaction{};
}

Reaction Sending(const std::string &text) {
  Reaction reaction;
  reaction.send.push_back(Outgoing{.bytes = Bytes(text), .fds = {}});
  return reaction;
}

// A service that records every call and runs the case's actions. A call that
// has no action gives an empty reaction.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A fake whose script and record each case reads and sets.
class ScriptedService final : public Service {
 public:
  std::vector<std::string> events;
  std::vector<std::string> received;
  std::function<Reaction()> on_hello;
  std::function<Reaction(const std::string &)> on_receive;
  std::function<Reaction(int)> on_watched;
  std::function<Reaction()> on_stopping;
  std::function<void()> on_ended;
  std::function<void()> on_delivered;
  std::vector<int> watched;
  // Whether `Delivered` is recorded, which follows every reaction that is not
  // an end; the cases about it say so.
  bool track_delivery = false;

  Reaction Hello() override {
    events.emplace_back("hello");
    return on_hello ? on_hello() : Reaction{};
  }
  Reaction Receive(Incoming &&incoming) override {
    events.emplace_back("receive");
    const Incoming taken = std::move(incoming);
    received.push_back(Text(taken.bytes));
    return on_receive ? on_receive(received.back()) : Reaction{};
  }
  void Delivered(bool sent) override {
    if (track_delivery) {
      events.emplace_back(sent ? "delivered" : "not delivered");
    }
    if (on_delivered) {
      on_delivered();
    }
  }
  std::vector<int> Watched() override { return watched; }
  Reaction OnWatched(int fd) override {
    events.emplace_back("watched");
    return on_watched ? on_watched(fd) : Reaction{};
  }
  Reaction Stopping() override {
    events.emplace_back("stopping");
    return on_stopping ? on_stopping() : Reaction{};
  }
  std::vector<std::string> Ended() override {
    events.emplace_back("ended");
    if (on_ended) {
      on_ended();
    }
    return {"ended line"};
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Has the service watch the pipe's read end.
void Watch(ScriptedService &service, const Pipe &pipe) {
  service.watched = {pipe.read_end.Get()};
}

// A helper's socket in the tree, listening, with the stop descriptor.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Harness {
  UniqueFd listener;
  UniqueFd stop;
  std::string path;
  std::vector<std::string> log;

  explicit Harness(const ScratchTree &tree) : path(tree.Root() + "/socket") {
    auto bound = BindHelperSocket(path);
    Expect(bound.has_value());
    auto watch = WatchStop();
    Expect(watch.has_value());
    if (bound && watch) {
      listener = std::move(*bound);
      stop = std::move(*watch);
      Expect(Listen(listener.Get()).has_value());
    }
  }

  std::expected<void, ServeEnd> Run(ScriptedService &service, uid_t uid) {
    return Serve(listener.Get(), stop.Get(), uid, service,
                 [this](const std::string &line) { log.push_back(line); });
  }
  std::expected<void, ServeEnd> Run(ScriptedService &service) {
    return Run(service, ::getuid());
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

bool Events(const ScriptedService &service,
            const std::vector<std::string> &wanted) {
  if (service.events != wanted) {
    for (const std::string &event : service.events) {
      std::puts(("  event: " + event).c_str());
    }
  }
  return service.events == wanted;
}

// Whether the peer sees its connection closed: end-of-file, or a reset when
// the helper closed it with a packet unread.
bool SeesEnd(const UniqueFd &client) {
  auto received = Receive(client.Get(), kLargest);
  if (!received) {
    return received.error() == ECONNRESET;
  }
  return !received->has_value();
}

// The text of the packet that waits for the peer, if one does.
std::optional<std::string> Packet(const UniqueFd &client) {
  const auto received = solibre::display::ReceivePacket(client.Get(), kLargest);
  if (!received) {
    return std::nullopt;
  }
  return Text(received->bytes);
}

void TestASecondConnectionIsRefusedWhileOneIsOpen(const ScratchTree &tree) {
  Harness harness(tree);
  const Pipe pipe = MakePipe();
  ScriptedService service;
  Watch(service, pipe);
  const UniqueFd first = ConnectWithLimit(harness.path);
  UniqueFd second;
  // When the first is accepted, the second connects and the loop is stopped.
  service.on_hello = [&] {
    second = ConnectWithLimit(harness.path);
    MakeReadable(pipe);
    return Reaction{};
  };
  service.on_watched = [](int) { return StopsTheRun(); };
  const auto end = harness.Run(service);
  Expect(end.has_value());
  Expect(Events(service, {"hello", "watched", "stopping", "ended"}));
  Expect(SeesEnd(second));
  Expect(SeesEnd(first));
}

void TestAConnectionFromAnotherUidIsRefusedUnread(const ScratchTree &tree) {
  Harness harness(tree);
  const Pipe pipe = MakePipe();
  ScriptedService service;
  Watch(service, pipe);
  const UniqueFd client = ConnectWithLimit(harness.path);
  ClientSends(client, "unread");
  MakeReadable(pipe);
  service.on_watched = [](int) { return StopsTheRun(); };
  const auto end = harness.Run(service, ::getuid() + 1);
  Expect(end.has_value());
  // No hello and no receive: the connection never was one.
  Expect(Events(service, {"watched", "ended"}));
  Expect(SeesEnd(client));
}

void TestDeliveredFollowsEachSendAndSaysWhetherItWorked(
    const ScratchTree &tree) {
  Harness harness(tree);
  ScriptedService service;
  service.track_delivery = true;
  const UniqueFd client = ConnectWithLimit(harness.path);
  service.on_hello = [] {
    Reaction reaction = Sending("one");
    reaction.send.push_back(Outgoing{.bytes = Bytes("two"), .fds = {}});
    static_cast<void>(StopsTheRun());
    return reaction;
  };
  service.on_stopping = [] { return Sending("bye"); };
  const auto end = harness.Run(service);
  Expect(end.has_value());
  Expect(Events(service,
                {"hello", "delivered", "stopping", "delivered", "ended"}));
  Expect(Packet(client) == "one");
  Expect(Packet(client) == "two");
  Expect(Packet(client) == "bye");
  Expect(SeesEnd(client));
}

void TestAPacketThatCannotBeSentEndsTheConnectionAndIsNotDelivered(
    const ScratchTree &tree) {
  Harness harness(tree);
  ScriptedService service;
  service.track_delivery = true;
  {
    // The peer has gone before the helper speaks.
    const UniqueFd client = ConnectWithLimit(harness.path);
  }
  service.on_hello = [] { return Sending("hello"); };
  int ended = 0;
  service.on_ended = [&ended] {
    if (++ended == 1) {
      Expect(::raise(SIGTERM) == 0);
    }
  };
  const auto end = harness.Run(service);
  Expect(end.has_value());
  Expect(Events(service, {"hello", "not delivered", "ended", "ended"}));
}

void TestSigtermSendsStoppingBeforeEndedAndShutsTheConnection(
    const ScratchTree &tree) {
  Harness harness(tree);
  ScriptedService service;
  const UniqueFd client = ConnectWithLimit(harness.path);
  service.on_hello = [] { return StopsTheRun(); };
  service.on_stopping = [] { return Sending("stopping"); };
  const auto end = harness.Run(service);
  Expect(end.has_value());
  Expect(Events(service, {"hello", "stopping", "ended"}));
  Expect(Packet(client) == "stopping");
  Expect(SeesEnd(client));
  Expect(harness.log == std::vector<std::string>{"ended line"});
}

void TestSigtermWithNoConnectionEndsWithoutStopping(const ScratchTree &tree) {
  Harness harness(tree);
  ScriptedService service;
  Expect(::raise(SIGTERM) == 0);
  const auto end = harness.Run(service);
  Expect(end.has_value());
  Expect(Events(service, {"ended"}));
}

void TestAFatalPollGivesFailedWithItsErrnoAndNoEnded(const ScratchTree &tree) {
  Harness harness(tree);
  ScriptedService service;
  rlimit saved{};
  Expect(::getrlimit(RLIMIT_NOFILE, &saved) == 0);
  // poll refuses more descriptors than the process may open.
  rlimit small = saved;
  small.rlim_cur = 2;
  Expect(::setrlimit(RLIMIT_NOFILE, &small) == 0);
  const auto end = harness.Run(service);
  Expect(::setrlimit(RLIMIT_NOFILE, &saved) == 0);
  Expect(!end.has_value());
  if (!end) {
    Expect(end.error().kind == ServeEnd::Kind::kFailed);
    Expect(end.error().error == EINVAL);
  }
  Expect(Events(service, {}));
  Expect(harness.log.empty());
  // The stop signal was never raised, so none is waiting.
  Expect(!TakeStop(harness.stop.Get()));
}

void TestAFatalReactionGivesFatalPrintsItsLinesAndEndsNothing(
    const ScratchTree &tree) {
  Harness harness(tree);
  ScriptedService service;
  const UniqueFd client = ConnectWithLimit(harness.path);
  ClientSends(client, "request");
  service.on_receive = [](const std::string &) {
    Reaction reaction = Sending("never sent");
    reaction.fatal = true;
    reaction.lines = {"first line", "second line"};
    return reaction;
  };
  const auto end = harness.Run(service);
  Expect(!end.has_value());
  if (!end) {
    Expect(end.error().kind == ServeEnd::Kind::kFatal);
  }
  Expect(Events(service, {"hello", "receive"}));
  Expect(
      (harness.log == std::vector<std::string>{"first line", "second line"}));
  // Nothing was sent after the fatal reaction: the client reads the end of the
  // connection, and not the packet it asked for.
  const auto after = solibre::display::Receive(client.Get(), 64);
  Expect(after.has_value() && !after->has_value());
}

void TestARejectedPacketEndsTheConnectionAndTheLoopAcceptsAgain(
    const ScratchTree &tree) {
  Harness harness(tree);
  ScriptedService service;
  const UniqueFd first = ConnectWithLimit(harness.path);
  Expect(Send(first.Get(), Outgoing{.bytes = Bytes("bad"), .fds = {}})
             .has_value());
  const UniqueFd second = ConnectWithLimit(harness.path);
  Expect(Send(second.Get(), Outgoing{.bytes = Bytes("good"), .fds = {}})
             .has_value());
  service.on_receive = [](const std::string &packet) {
    Reaction reaction;
    if (packet == "bad") {
      reaction.end = true;
    } else {
      Expect(::raise(SIGTERM) == 0);
    }
    return reaction;
  };
  const auto end = harness.Run(service);
  Expect(end.has_value());
  Expect(Events(service, {"hello", "receive", "ended", "hello", "receive",
                          "stopping", "ended"}));
  Expect(service.received == (std::vector<std::string>{"bad", "good"}));
  Expect(SeesEnd(first));
  Expect(SeesEnd(second));
}

// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// Two peers connected to the harness, in order.
struct TwoPeers {
  explicit TwoPeers(const Harness &harness)
      : first(ConnectWithLimit(harness.path)),
        second(ConnectWithLimit(harness.path)) {}

  UniqueFd first;
  UniqueFd second;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// Runs the service, and expects that the first peer's connection ended, the
// second was greeted and stopped by the run's end, and the second sees it.
void ExpectTheFirstEndedAndTheSecondServedUntilStopped(Harness &harness,
                                                       ScriptedService &service,
                                                       const UniqueFd &second) {
  const auto end = harness.Run(service);
  Expect(end.has_value());
  Expect(Events(service, {"hello", "ended", "hello", "stopping", "ended"}));
  Expect(SeesEnd(second));
}

void TestThePeersEndEndsTheConnectionAndTheLoopAcceptsAgain(
    const ScratchTree &tree) {
  Harness harness(tree);
  ScriptedService service;
  TwoPeers peers(harness);
  int greeted = 0;
  service.on_hello = [&] {
    // The first peer goes when it has been greeted; the second ends the run.
    if (++greeted == 1) {
      peers.first.Reset();
      return Reaction{};
    }
    return StopsTheRun();
  };
  ExpectTheFirstEndedAndTheSecondServedUntilStopped(harness, service,
                                                    peers.second);
}

// A peer that closes with the helper's packet unread gives the helper's read
// an error that is not a try again, which ends the connection like a close.
void TestAReadErrorEndsTheConnectionAndTheLoopAcceptsAgain(
    const ScratchTree &tree) {
  Harness harness(tree);
  ScriptedService service;
  TwoPeers peers(harness);
  int greeted = 0;
  service.on_hello = [&] {
    if (++greeted == 1) {
      return Sending("unread");
    }
    return StopsTheRun();
  };
  // The greeting has been sent: the first peer goes without reading it.
  int delivered = 0;
  service.on_delivered = [&] {
    if (++delivered == 1) {
      peers.first.Reset();
    }
  };
  ExpectTheFirstEndedAndTheSecondServedUntilStopped(harness, service,
                                                    peers.second);
}

void TestAWatchedDescriptorReachesTheServiceWithOrWithoutAConnection(
    const ScratchTree &tree) {
  Harness harness(tree);
  const Pipe pipe = MakePipe();
  ScriptedService service;
  Watch(service, pipe);
  MakeReadable(pipe);
  int fd_seen = -1;
  service.on_watched = [&](int fd) {
    fd_seen = fd;
    // Told while none is open, the run ends.
    static_cast<void>(StopsTheRun());
    Reaction reaction = Sending("nowhere");
    reaction.lines = {"watched line"};
    return reaction;
  };
  const auto end = harness.Run(service);
  Expect(end.has_value());
  Expect(fd_seen == pipe.read_end.Get());
  Expect(Events(service, {"watched", "ended"}));
  // The line is printed; the packet had no connection to go to.
  Expect(
      (harness.log == std::vector<std::string>{"watched line", "ended line"}));
}

// A connection that always has a packet ready does not starve the service's
// own descriptors: each round serves a packet and then them.
void TestAWatchedDescriptorIsServedInTheRoundOfAPacket(
    const ScratchTree &tree) {
  Harness harness(tree);
  const Pipe pipe = MakePipe();
  ScriptedService service;
  Watch(service, pipe);
  const UniqueFd client = ConnectWithLimit(harness.path);
  ClientSends(client, "a");
  ClientSends(client, "b");
  // The pipe becomes readable once the connection is open, and stays so.
  service.on_hello = [&] { return ReadableAfterHello(pipe); };
  service.on_receive = [](const std::string &packet) {
    if (packet == "b") {
      Expect(::raise(SIGTERM) == 0);
    }
    return Reaction{};
  };
  Expect(harness.Run(service).has_value());
  Expect(Events(service, {"hello", "receive", "watched", "receive", "watched",
                          "stopping", "ended"}));
}

void TestAWatchedReactionWithAConnectionIsSentThere(const ScratchTree &tree) {
  Harness harness(tree);
  const Pipe pipe = MakePipe();
  ScriptedService service;
  Watch(service, pipe);
  const UniqueFd client = ConnectWithLimit(harness.path);
  service.on_hello = [&] { return ReadableAfterHello(pipe); };
  service.on_watched = [](int) {
    static_cast<void>(StopsTheRun());
    return Sending("from watched");
  };
  const auto end = harness.Run(service);
  Expect(end.has_value());
  Expect(Events(service, {"hello", "watched", "stopping", "ended"}));
  Expect(Packet(client) == "from watched");
}

}  // namespace

int main(int argc, char **argv) {
  solibre::testing::RunTreeCases(
      argc, argv,
      {TestASecondConnectionIsRefusedWhileOneIsOpen,
       TestAConnectionFromAnotherUidIsRefusedUnread,
       TestDeliveredFollowsEachSendAndSaysWhetherItWorked,
       TestAPacketThatCannotBeSentEndsTheConnectionAndIsNotDelivered,
       TestSigtermSendsStoppingBeforeEndedAndShutsTheConnection,
       TestSigtermWithNoConnectionEndsWithoutStopping,
       TestAFatalPollGivesFailedWithItsErrnoAndNoEnded,
       TestAFatalReactionGivesFatalPrintsItsLinesAndEndsNothing,
       TestARejectedPacketEndsTheConnectionAndTheLoopAcceptsAgain,
       TestThePeersEndEndsTheConnectionAndTheLoopAcceptsAgain,
       TestAReadErrorEndsTheConnectionAndTheLoopAcceptsAgain,
       TestAWatchedDescriptorReachesTheServiceWithOrWithoutAConnection,
       TestAWatchedDescriptorIsServedInTheRoundOfAPacket,
       TestAWatchedReactionWithAConnectionIsSentThere});
  return check_status();
}
