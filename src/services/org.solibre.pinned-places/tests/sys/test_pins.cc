// Covers: pinned-folders R26, R27, R28, R29, R30, R31, R32, R33, R34, R35
//
// The client library through its public header alone, against a scripted
// pinned-places service in a child process at `Options::socket_path`: an open
// that never fails or waits, the list and its listeners, a missing socket's
// one line and the reconnect that replays what was asked, an undecodable
// message, the synced wait and a client with no descriptor.
#include <signal.h>  // NOLINT(modernize-deprecated-headers): sigaction is POSIX.
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
// jscpd:ignore-start (the same includes and helpers as the integration test)
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/pinned_places_service.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "core/pin_list.h"
#include "core/pin_types.h"
#include "core/wire.h"
#include "kit/unique_fd.h"
// jscpd:ignore-end
#include "pinned_places.h"

// The numbers below are waits in milliseconds and the paths of a test list.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace pp = solibre::pinned_places;
namespace scripted = solibre::pinned_places::scripted;
using pp::List;
using pp::Pins;
using scripted::AcceptWithin;
using scripted::CapturedError;
using scripted::Greet;
using scripted::Readable;
using scripted::ScriptedService;
using solibre::testing::Expect;
using solibre::testing::ScratchTree;

using Clock = std::chrono::steady_clock;

constexpr const char *kLead = "test: ";
constexpr const char *kLine =
    "test: cannot reach the pinned-places service; keeping the pinned folders "
    "in memory\n";

std::string SocketIn(const ScratchTree &tree) {
  return tree.Root() + "/socket";
}

std::string Scratch() {
  // jscpd:ignore-start (the same includes and helpers as the integration test)
  return std::filesystem::temp_directory_path().string();
}

std::int64_t MillisSince(Clock::time_point start) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() -
                                                               start)
      .count();
}
// jscpd:ignore-end

Pins OpenAt(const std::string &socket) {
  return Pins::Open(kLead, pp::Options{.socket_path = socket});
}

// Whether `event` is a `pin` of `path`.
bool IsPin(const std::optional<pp::ClientEvent> &event, std::string_view path) {
  if (!event.has_value()) {
    return false;
  }
  const auto *request = std::get_if<pp::Request>(&*event);
  const auto *pin =
      request != nullptr ? std::get_if<pp::PinRequest>(request) : nullptr;
  return pin != nullptr && pin->path == path;
}

// Dispatches, waiting on the descriptor between, until `done` holds or
// `wait_ms` has passed.
bool DispatchUntil(Pins &pins, int wait_ms, const std::function<bool()> &done) {
  const auto deadline = Clock::now() + std::chrono::milliseconds(wait_ms);
  pins.Dispatch();
  while (!done()) {
    if (Clock::now() >= deadline) {
      return false;
    }
    static_cast<void>(Readable(pins.EventFd(), 20));
    pins.Dispatch();
  }
  return true;
}

// A script that accepts one client, welcomes it with `list`, and reads it to
// its close.
ScriptedService::Script Serves(const List &list) {
  return [list](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    return peer.has_value() && Greet(*peer, list) && peer->Closed(3000);
  };
}

// ── The open (R26, R30) ─────────────────────────────────────────────────────

void TestOpenNeverFailsAndReturnsAtOnce() {
  const ScratchTree tree(Scratch());
  const CapturedError captured;
  const Clock::time_point start = Clock::now();

  const Pins pins = OpenAt(SocketIn(tree));

  Expect(MillisSince(start) < 100);
  Expect(pins.Pinned().empty());
  Expect(!pins.Synced());
  Expect(pins.EventFd() >= 0);
}

// jscpd:ignore-start (the same opening as the other tests)
void TestTheEventDescriptorIsReadableWhileDispatchHasWork() {
  const ScratchTree tree(Scratch());
  const ScriptedService service(SocketIn(tree), Serves({"/a"}));
  Pins pins = OpenAt(SocketIn(tree));

  Expect(Readable(pins.EventFd(), 3000));
  // jscpd:ignore-end
  pins.Dispatch();

  Expect(pins.Pinned() == List{"/a"});
  Expect(pins.Synced());
}

// ── The list and its listeners (R27, R28, R29) ──────────────────────────────

void TestTheFirstListReachesTheListenersOnlyInsideDispatch() {
  const ScratchTree tree(Scratch());
  const ScriptedService service(SocketIn(tree), Serves({"/a", "/b"}));
  Pins pins = OpenAt(SocketIn(tree));
  std::vector<List> heard;
  pins.OnChange([&heard](const List &list) { heard.push_back(list); });

  Expect(Readable(pins.EventFd(), 3000));
  Expect(pins.Pinned().empty());
  Expect(heard.empty());
  pins.Dispatch();

  Expect(pins.Pinned() == List({"/a", "/b"}));
  Expect(heard == std::vector<List>{{"/a", "/b"}});
}

