// Covers: config-service R4, R5, R12, R13, R14, R16, R18
//
// The library's engine against a scripted service in a child process: Open's
// outcomes, the descriptor that signals work, change events and their
// listeners, sends that wait for the socket, a connection dropped for what the
// library can't take, and R18's line.
#include <fcntl.h>
#include <poll.h>  // NOLINT(misc-include-cleaner): musl and glibc both have it.
#include <signal.h>  // NOLINT(modernize-deprecated-headers): kill is POSIX.
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <ratio>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/child_process.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "config.h"
#include "core/protocol.h"
#include "core/types.h"
#include "core/values.h"
#include "kit/clock.h"
#include "kit/seqpacket.h"
#include "kit/unique_fd.h"
#include "sys/engine.h"
#include "sys/internal.h"

// The numbers below are the spec's: waits in milliseconds and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::ChangedKeys;
using solibre::config::ClientMessage;
using solibre::config::Close;
using solibre::config::Config;
using solibre::config::Error;
using solibre::config::Hello;
using solibre::config::KeyValue;
using solibre::config::MaxLength;
using solibre::config::Options;
using solibre::config::Range;
using solibre::config::Refusal;
using solibre::config::Schema;
using solibre::config::ServiceMessage;
using solibre::config::Value;
using solibre::config::Values;
using solibre::config::WireRefusal;
using solibre::config::Write;
using solibre::config::detail::Internal;
using solibre::testing::Expect;
using solibre::testing::RunInChild;
using solibre::testing::ScratchTree;
namespace kit = solibre::kit;

// A check that costs a test no complexity, for the long ones.
void Holds(bool holds) { CHECK(holds); }

struct Settings {
  std::int64_t a = 1;
  std::int64_t b = 2;
  std::int64_t c = 3;
};

using SettingsConfig = Config<Settings>;

Schema<Settings> SettingsSchema() {
  auto schema = Schema<Settings>::Builder(1)
                    .Key("a", &Settings::a, Range<int>{.min = 0, .max = 100})
                    .Key("b", &Settings::b, Range<int>{.min = 0, .max = 100})
                    .Key("c", &Settings::c, Range<int>{.min = 0, .max = 100})
                    .Build();
  CHECK(schema.has_value());
  return *schema;
}

constexpr Options kOptions{.app = "org.solibre.x", .name = "settings"};

// ── The scripted service, in a child process ─────────────────────────────────

// poll.h is the header musl and glibc both have; the check wants glibc's
// <sys/poll.h>.
// NOLINTBEGIN(misc-include-cleaner)
bool Readable(int fd, int wait_ms) {
  pollfd wait{.fd = fd, .events = POLLIN, .revents = 0};
  return ::poll(&wait, 1, wait_ms) > 0;
}
// NOLINTEND(misc-include-cleaner)

// One accepted connection, from the script's side.
class Peer {
 public:
  explicit Peer(kit::UniqueFd fd) : fd_(std::move(fd)) {}

  // The next message, or none when the client closed or sent nothing in time.
  std::optional<ClientMessage> Next(int wait_ms) {
    if (!Readable(fd_.Get(), wait_ms)) {
      return std::nullopt;
    }
    auto incoming = kit::Receive(fd_.Get(), solibre::config::kMaxMessageBytes);
    if (!incoming.has_value() || incoming->closed) {
      return std::nullopt;
    }
    auto message = solibre::config::DecodeClient(incoming->bytes);
    return message.has_value() ? std::optional<ClientMessage>(*message)
                               : std::nullopt;
  }

  void Send(const ServiceMessage &message) {
    const auto sent =
        kit::Send(fd_.Get(), solibre::config::Encode(message), std::nullopt);
    Expect(sent.has_value(), "the service sends a message");
  }

  // Bytes that need not be a message of the protocol.
  void SendRaw(std::vector<std::byte> bytes) {
    const auto sent = kit::Send(fd_.Get(), bytes, std::nullopt);
    Expect(sent.has_value(), "the service sends bytes");
  }

  // Whether the client closes, whatever it sends before.
  bool Closed(int wait_ms) {
    while (Readable(fd_.Get(), wait_ms)) {
      const auto incoming =
          kit::Receive(fd_.Get(), solibre::config::kMaxMessageBytes);
      if (!incoming.has_value() || incoming->closed) {
        return true;
      }
    }
    return false;
  }

 private:
  kit::UniqueFd fd_;
};

std::optional<Peer> AcceptWithin(int listener, int wait_ms) {
  if (!Readable(listener, wait_ms)) {
    return std::nullopt;
  }
  auto accepted = kit::Accept(listener);
  if (!accepted.has_value()) {
    return std::nullopt;
  }
  return Peer(std::move(accepted->fd));
}

// Answers hello and open, with `values` for the opened or, with none given,
// the defaults of the schema the open carried.
bool Handshake(Peer &peer, const std::optional<Values> &values = std::nullopt) {
  const auto hello = peer.Next(3000);
  if (!hello.has_value() || !std::holds_alternative<Hello>(*hello)) {
    return false;
  }
  peer.Send(ServiceMessage(solibre::config::Welcome{1}));
  const auto open = peer.Next(3000);
  if (!open.has_value() ||
      !std::holds_alternative<solibre::config::Open>(*open)) {
    return false;
  }
  Values served = values.value_or(
      solibre::config::Defaults(std::get<solibre::config::Open>(*open).schema));
  peer.Send(ServiceMessage(
      solibre::config::Opened{.handle = 1, .values = std::move(served)}));
  return true;
}