void TestARequestAppliesAtOnceAndCallsNoListener() {
  const ScratchTree tree(Scratch());
  const ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Greet(*peer, {}) ||
        !IsPin(peer->Next(3000), "/x")) {
      return false;
    }
    peer->Send(pp::EncodeAnswer({.refused = std::nullopt, .list = {"/x"}}));
    return peer->Closed(3000);
  });
  Pins pins = OpenAt(SocketIn(tree));
  int heard = 0;
  pins.OnChange([&heard](const List &) { ++heard; });
  Expect(DispatchUntil(pins, 3000, [&pins] { return pins.Synced(); }));

  const auto first = pins.Pin("/x");
  Expect(first.has_value() && *first);
  Expect(pins.Pinned() == List{"/x"});
  Expect(!pins.Synced());
  Expect(DispatchUntil(pins, 3000, [&pins] { return pins.Synced(); }));
  const auto again = pins.Pin("/x");
  Expect(again.has_value() && !*again);
  const auto bad = pins.Pin("not a path");
  Expect(!bad.has_value() && bad.error() == pp::Refusal::kInvalidPath);

  Expect(heard == 0);
  Expect(pins.Pinned() == List{"/x"});
}

void TestAnotherClientsChangesReachEachListenerInOrder() {
  const ScratchTree tree(Scratch());
  const ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Greet(*peer, {})) {
      return false;
    }
    peer->Send(pp::EncodeChanged({"/a"}));
    peer->Send(pp::EncodeChanged({"/a", "/b"}));
    return peer->Closed(3000);
  });
  Pins pins = OpenAt(SocketIn(tree));
  std::vector<std::string> trace;
  pins.OnChange([&trace](const List &list) {
    trace.push_back("first " + std::to_string(list.size()));
  });
  pins.OnChange([&trace](const List &list) {
    trace.push_back("second " + std::to_string(list.size()));
  });

  Expect(
      DispatchUntil(pins, 3000, [&pins] { return pins.Pinned().size() == 2; }));

  Expect(trace == std::vector<std::string>{"first 1", "second 1", "first 2",
                                           "second 2"});
}

// ── An unreachable service (R32, R33) ───────────────────────────────────────

void TestAMissingSocketWritesTheLineOnce() {
  const ScratchTree tree(Scratch());
  CapturedError captured;
  {
    Pins pins = OpenAt(SocketIn(tree));
    static_cast<void>(DispatchUntil(pins, 700, [] { return false; }));
    const auto kept = pins.Pin("/a");
    Expect(kept.has_value() && *kept);
    Expect(pins.Pinned() == List{"/a"});
  }

  Expect(captured.Text() == kLine);
}

void TestRequestsMadeWhileUnreachableAreReplayedAfterTheWelcome() {
  const ScratchTree tree(Scratch());
  const CapturedError captured;
  Pins pins = OpenAt(SocketIn(tree));
  const auto kept = pins.Pin("/a");
  Expect(kept.has_value() && *kept);
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Greet(*peer, {"/z"}) ||
        !IsPin(peer->Next(3000), "/a")) {
      return false;
    }
    peer->Send(
        pp::EncodeAnswer({.refused = std::nullopt, .list = {"/z", "/a"}}));
    return peer->Closed(3000);
  });

  Expect(DispatchUntil(pins, 3000, [&pins] { return pins.Synced(); }));

  Expect(pins.Pinned() == List({"/z", "/a"}));
  pins = OpenAt(SocketIn(tree));
  Expect(service.Finished());
}

// ── An undecodable message (R34) ────────────────────────────────────────────

// A service that sends `bad` after its first welcome, with `descriptor`
// attached when it is given: the client drops the connection, writes no line
// and reconnects.
void ExpectABadMessageDropsTheConnectionWithNoLine(
    const pp::Packet &bad, std::optional<int> descriptor = std::nullopt) {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), [&bad, descriptor](int listener) {
    auto first = AcceptWithin(listener, 3000);
    if (!first.has_value() || !Greet(*first, {"/a"})) {
      return false;
    }
    if (descriptor.has_value()) {
      first->SendWithDescriptor(bad, *descriptor);
    } else {
      first->Send(bad);
    }
    auto second = AcceptWithin(listener, 3000);
    return second.has_value() && Greet(*second, {"/b"}) && second->Closed(3000);
  });
  CapturedError captured;
  Pins pins = OpenAt(SocketIn(tree));

  Expect(DispatchUntil(pins, 3000,
                       [&pins] { return pins.Pinned() == List{"/b"}; }));

  Expect(captured.Text().empty());
  pins = OpenAt(SocketIn(tree));
  Expect(service.Finished());
}