void SendChanged(Peer &peer, std::vector<KeyValue> keys) {
  peer.Send(ServiceMessage(
      solibre::config::Changed{.handle = 1, .changed = std::move(keys)}));
}

// The next message, if it is a write.
std::optional<Write> NextWrite(Peer &peer, int wait_ms) {
  const auto message = peer.Next(wait_ms);
  if (message.has_value() && std::holds_alternative<Write>(*message)) {
    return std::get<Write>(*message);
  }
  return std::nullopt;
}

// A service that runs `script` on its listener in a child process, whose exit
// status says whether it found what it expected.
class ScriptedService {
 public:
  using Script = std::function<bool(int listener)>;

  ScriptedService(const std::string &path, const Script &script)
      : listener_(Listening(path)), child_(::fork()) {
    if (child_ == 0) {
      const bool found = script(listener_.Get());
      ::_exit(found && check_status() == 0 ? 0 : 1);
    }
    Expect(child_ > 0, "the service forks");
    // The child holds the listener from here.
    listener_.Reset();
  }

  ~ScriptedService() {
    if (child_ > 0) {
      ::kill(child_, SIGKILL);
      ::waitpid(child_, nullptr, 0);
    }
  }
  ScriptedService(const ScriptedService &) = delete;
  ScriptedService &operator=(const ScriptedService &) = delete;
  ScriptedService(ScriptedService &&) = delete;
  ScriptedService &operator=(ScriptedService &&) = delete;

  // Whether the script has ended, without waiting for it.
  bool Ended() {
    if (child_ > 0 && ::waitpid(child_, &status_, WNOHANG) == child_) {
      child_ = -1;
    }
    return child_ < 0;
  }

  // Waits for the script to end, and says whether it found what it expected.
  bool Finished() {
    if (child_ > 0) {
      Expect(::waitpid(child_, &status_, 0) == child_, "the service ends");
      child_ = -1;
    }
    // The wait macros come from headers behind <sys/wait.h>.
    // NOLINTBEGIN(misc-include-cleaner)
    return WIFEXITED(status_) && WEXITSTATUS(status_) == 0;
    // NOLINTEND(misc-include-cleaner)
  }

 private:
  static kit::UniqueFd Listening(const std::string &path) {
    auto bound = kit::Bind(path, 0666, std::nullopt);
    Expect(bound.has_value() && kit::Listen(bound->Get()).has_value(),
           "the service listens");
    return bound.has_value() ? std::move(*bound) : kit::UniqueFd();
  }

  kit::UniqueFd listener_;
  pid_t child_;
  int status_ = 0;
};

// A script that accepts one client, takes its handshake and hands it to `body`.
template <typename Body>
ScriptedService::Script WithPeer(Body body) {
  return [body](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Handshake(*peer)) {
      return false;
    }
    return body(*peer);
  };
}

// A script whose first client gets `provoke` and is expected to be ended, and
// whose second is served a of 4 and read to its close.
template <typename Provoke>
ScriptedService::Script ReconnectsAfter(Provoke provoke) {
  return [provoke](int listener) {
    auto first = AcceptWithin(listener, 3000);
    if (!first.has_value() || !Handshake(*first)) {
      return false;
    }
    provoke(*first);
    if (!first->Closed(3000)) {
      return false;
    }
    auto second = AcceptWithin(listener, 3000);
    return second.has_value() &&
           Handshake(*second,
                     Values{Value::Int(4), Value::Int(2), Value::Int(3)}) &&
           second->Closed(3000);
  };
}

// A script whose one client is sent a of 10 and then a of 11, and read to its
// close.
ScriptedService::Script SendsTwoChangesOfA() {
  return WithPeer([](Peer &peer) {
    SendChanged(peer, {KeyValue{.path = "a", .value = Value::Int(10)}});
    SendChanged(peer, {KeyValue{.path = "a", .value = Value::Int(11)}});
    return peer.Closed(3000);
  });
}

// ── The parent's side ───────────────────────────────────────────────────────

// The folder the tests make their sockets in.
std::string Scratch() {
  return std::filesystem::temp_directory_path().string();
}

std::string SocketIn(const ScratchTree &tree) {
  return tree.Root() + "/socket";
}

std::expected<SettingsConfig, Error> OpenAt(const std::string &path,
                                            Options options = kOptions) {
  options.socket_path = path;
  return SettingsConfig::Open(options, SettingsSchema());
}

// Whether a Config opened, which every test needs to go on.
template <typename Opening>
bool Opened(const Opening &config) {
  Expect(config.has_value(), "Open succeeds");
  return config.has_value();
}

// Dispatches while `done` is false, for at most `wait_ms`, waking when the
// Config's descriptor is readable.
template <class T>
bool DispatchUntil(Config<T> &config, int wait_ms,
                   const std::function<bool()> &done) {
  const double deadline = kit::NowMs() + wait_ms;
  while (kit::NowMs() < deadline) {
    config.Dispatch();
    if (done()) {
      return true;
    }
    Readable(config.EventFd(), 20);
  }
  config.Dispatch();
  return done();
}

double Millis(double from) { return kit::NowMs() - from; }

// ── Open ────────────────────────────────────────────────────────────────────

void TestOpenWithNoSocketReturnsAtOnceWithTheDefaults() {
  const ScratchTree tree(Scratch());
  const double start = kit::NowMs();
  auto config = OpenAt(SocketIn(tree));
  Expect(config.has_value(), "Open succeeds with no service");
  Expect(Millis(start) < 500, "Open returns at once");
  if (!config.has_value()) {
    return;
  }
  CHECK(config->Get().a == 1);
  CHECK(config->EventFd() >= 0);
  CHECK(!config->Synced());
  CHECK(config->Edit([](Settings &s) { s.a = 9; }).empty());
  CHECK(config->Get().a == 9);
}

void ExpectRefused(const std::expected<SettingsConfig, Error> &opened,
                   Refusal refusal) {
  Expect(!opened.has_value(), "Open fails");
  if (!opened.has_value()) {
    Expect(opened.error().refusal == refusal, "with the refusal asked for");
  }
}

void TestAnAppIdOrNameThatBreaksItsRuleIsRefusedWithNoContact() {
  const ScratchTree tree(Scratch());
  auto bound = kit::Bind(SocketIn(tree), 0666, std::nullopt);
  CHECK(bound.has_value() && kit::Listen(bound->Get()).has_value());
  const auto bad_app =
      OpenAt(SocketIn(tree), Options{.app = "Bad", .name = "s"});
  const auto bad_name =
      OpenAt(SocketIn(tree), Options{.app = "org.solibre.x", .name = "A b"});
  ExpectRefused(bad_app, Refusal::kInvalidName);
  ExpectRefused(bad_name, Refusal::kInvalidName);
  CHECK(!Readable(bound->Get(), 100));
}

void TestOpenReturnsWhenTheServicesValuesArrive() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    return peer.has_value() &&
           Handshake(*peer,
                     Values{Value::Int(5), Value::Int(6), Value::Int(7)}) &&
           peer->Closed(3000);
  });
  {
    auto config = OpenAt(SocketIn(tree));
    Expect(config.has_value(), "Open succeeds");
    if (config.has_value()) {
      CHECK(config->Get().a == 5);
      CHECK(config->Get().b == 6);
      CHECK(config->Get().c == 7);
      CHECK(config->Synced());
    }
  }
  CHECK(service.Finished());
}

void TestOpenReturnsAfterASecondWithNoAnswerAndTheValuesComeLater() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !peer->Next(3000).has_value()) {
      return false;
    }
    peer->Send(ServiceMessage(solibre::config::Welcome{1}));
    const auto open = peer->Next(3000);
    if (!open.has_value()) {
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1300));
    peer->Send(ServiceMessage(solibre::config::Opened{
        .handle = 1,
        .values = Values{Value::Int(5), Value::Int(2), Value::Int(3)}}));
    return peer->Closed(3000);
  });
  const double start = kit::NowMs();
  auto config = OpenAt(SocketIn(tree));
  const double waited = Millis(start);
  Expect(config.has_value(), "Open succeeds");
  Expect(waited > 900, "Open waits a second for the answer");
  if (!config.has_value()) {
    return;
  }
  // The answer is still to come, so Open returned for want of it, not
  // because the scheduler was slow: no upper bound on the time.
  CHECK(!config->Synced());
  CHECK(config->Get().a == 1);
  int heard = 0;
  config->OnChange([&heard](const Settings &values, const ChangedKeys &keys) {
    heard += values.a == 5 && keys.Contains("a") && keys.Size() == 1 ? 1 : 0;
  });
  CHECK(DispatchUntil(*config, 3000, [&] { return config->Get().a == 5; }));
  CHECK(heard == 1);
  config = std::unexpected(Error{});
  CHECK(service.Finished());
}

// ── The event descriptor ────────────────────────────────────────────────────

void TestEventFdIsReadableWhileDispatchHasWork() {
  const ScratchTree tree(Scratch());
  ScriptedService service(
      SocketIn(tree), WithPeer([](Peer &peer) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        SendChanged(peer, {KeyValue{.path = "a", .value = Value::Int(11)}});
        return peer.Closed(3000);
      }));
  auto config = OpenAt(SocketIn(tree));
  if (!Opened(config)) {
    return;
  }
  const int event_fd = config->EventFd();
  Holds(!Readable(event_fd, 0));
  int calls = 0;
  config->OnChange(
      [&calls](const Settings &, const ChangedKeys &) { ++calls; });
  Holds(Readable(event_fd, 3000));
  Holds(calls == 0);
  config->Dispatch();
  Holds(calls == 1);
  Holds(config->Get().a == 11);
  Holds(!Readable(event_fd, 0));
  Holds(config->EventFd() == event_fd);
  config = std::unexpected(Error{});
  Holds(service.Finished());
}

// ── Block (config R1) ───────────────────────────────────────────────────────

using Clock = std::chrono::steady_clock;

double MillisSince(Clock::time_point start) {
  return std::chrono::duration<double, std::milli>(Clock::now() - start)
      .count();
}