void TestAnUndecodableMessageDropsTheConnectionWithNoLine() {
  ExpectABadMessageDropsTheConnectionWithNoLine(pp::Packet(3, std::byte{0xff}));
}

// Covers: pinned-folders R34: a message cut short by the limit is a message
// that doesn't decode, so the connection drops with no line.
void TestAMessageOverTheLimitDropsTheConnectionWithNoLine() {
  ExpectABadMessageDropsTheConnectionWithNoLine(
      pp::Packet(std::size_t{33} * 1024, std::byte{0}));
}

// Covers: pinned-folders R34: a message that carries a descriptor, though it
// would decode without one, is a message that doesn't, so the connection
// drops with no line.
void TestAMessageWithADescriptorDropsTheConnectionWithNoLine() {
  std::array<int, 2> ends{-1, -1};
  Expect(::pipe(ends.data()) == 0);
  const solibre::kit::UniqueFd read_end(ends.at(0));
  const solibre::kit::UniqueFd write_end(ends.at(1));
  ExpectABadMessageDropsTheConnectionWithNoLine(pp::EncodeChanged({"/a"}),
                                                read_end.Get());
}

// Covers: pinned-folders R32, Limits: a client holding more than 256 KiB the
// service hasn't taken drops the connection and reconnects.
void TestAServiceThatStopsReadingIsLeftAndReconnectedTo() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto first = AcceptWithin(listener, 3000);
    if (!first.has_value() || !Greet(*first, {})) {
      return false;
    }
    // It reads nothing more, so the client's requests pile up until it ends
    // the connection, and then the client connects again.
    auto second = AcceptWithin(listener, 5000);
    return second.has_value() && Greet(*second, {"/b"});
  });
  CapturedError captured;
  Pins pins = OpenAt(SocketIn(tree));
  Expect(DispatchUntil(pins, 3000, [&pins] { return pins.Synced(); }));

  const std::string path = "/" + std::string(1000, 'a');
  for (int round = 0; round < 1000; ++round) {
    Expect(pins.Pin(path).has_value());
    Expect(pins.Unpin(path).has_value());
    pins.Dispatch();
  }
  std::string said;
  Expect(DispatchUntil(pins, 5000, [&captured, &said] {
    said += captured.Text();
    return !said.empty();
  }));
  // The client that was dropped connects again, and is welcomed.
  Expect(DispatchUntil(pins, 3000,
                       [&pins] { return pins.Pinned() == List{"/b"}; }));

  Expect(said == kLine);
  pins = OpenAt(SocketIn(tree));
  Expect(service.Finished());
}

// ── The synced wait (R31) ───────────────────────────────────────────────────

// jscpd:ignore-start (the same opening as the other tests)
void TestTheWaitEndsOnTheListAndNotAtTheDeadline() {
  const ScratchTree tree(Scratch());
  const ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !peer->Next(3000).has_value()) {
      return false;
    }
    // jscpd:ignore-end
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    peer->Send(pp::EncodeWelcome(1, {"/a"}));
    return peer->Closed(3000);
  });
  Pins pins = OpenAt(SocketIn(tree));
  const Clock::time_point start = Clock::now();

  pins.AwaitSynced(start + std::chrono::seconds(3));

  Expect(pins.Synced());
  Expect(MillisSince(start) >= 150);
  Expect(MillisSince(start) < 1500);
}

void TestTheWaitEndsAtItsDeadlineWithNoService() {
  const ScratchTree tree(Scratch());
  const CapturedError captured;
  Pins pins = OpenAt(SocketIn(tree));
  const Clock::time_point start = Clock::now();

  pins.AwaitSynced(start + std::chrono::milliseconds(300));

  Expect(!pins.Synced());
  Expect(MillisSince(start) >= 300);
  Expect(MillisSince(start) < 1000);
}

// jscpd:ignore-start (the same opening as the other tests)
void TestAWaitBegunSyncedOrPastItsDeadlineDispatchesOnce() {
  const ScratchTree tree(Scratch());
  const ScriptedService service(SocketIn(tree), Serves({"/a"}));
  Pins pins = OpenAt(SocketIn(tree));
  Expect(Readable(pins.EventFd(), 3000));
  // jscpd:ignore-end
  const Clock::time_point past = Clock::now() - std::chrono::seconds(1);

  pins.AwaitSynced(past);

  Expect(pins.Synced());
  const Clock::time_point start = Clock::now();
  pins.AwaitSynced(Clock::now() + std::chrono::seconds(3));
  Expect(MillisSince(start) < 100);
}

extern "C" void DoNothing(int /*signal*/) {}