// Set by the handler, so the test can tell the signal really arrived.
// A signal handler can only reach a global.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
volatile std::sig_atomic_t g_alarm_arrived = 0;

void NoteAlarm(int /*signal*/) { g_alarm_arrived = 1; }

// An Engine open on the service at `tree`'s socket.
std::unique_ptr<solibre::config::Engine> OpenEngine(const ScratchTree &tree) {
  auto engine = solibre::config::Engine::Open(Internal::Tree(SettingsSchema()),
                                              kOptions, SocketIn(tree));
  Expect(engine.has_value(), "Open succeeds");
  return engine.has_value() ? std::move(*engine) : nullptr;
}

ScriptedService::Script ChangesAfter(int delay_ms) {
  return WithPeer([delay_ms](Peer &peer) {
    std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
    SendChanged(peer, {KeyValue{.path = "a", .value = Value::Int(11)}});
    return peer.Closed(3000);
  });
}

// Block waits for the descriptor to be readable, and says so (R1).
void TestBlockEndsWhenTheDescriptorIsReadableBeforeTheDeadline() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), ChangesAfter(300));
  auto engine = OpenEngine(tree);
  if (engine == nullptr) {
    return;
  }
  const Clock::time_point start = Clock::now();
  Holds(engine->Block(start + std::chrono::seconds(3)));
  Holds(MillisSince(start) >= 200);
  Holds(MillisSince(start) < 2000);
  engine.reset();
  Holds(service.Finished());
}

// A signal doesn't end Block: the time left is worked out again (R1).
void TestASignalDoesNotEndBlockBeforeTheDescriptorIsReadable() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), ChangesAfter(600));
  auto engine = OpenEngine(tree);
  if (engine == nullptr) {
    return;
  }
  struct sigaction action {};
  action.sa_handler = NoteAlarm;
  struct sigaction before {};
  g_alarm_arrived = 0;
  Holds(::sigaction(SIGALRM, &action, &before) == 0);
  const itimerval alarm{.it_interval = {},
                        .it_value = {.tv_sec = 0, .tv_usec = 100'000}};
  const Clock::time_point start = Clock::now();
  Holds(::setitimer(ITIMER_REAL, &alarm, nullptr) == 0);
  Holds(engine->Block(start + std::chrono::seconds(3)));
  Holds(MillisSince(start) >= 400);
  Holds(g_alarm_arrived == 1);
  // Cancelled first, so a Block that ended early can't leave an alarm for
  // the default handler to kill the binary with.
  const itimerval cancel{};
  Holds(::setitimer(ITIMER_REAL, &cancel, nullptr) == 0);
  Holds(::sigaction(SIGALRM, &before, nullptr) == 0);
  engine.reset();
  Holds(service.Finished());
}

// Runs `body` on an Engine open on a service that only waits to be closed.
template <typename Body>
void WithIdleEngine(Body body) {
  const ScratchTree tree(Scratch());
  ScriptedService service(
      SocketIn(tree), WithPeer([](Peer &peer) { return peer.Closed(3000); }));
  auto engine = OpenEngine(tree);
  if (engine == nullptr) {
    return;
  }
  body(*engine);
  engine.reset();
  Holds(service.Finished());
}

// A poll that ends at its timeout is no signal, whatever errno held before.
void TestBlockEndsAtTheDeadlineWhateverErrnoHeldBefore() {
  WithIdleEngine([](solibre::config::Engine &engine) {
    const Clock::time_point start = Clock::now();
    errno = EINTR;
    Holds(engine.Block(start + std::chrono::milliseconds(150)));
    Holds(MillisSince(start) >= 100);
  });
}

// Block says so when the deadline has already passed (R1).
void TestBlockReturnsFalseWhenTheDeadlineHasPassed() {
  WithIdleEngine([](solibre::config::Engine &engine) {
    Holds(!engine.Block(Clock::now() - std::chrono::milliseconds(1)));
  });
}

// ── Sends ───────────────────────────────────────────────────────────────────

void TestEditsAreSentAndDestroyingAConfigSendsTheMergedOnesAndCloses() {
  const ScratchTree tree(Scratch());
  ScriptedService service(
      SocketIn(tree), WithPeer([](Peer &peer) {
        const auto first = NextWrite(peer, 3000);
        const auto last = NextWrite(peer, 3000);
        const auto closed = peer.Next(3000);
        return first.has_value() && last.has_value() &&
               first->keys == std::vector<KeyValue>{{.path = "a",
                                                     .value = Value::Int(9)}} &&
               last->keys == std::vector<KeyValue>{{.path = "b",
                                                    .value = Value::Int(8)}} &&
               closed.has_value() && std::holds_alternative<Close>(*closed);
      }));
  {
    auto config = OpenAt(SocketIn(tree));
    if (!Opened(config)) {
      return;
    }
    CHECK(config->Edit([](Settings &s) { s.a = 9; }).empty());
    // Within 50 ms of the write: merged, and sent by the destructor (R12).
    CHECK(config->Edit([](Settings &s) { s.b = 8; }).empty());
  }
  CHECK(service.Finished());
}

// A service message the Config never read must not make the close a reset,
// which would throw away the writes the service had not yet read (R12).
void TestADestroyedConfigWithAnUnreadServiceMessageStillDeliversItsWrites() {
  const ScratchTree tree(Scratch());
  ScriptedService service(
      SocketIn(tree), WithPeer([](Peer &peer) {
        SendChanged(peer, {{.path = "a", .value = Value::Int(5)}});
        const auto first = NextWrite(peer, 3000);
        const auto last = NextWrite(peer, 3000);
        const auto closed = peer.Next(3000);
        return first.has_value() && last.has_value() && closed.has_value() &&
               std::holds_alternative<Close>(*closed);
      }));
  {
    auto config = OpenAt(SocketIn(tree));
    if (!Opened(config)) {
      return;
    }
    // The service's message is in the Config's queue, unread.
    CHECK(Readable(config->EventFd(), 3000));
    CHECK(config->Edit([](Settings &s) { s.a = 9; }).empty());
    CHECK(config->Edit([](Settings &s) { s.b = 8; }).empty());
  }
  CHECK(service.Finished());
}

// What a client does to be dropped is `provoke`d on its connection, and the
// Config reconnects to be served a of 4.
template <typename Provoke>
void ExpectAReconnectAfter(Provoke provoke) {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), ReconnectsAfter(provoke));
  auto config = OpenAt(SocketIn(tree));
  if (!Opened(config)) {
    return;
  }
  CHECK(DispatchUntil(*config, 4000, [&] { return config->Get().a == 4; }));
  config = std::unexpected(Error{});
  CHECK(service.Finished());
}

// ── Change events and their listeners ───────────────────────────────────────

void TestTwoChangesInOneDispatchEachShowTheEditsMadeBeforeIt() {
  const ScratchTree tree(Scratch());
  ScriptedService service(
      SocketIn(tree), WithPeer([](Peer &peer) {
        SendChanged(peer, {KeyValue{.path = "a", .value = Value::Int(10)}});
        SendChanged(peer, {KeyValue{.path = "c", .value = Value::Int(30)}});
        const auto write = NextWrite(peer, 3000);
        return write.has_value() &&
               write->keys == std::vector<KeyValue>{{.path = "b",
                                                     .value = Value::Int(7)}} &&
               peer.Closed(3000);
      }));
  auto config = OpenAt(SocketIn(tree));
  if (!Opened(config)) {
    return;
  }
  std::vector<std::int64_t> seen_b;
  std::vector<bool> saw_a;
  config->OnChange([&](const Settings &values, const ChangedKeys &keys) {
    seen_b.push_back(values.b);
    saw_a.push_back(keys.Contains("a"));
    if (keys.Contains("a")) {
      config->Edit([](Settings &s) { s.b = 7; });
    }
  });
  CHECK(DispatchUntil(*config, 3000, [&] { return seen_b.size() == 2; }));
  CHECK((seen_b == std::vector<std::int64_t>{2, 7}));
  CHECK((saw_a == std::vector<bool>{true, false}));
  CHECK(config->Get().a == 10);
  CHECK(config->Get().c == 30);
  config = std::unexpected(Error{});
  CHECK(service.Finished());
}

void TestAListenerThatAddsAListenerChangesNothingForTheEventRunning() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), SendsTwoChangesOfA());
  auto config = OpenAt(SocketIn(tree));
  if (!Opened(config)) {
    return;
  }
  int first = 0;
  int added = 0;
  // One reference is all this captures: the callable the vector would move.
  SettingsConfig &self = *config;
  self.OnChange([&self, &first, &added](const Settings &, const ChangedKeys &) {
    ++first;
    self.OnChange([&added](const Settings &, const ChangedKeys &) { ++added; });
  });
  CHECK(DispatchUntil(*config, 3000, [&] { return first == 2; }));
  // Added during the first event, so it runs for the second alone.
  CHECK(added == 1);
  config = std::unexpected(Error{});
  CHECK(service.Finished());
}

void TestAValueThatFailsTheLibrarysChecksIsServedAsTheDefaultWithNoDrop() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Handshake(*peer)) {
      return false;
    }
    // 1000 is past a's range of 0 to 100.
    SendChanged(*peer, {KeyValue{.path = "a", .value = Value::Int(1000)}});
    SendChanged(*peer, {KeyValue{.path = "b", .value = Value::Int(9)}});
    // The connection stays: no second one comes, and the client ends it.
    return !AcceptWithin(listener, 400).has_value() && peer->Closed(3000);
  });
  auto config = OpenAt(SocketIn(tree));
  if (!Opened(config)) {
    return;
  }
  CHECK(DispatchUntil(*config, 3000, [&] { return config->Get().b == 9; }));
  CHECK(config->Get().a == 1);
  std::this_thread::sleep_for(std::chrono::milliseconds(500));
  config->Dispatch();
  config = std::unexpected(Error{});
  CHECK(service.Finished());
}

void TestAMessageThatDoesNotFitTheSchemaDropsTheConnectionAndReconnects() {
  ExpectAReconnectAfter([](Peer &first) {
    SendChanged(first, {KeyValue{.path = "nope", .value = Value::Int(1)}});
  });
}