void TestASignalDoesNotEndTheWaitEarly() {
  const ScratchTree tree(Scratch());
  const CapturedError captured;
  Pins pins = OpenAt(SocketIn(tree));
  struct sigaction action {};
  action.sa_handler = DoNothing;
  struct sigaction before {};
  Expect(::sigaction(SIGALRM, &action, &before) == 0);
  const itimerval alarm{.it_interval = {.tv_sec = 0, .tv_usec = 50'000},
                        .it_value = {.tv_sec = 0, .tv_usec = 50'000}};
  const Clock::time_point start = Clock::now();
  Expect(::setitimer(ITIMER_REAL, &alarm, nullptr) == 0);

  pins.AwaitSynced(start + std::chrono::milliseconds(400));

  const itimerval stop{};
  Expect(::setitimer(ITIMER_REAL, &stop, nullptr) == 0);
  Expect(MillisSince(start) >= 400);
  Expect(::sigaction(SIGALRM, &before, nullptr) == 0);
}

// ── A client with no descriptor (R30) ───────────────────────────────────────

// The most descriptors the child may have open.
constexpr rlim_t kFewDescriptors = 64;

// In a child with every descriptor but `free` taken, opens a client against a
// service that says whether anybody connects: the client has no descriptor,
// says its line at once, works in memory, waits to its deadline and never
// connects. The status is 0 when every check held.
int OpenWithFreeDescriptors(int free) {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), [](int listener) {
    return !AcceptWithin(listener, 900).has_value();
  });
  CapturedError captured;
  const rlimit few{.rlim_cur = kFewDescriptors, .rlim_max = kFewDescriptors};
  CHECK(::setrlimit(RLIMIT_NOFILE, &few) == 0);
  std::vector<solibre::kit::UniqueFd> held;
  for (;;) {
    solibre::kit::UniqueFd fd(::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0));
    if (!fd.Valid()) {
      break;
    }
    held.push_back(std::move(fd));
  }
  for (int i = 0; i < free; ++i) {
    held.pop_back();
  }
  Pins pins = OpenAt(SocketIn(tree));
  const std::string line = captured.Text();
  held.clear();

  Expect(pins.EventFd() == -1);
  Expect(line == kLine);
  const auto kept = pins.Pin("/a");
  Expect(kept.has_value() && *kept);
  Expect(pins.Pinned() == List{"/a"});
  const Clock::time_point start = Clock::now();
  pins.AwaitSynced(start + std::chrono::milliseconds(300));
  Expect(MillisSince(start) >= 300);
  Expect(!pins.Synced());
  Expect(service.Finished());
  std::fflush(stdout);
  return check_status();
}

void TestAClientThatCantMakeItsDescriptorsLivesInMemory() {
  for (const int free : {0, 1}) {
    const pid_t child = ::fork();
    if (child == 0) {
      ::_exit(OpenWithFreeDescriptors(free));
    }
    int status = 0;
    ::waitpid(child, &status, 0);
    // The wait macros come from headers behind <sys/wait.h>.
    // NOLINTNEXTLINE(misc-include-cleaner,readability-simplify-boolean-expr)
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
  }
}

// ── Destruction (R35) ───────────────────────────────────────────────────────

void TestDestructionClosesWithoutWaiting() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    return peer.has_value() && Greet(*peer, {}) && peer->Closed(3000);
  });
  const Clock::time_point start = Clock::now();
  {
    Pins pins = OpenAt(SocketIn(tree));
    Expect(DispatchUntil(pins, 3000, [&pins] { return pins.Synced(); }));
    const auto kept = pins.Pin("/a");
    Expect(kept.has_value() && *kept);
  }

  Expect(MillisSince(start) < 1000);
  Expect(service.Finished());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestOpenNeverFailsAndReturnsAtOnce();
  TestTheEventDescriptorIsReadableWhileDispatchHasWork();
  TestTheFirstListReachesTheListenersOnlyInsideDispatch();
  TestARequestAppliesAtOnceAndCallsNoListener();
  TestAnotherClientsChangesReachEachListenerInOrder();
  TestAMissingSocketWritesTheLineOnce();
  TestRequestsMadeWhileUnreachableAreReplayedAfterTheWelcome();
  TestAnUndecodableMessageDropsTheConnectionWithNoLine();
  TestAMessageOverTheLimitDropsTheConnectionWithNoLine();
  TestAMessageWithADescriptorDropsTheConnectionWithNoLine();
  TestAServiceThatStopsReadingIsLeftAndReconnectedTo();
  TestTheWaitEndsOnTheListAndNotAtTheDeadline();
  TestTheWaitEndsAtItsDeadlineWithNoService();
  TestAWaitBegunSyncedOrPastItsDeadlineDispatchesOnce();
  TestASignalDoesNotEndTheWaitEarly();
  TestAClientThatCantMakeItsDescriptorsLivesInMemory();
  TestDestructionClosesWithoutWaiting();
  return check_status();
}