void TestListenersRunInTheOrderTheyWereAdded() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), SendsTwoChangesOfA());
  auto config = OpenAt(SocketIn(tree));
  if (!Opened(config)) {
    return;
  }
  std::vector<int> order;
  config->OnChange(
      [&order](const Settings &, const ChangedKeys &) { order.push_back(1); });
  config->OnChange(
      [&order](const Settings &, const ChangedKeys &) { order.push_back(2); });
  CHECK(DispatchUntil(*config, 3000, [&] { return order.size() == 4; }));
  CHECK((order == std::vector<int>{1, 2, 1, 2}));
  config = std::unexpected(Error{});
  CHECK(service.Finished());
}

void TestAServiceMessageTheLibraryCantDecodeDropsTheConnectionAndReconnects() {
  ExpectAReconnectAfter([](Peer &first) {
    // A changed message cut short.
    std::vector<std::byte> bytes =
        solibre::config::Encode(ServiceMessage(solibre::config::Changed{
            .handle = 1,
            .changed = {KeyValue{.path = "a", .value = Value::Int(10)}}}));
    bytes.resize(bytes.size() - 3);
    first.SendRaw(std::move(bytes));
  });
}

struct Nested {
  std::int64_t top = 1;
  struct Inner {
    std::int64_t deep = 2;
  } inner;
  std::int64_t unbound = 7;
};

// The service of the Reset test: it holds top 5 and inner/deep 6, and wants one
// write that sets both to their defaults, and then nothing.
bool ResetScript(int listener) {
  auto peer = AcceptWithin(listener, 3000);
  if (!peer.has_value() ||
      !Handshake(*peer, Values{Value::Int(5), Value::Int(6)})) {
    return false;
  }
  const auto write = NextWrite(*peer, 3000);
  if (!write.has_value()) {
    return false;
  }
  const std::vector<KeyValue> wanted = {
      KeyValue{.path = "top", .value = Value::Int(1)},
      KeyValue{.path = "inner/deep", .value = Value::Int(2)}};
  // Everything is at its default now: the second Reset sends nothing.
  return write->keys == wanted && !peer->Next(400).has_value() &&
         peer->Closed(3000);
}

void TestResetSendsOneWriteOfTheKeysThatDifferFromTheirDefaults() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), ResetScript);
  auto schema = Schema<Nested>::Builder(1)
                    .Key("top", &Nested::top)
                    .Group("inner", &Nested::inner,
                           [](auto &g) { g.Key("deep", &Nested::Inner::deep); })
                    .Build();
  CHECK(schema.has_value());
  Options options = kOptions;
  const std::string path = SocketIn(tree);
  options.socket_path = path;
  auto config = Config<Nested>::Open(options, *schema);
  if (!Opened(config)) {
    return;
  }
  int events = 0;
  config->OnChange(
      [&events](const Nested &, const ChangedKeys &) { ++events; });
  config->Edit([](Nested &values) { values.unbound = 9; });
  config->Reset();
  CHECK(config->Get().top == 1);
  CHECK(config->Get().inner.deep == 2);
  // Not bound, so not the schema's to reset.
  CHECK(config->Get().unbound == 7);
  config->Reset();
  CHECK(DispatchUntil(*config, 600, [&] { return events > 0; }) == false);
  CHECK(events == 0);
  config = std::unexpected(Error{});
  CHECK(service.Finished());
}

// ── Sends that wait, and R18's line ─────────────────────────────────────────

struct Blobs {
  std::string t0;
  std::string t1;
  std::string t2;
  std::string t3;
  std::string t4;
  std::string t5;
  std::string t6;
};

constexpr std::size_t kBlobBytes = 4096;

Schema<Blobs> BlobSchema() {
  auto schema = Schema<Blobs>::Builder(1)
                    .Key("t0", &Blobs::t0, MaxLength{4096})
                    .Key("t1", &Blobs::t1, MaxLength{4096})
                    .Key("t2", &Blobs::t2, MaxLength{4096})
                    .Key("t3", &Blobs::t3, MaxLength{4096})
                    .Key("t4", &Blobs::t4, MaxLength{4096})
                    .Key("t5", &Blobs::t5, MaxLength{4096})
                    .Key("t6", &Blobs::t6, MaxLength{4096})
                    .Build();
  CHECK(schema.has_value());
  return *schema;
}

// A Config of the blobs that sends only when it is saved.
std::expected<Config<Blobs>, Error> OpenBlobs(const ScratchTree &tree) {
  const std::string path = SocketIn(tree);
  const Options options{.app = "org.solibre.x",
                        .name = "blobs",
                        .autosave = false,
                        .socket_path = path};
  return Config<Blobs>::Open(options, BlobSchema());
}

// Edits every blob to `fill` and sends the Edit with Save.
void FillBlobs(Config<Blobs> &config, char fill) {
  const std::string text(kBlobBytes, fill);
  config.Edit([&text](Blobs &blobs) {
    blobs.t0 = blobs.t1 = blobs.t2 = blobs.t3 = text;
    blobs.t4 = blobs.t5 = blobs.t6 = text;
  });
  config.Save();
}

void TestASocketThatStopsReadingIsDroppedPast256KiBAndTheEditsGoAgainMerged() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto first = AcceptWithin(listener, 3000);
    if (!first.has_value() || !Handshake(*first)) {
      return false;
    }
    // The first connection is held and never read again. The second is the
    // library's reconnect, which gets the last Edit, merged, in one write.
    auto second = AcceptWithin(listener, 5000);
    if (!second.has_value() || !Handshake(*second)) {
      return false;
    }
    const auto write = NextWrite(*second, 3000);
    return write.has_value() && write->keys.size() == 7 &&
           write->keys.front().value ==
               Value::String(std::string(kBlobBytes, 'z'));
  });
  auto config = OpenBlobs(tree);
  if (!Opened(config)) {
    return;
  }
  // Each Save is a message of about 28 KiB: the socket takes a few and then
  // gives EAGAIN, and past 256 KiB kept the connection is dropped.
  for (char fill = 'a'; fill < 'z'; ++fill) {
    FillBlobs(*config, fill);
  }
  FillBlobs(*config, 'z');
  // The reconnect has the merged Edit once the script has read it.
  CHECK(DispatchUntil(*config, 5000, [&] { return service.Ended(); }));
  config = std::unexpected(Error{});
  CHECK(service.Finished());
}

void TestARefusedWritePrintsR18sLineOnceAndStopsTheConfig() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Handshake(*peer) ||
        !NextWrite(*peer, 3000).has_value()) {
      return false;
    }
    peer->Send(ServiceMessage(solibre::config::Refused{WireRefusal::kLimit}));
    // The client closes, and sends nothing more.
    return peer->Closed(3000);
  });
  std::array<int, 2> pipe_fds{};
  Holds(::pipe2(pipe_fds.data(), O_CLOEXEC | O_NONBLOCK) == 0);
  const int saved = ::dup(STDERR_FILENO);
  ::dup2(pipe_fds[1], STDERR_FILENO);
  {
    auto config = OpenAt(SocketIn(tree));
    Expect(config.has_value(), "Open succeeds");
    if (config.has_value()) {
      config->Edit([](Settings &s) { s.a = 9; });
      const bool printed = DispatchUntil(
          *config, 3000, [&] { return Readable(pipe_fds[0], 0); });
      Expect(printed, "the line is printed");
      static_cast<void>(DispatchUntil(*config, 300, [] { return false; }));
      // The Config still serves and edits its values.
      Holds(config->Edit([](Settings &s) { s.b = 8; }).empty());
      Holds(config->Get().b == 8);
      Holds(!config->Synced());
    }
  }
  ::dup2(saved, STDERR_FILENO);
  ::close(saved);
  std::array<char, 256> text{};
  const ssize_t length = ::read(pipe_fds[0], text.data(), text.size());
  ::close(pipe_fds[0]);
  ::close(pipe_fds[1]);
  const std::string line(
      text.data(), static_cast<std::size_t>(std::max<ssize_t>(length, 0)));
  Holds(line == "config: org.solibre.x settings: refused: limit\n");
  Holds(service.Finished());
}

// ── Reconnecting, and the descriptors ───────────────────────────────────────

void TestAReconnectFindsAServiceThatCameUpLater() {
  const ScratchTree tree(Scratch());
  auto config = OpenAt(SocketIn(tree));
  if (!Opened(config)) {
    return;
  }
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 5000);
    return peer.has_value() &&
           Handshake(*peer,
                     Values{Value::Int(7), Value::Int(2), Value::Int(3)}) &&
           peer->Closed(5000);
  });
  CHECK(DispatchUntil(*config, 5000, [&] { return config->Get().a == 7; }));
  config = std::unexpected(Error{});
  CHECK(service.Finished());
}

// The most descriptors the child may have open.
constexpr rlim_t kFewDescriptors = 64;

int OpenWithFewDescriptors() {
  const rlimit few{.rlim_cur = kFewDescriptors, .rlim_max = kFewDescriptors};
  CHECK(::setrlimit(RLIMIT_NOFILE, &few) == 0);
  std::vector<kit::UniqueFd> held;
  for (;;) {
    kit::UniqueFd fd(::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0));
    if (!fd.Valid()) {
      break;
    }
    held.push_back(std::move(fd));
  }
  const std::string path = "/nonexistent/socket";
  const auto none = OpenAt(path);
  ExpectRefused(none, Refusal::kLimit);
  // With two descriptors free the epoll and the timer are made, and the
  // socket that can't be is an unreachable service.
  held.pop_back();
  held.pop_back();
  const auto unreachable = OpenAt(path);
  CHECK(unreachable.has_value());
  // The child ends with _exit, which leaves a failed check unprinted.
  std::fflush(stdout);
  return check_status();
}

void TestOpenGivesLimitWhenTheLoopsDescriptorsCantBeMade() {
  CHECK(RunInChild(OpenWithFewDescriptors) == 0);
}

void TestOpenAtTheRealSocketWithNoServiceReturnsAConfig() {
  const auto schema = SettingsSchema();
  const double start = kit::NowMs();
  const auto config = SettingsConfig::Open(kOptions, schema);
  CHECK(config.has_value());
  CHECK(Millis(start) < 500);
}

// A socket that takes no more for a while is waited on, not dropped, while
// what waits is under 256 KiB: the service reads it all later, in order, on
// the one connection, and the descriptor tells when the socket can take more.
void TestASocketThatIsFullForAWhileKeepsItsConnectionAndTheDescriptorWakes() {
  const ScratchTree tree(Scratch());
  ScriptedService service(
      SocketIn(tree), WithPeer([](Peer &peer) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        int writes = 0;
        std::optional<Write> last;
        while (writes < 9) {
          last = NextWrite(peer, 3000);
          if (!last.has_value()) {
            break;
          }
          ++writes;
        }
        // No tenth follows the ninth.
        return writes == 9 && last.has_value() &&
               !NextWrite(peer, 300).has_value() &&
               last->keys.front().value ==
                   Value::String(std::string(kBlobBytes, 'i'));
      }));
  auto config = OpenBlobs(tree);
  if (!Opened(config)) {
    return;
  }
  for (char fill = 'a'; fill <= 'i'; ++fill) {
    FillBlobs(*config, fill);
  }
  // The service reads again after half a second: the socket can take more.
  Holds(Readable(config->EventFd(), 3000));
  Holds(DispatchUntil(*config, 3000, [&] { return service.Ended(); }));
  config = std::unexpected(Error{});
  Holds(service.Finished());
}

// An Edit within 50 ms of the last send waits for the merge window, and the
// descriptor wakes when it ends, not before and not much after.
void TestAMergedEditWakesTheDescriptorWhenItsWindowEnds() {
  const ScratchTree tree(Scratch());
  ScriptedService service(
      SocketIn(tree), WithPeer([](Peer &peer) {
        const auto first = NextWrite(peer, 3000);
        const auto second = NextWrite(peer, 3000);
        return first.has_value() && second.has_value() &&
               first->keys == std::vector<KeyValue>{{.path = "a",
                                                     .value = Value::Int(9)}} &&
               second->keys ==
                   std::vector<KeyValue>{{.path = "b", .value = Value::Int(8)}};
      }));
  auto config = OpenAt(SocketIn(tree));
  if (!Opened(config)) {
    return;
  }
  const int event_fd = config->EventFd();
  config->Edit([](Settings &s) { s.a = 9; });
  config->Edit([](Settings &s) { s.b = 8; });
  Holds(!Readable(event_fd, 0));
  Holds(Readable(event_fd, 1000));
  config->Dispatch();
  config = std::unexpected(Error{});
  Holds(service.Finished());
}

// What the service sent together is all read by one Dispatch.
void TestOneDispatchReadsEveryMessageTheServiceSentTogether() {
  const ScratchTree tree(Scratch());
  ScriptedService service(
      SocketIn(tree), WithPeer([](Peer &peer) {
        SendChanged(peer, {KeyValue{.path = "a", .value = Value::Int(11)}});
        SendChanged(peer, {KeyValue{.path = "b", .value = Value::Int(12)}});
        return peer.Closed(3000);
      }));
  auto config = OpenAt(SocketIn(tree));
  if (!Opened(config)) {
    return;
  }
  Holds(Readable(config->EventFd(), 3000));
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  config->Dispatch();
  Holds(config->Get().a == 11);
  Holds(config->Get().b == 12);
  config = std::unexpected(Error{});
  Holds(service.Finished());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestOpenWithNoSocketReturnsAtOnceWithTheDefaults();
  TestAnAppIdOrNameThatBreaksItsRuleIsRefusedWithNoContact();
  TestOpenReturnsWhenTheServicesValuesArrive();
  TestOpenReturnsAfterASecondWithNoAnswerAndTheValuesComeLater();
  TestEventFdIsReadableWhileDispatchHasWork();
  TestBlockEndsWhenTheDescriptorIsReadableBeforeTheDeadline();
  TestASignalDoesNotEndBlockBeforeTheDescriptorIsReadable();
  TestBlockEndsAtTheDeadlineWhateverErrnoHeldBefore();
  TestBlockReturnsFalseWhenTheDeadlineHasPassed();
  TestEditsAreSentAndDestroyingAConfigSendsTheMergedOnesAndCloses();
  TestADestroyedConfigWithAnUnreadServiceMessageStillDeliversItsWrites();
  TestTwoChangesInOneDispatchEachShowTheEditsMadeBeforeIt();
  TestAListenerThatAddsAListenerChangesNothingForTheEventRunning();
  TestAValueThatFailsTheLibrarysChecksIsServedAsTheDefaultWithNoDrop();
  TestAMessageThatDoesNotFitTheSchemaDropsTheConnectionAndReconnects();
  TestAServiceMessageTheLibraryCantDecodeDropsTheConnectionAndReconnects();
  TestListenersRunInTheOrderTheyWereAdded();
  TestResetSendsOneWriteOfTheKeysThatDifferFromTheirDefaults();
  TestASocketThatStopsReadingIsDroppedPast256KiBAndTheEditsGoAgainMerged();
  TestARefusedWritePrintsR18sLineOnceAndStopsTheConfig();
  TestAReconnectFindsAServiceThatCameUpLater();
  TestASocketThatIsFullForAWhileKeepsItsConnectionAndTheDescriptorWakes();
  TestAMergedEditWakesTheDescriptorWhenItsWindowEnds();
  TestOneDispatchReadsEveryMessageTheServiceSentTogether();
  TestOpenGivesLimitWhenTheLoopsDescriptorsCantBeMade();
  TestOpenAtTheRealSocketWithNoServiceReturnsAConfig();
  return check_status();
}
