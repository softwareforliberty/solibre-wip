// Covers: system-settings R2, R3, R5, R6, R28, R33
//
// The stored variant against a scripted config service in a child process,
// reached through the config library's socket-path seam: values in time, late,
// never, invalid, a missing socket then a service, a refused write and a
// refused `Open`.
#include "sys/stored_variant.h"

#include <fcntl.h>
#include <poll.h>  // NOLINT(misc-include-cleaner): musl and glibc both have it.
#include <signal.h>  // NOLINT(modernize-deprecated-headers): kill is POSIX.
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "core/protocol.h"
#include "core/types.h"
#include "core/values.h"
#include "drawing/theme.h"
#include "kit/clock.h"
#include "kit/seqpacket.h"
#include "kit/unique_fd.h"

// The numbers below are waits in milliseconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::ClientMessage;
using solibre::config::Hello;
// jscpd:ignore-start (a scripted config service, as the config library's own
// tests have, and the scripts each case sets up)
using solibre::config::KeyValue;
using solibre::config::ServiceMessage;
using solibre::config::Value;
using solibre::config::Values;
using solibre::config::WireRefusal;
using solibre::config::Write;
using solibre::display::StoredVariant;
using solibre::display::Variant;
using solibre::testing::Expect;
using solibre::testing::ScratchTree;
namespace kit = solibre::kit;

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

// What the service answers an open with.
struct Answer {
  // The variant's value as the file holds it, `light` or `dark`, or anything.
  std::string variant = "light";
  // How long after the open the values are sent.
  int delay_ms = 0;
};

// Answers hello, then the open with the values `answer` says.
bool Handshake(Peer &peer, const Answer &answer) {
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
  std::this_thread::sleep_for(std::chrono::milliseconds(answer.delay_ms));
  peer.Send(ServiceMessage(
      solibre::config::Opened{1, Values{Value::String(answer.variant)}}));
  return true;
}

void SendChanged(Peer &peer, const std::string &variant) {
  peer.Send(ServiceMessage(solibre::config::Changed{
      1, {KeyValue{"variant", Value::String(variant)}}}));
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
// jscpd:ignore-end

// A script that accepts one client, answers it as `answer` says, and reads it
// to its close.
ScriptedService::Script Serves(const Answer &answer) {
  return [answer](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    return peer.has_value() && Handshake(*peer, answer) && peer->Closed(3000);
  };
}

// ── The parent's side ───────────────────────────────────────────────────────

std::string SocketIn(const ScratchTree &tree) {
  return tree.Root() + "/socket";
}

// What opening a stored variant prints to standard error, for the case where
// it prints.
class CapturedError {
 public:
  CapturedError() {
    std::array<int, 2> ends{};
    CHECK(::pipe2(ends.data(), O_CLOEXEC | O_NONBLOCK) == 0);
    read_end_.Reset(ends[0]);
    write_end_.Reset(ends[1]);
    saved_.Reset(::dup(STDERR_FILENO));
    ::dup2(write_end_.Get(), STDERR_FILENO);
  }
  ~CapturedError() { Restore(); }
  CapturedError(const CapturedError &) = delete;
  CapturedError &operator=(const CapturedError &) = delete;
  CapturedError(CapturedError &&) = delete;
  CapturedError &operator=(CapturedError &&) = delete;

  // Everything written so far.
  std::string Text() {
    Restore();
    std::array<char, 512> text{};
    const ssize_t length = ::read(read_end_.Get(), text.data(), text.size());
    return {text.data(),
            static_cast<std::size_t>(std::max<ssize_t>(length, 0))};
  }

 private:
  void Restore() {
    if (saved_.Get() >= 0) {
      ::dup2(saved_.Get(), STDERR_FILENO);
      saved_.Reset();
    }
  }

  kit::UniqueFd read_end_;
  kit::UniqueFd write_end_;
  kit::UniqueFd saved_;
};

// Dispatches while `done` is false, for at most `wait_ms`, waking when the
// stored variant's descriptor is readable.
bool DispatchUntil(StoredVariant &stored, int wait_ms,
                   const std::function<void(Variant)> &on_change,
                   const std::function<bool()> &done) {
  const double deadline = kit::NowMs() + wait_ms;
  while (kit::NowMs() < deadline) {
    stored.Dispatch(on_change);
    if (done()) {
      return true;
    }
    Readable(stored.EventFd(), 20);
  }
  stored.Dispatch(on_change);
  return done();
}

// ── Cases ───────────────────────────────────────────────────────────────────

// Covers: system-settings R3: values that come in time are the variant at
// once, and the wait for them returns at once.
void TestValuesInTimeAreCurrentAtOnce() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  ScriptedService service(SocketIn(tree), Serves({.variant = "dark"}));
  {
    StoredVariant stored = StoredVariant::OpenAt(SocketIn(tree));
    const double start = kit::NowMs();
    stored.AwaitFirst(start + 1000);
    CHECK(kit::NowMs() - start < 900);
    CHECK(stored.Current() == Variant::kDark);
    CHECK(stored.EventFd() >= 0);
  }
  CHECK(service.Finished());
}

// Covers: system-settings R3, R6: values that come after the wait are the
// variant when they do, and are heard as a change.
void TestLateValuesAreHeardAsAChange() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  ScriptedService service(SocketIn(tree),
                          Serves({.variant = "dark", .delay_ms = 1300}));
  {
    StoredVariant stored = StoredVariant::OpenAt(SocketIn(tree));
    // jscpd:ignore-start (a scripted config service, as the config library's
    // own tests have, and the scripts each case sets up)
    stored.AwaitFirst(kit::NowMs() + 100);
    CHECK(stored.Current() == Variant::kLight);
    std::vector<Variant> heard;
    CHECK(DispatchUntil(
        stored, 3000, [&heard](Variant variant) { heard.push_back(variant); },
        [&heard] { return !heard.empty(); }));
    // jscpd:ignore-end
    CHECK(heard == std::vector<Variant>{Variant::kDark});
    CHECK(stored.Current() == Variant::kDark);
  }
  CHECK(service.Finished());
}

// Covers: system-settings R6: a change the service reports after the values,
// such as a hand edit of the file, is heard once with its variant.
// jscpd:ignore-start (a scripted config service, as the config library's own
// tests have, and the scripts each case sets up)
void TestAChangeFromElsewhereIsHeardOnce() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Handshake(*peer, {})) {
      return false;
    }
    // jscpd:ignore-end
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    SendChanged(*peer, "dark");
    return peer->Closed(3000);
  });
  {
    StoredVariant stored = StoredVariant::OpenAt(SocketIn(tree));
    // jscpd:ignore-start (a scripted config service, as the config library's
    // own tests have, and the scripts each case sets up)
    stored.AwaitFirst(kit::NowMs() + 1000);
    CHECK(stored.Current() == Variant::kLight);
    std::vector<Variant> heard;
    CHECK(DispatchUntil(
        stored, 3000, [&heard](Variant variant) { heard.push_back(variant); },
        [&heard] { return !heard.empty(); }));
    // jscpd:ignore-end
    static_cast<void>(DispatchUntil(
        stored, 300, [&heard](Variant variant) { heard.push_back(variant); },
        [] { return false; }));
    CHECK(heard == std::vector<Variant>{Variant::kDark});
  }
  CHECK(service.Finished());
}

// Covers: system-settings R3: values that never come leave `light` at the
// deadline.
void TestValuesThatNeverComeLeaveLightAtTheDeadline() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    // The hello and the open are read and never answered.
    return peer.has_value() && peer->Next(3000).has_value() &&
           peer->Closed(5000);
  });
  {
    StoredVariant stored = StoredVariant::OpenAt(SocketIn(tree));
    const double start = kit::NowMs();
    stored.AwaitFirst(start + 300);
    const double waited = kit::NowMs() - start;
    CHECK(waited >= 250);
    CHECK(stored.Current() == Variant::kLight);
  }
  CHECK(service.Finished());
}

// Covers: system-settings R2: a value that isn't `light` or `dark` is served
// as `light`.
void TestAnInvalidValueIsLight() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  ScriptedService service(SocketIn(tree), Serves({.variant = "blue"}));
  {
    StoredVariant stored = StoredVariant::OpenAt(SocketIn(tree));
    stored.AwaitFirst(kit::NowMs() + 1000);
    CHECK(stored.Current() == Variant::kLight);
  }
  CHECK(service.Finished());
}

// Covers: system-settings R3: with no socket the open returns at once, and the
// values of a service that comes later are heard as a change.
void TestAMissingSocketThenAServiceIsHeardAsAChange() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  std::optional<ScriptedService> service;
  {
    const double start = kit::NowMs();
    StoredVariant stored = StoredVariant::OpenAt(SocketIn(tree));
    CHECK(kit::NowMs() - start < 900);
    CHECK(stored.Current() == Variant::kLight);
    service.emplace(SocketIn(tree), Serves({.variant = "dark"}));
    std::vector<Variant> heard;
    CHECK(DispatchUntil(
        stored, 5000, [&heard](Variant variant) { heard.push_back(variant); },
        [&heard] { return !heard.empty(); }));
    CHECK(heard == std::vector<Variant>{Variant::kDark});
  }
  CHECK(service->Finished());
}

// Covers: system-settings R5: `Store` sends the variant as a write of the key
// `variant`, and the stored variant is current at once.
// jscpd:ignore-start (a scripted config service, as the config library's own
// tests have, and the scripts each case sets up)
void TestStoreWritesTheKeyAndIsCurrentAtOnce() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Handshake(*peer, {})) {
      return false;
    }
    const auto message = peer->Next(3000);
    if (!message.has_value() || !std::holds_alternative<Write>(*message)) {
      return false;
    }
    // jscpd:ignore-end
    const auto &write = std::get<Write>(*message);
    const bool shape = write.keys.size() == 1 &&
                       write.keys.at(0).path == "variant" &&
                       write.keys.at(0).value == Value::String("dark");
    const bool closed = peer->Closed(3000);
    return shape && closed;
  });
  {
    StoredVariant stored = StoredVariant::OpenAt(SocketIn(tree));
    stored.AwaitFirst(kit::NowMs() + 1000);
    stored.Store(Variant::kDark);
    CHECK(stored.Current() == Variant::kDark);
    std::vector<Variant> heard;
    static_cast<void>(DispatchUntil(
        stored, 300, [&heard](Variant variant) { heard.push_back(variant); },
        [] { return false; }));
    // Its own write is not a change from elsewhere.
    CHECK(heard.empty());
  }
  CHECK(service.Finished());
}

// Covers: system-settings R5: a write the service refuses prints the library's
// line, leaves the variant switched and hears no change after.
// jscpd:ignore-start (a scripted config service, as the config library's own
// tests have, and the scripts each case sets up)
void TestARefusedWriteLeavesTheVariantSwitchedAndHearsNothing() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Handshake(*peer, {})) {
      return false;
    }
    const auto message = peer->Next(3000);
    if (!message.has_value() || !std::holds_alternative<Write>(*message)) {
      return false;
    }
    // jscpd:ignore-end
    peer->Send(ServiceMessage(solibre::config::Refused{WireRefusal::kLimit}));
    return peer->Closed(3000);
  });
  std::string line;
  {
    CapturedError captured;
    StoredVariant stored = StoredVariant::OpenAt(SocketIn(tree));
    stored.AwaitFirst(kit::NowMs() + 1000);
    stored.Store(Variant::kDark);
    std::vector<Variant> heard;
    static_cast<void>(DispatchUntil(
        stored, 600, [&heard](Variant variant) { heard.push_back(variant); },
        [] { return false; }));
    CHECK(stored.Current() == Variant::kDark);
    CHECK(heard.empty());
    line = captured.Text();
  }
  CHECK(line == "config: org.solibre.display variant: refused: limit\n");
  CHECK(service.Finished());
}

// What a stored variant that was refused is: `light` at once, no descriptor,
// nothing stored, nothing heard.
void ExpectItKeepsNothing(StoredVariant &stored) {
  const double start = kit::NowMs();
  stored.AwaitFirst(start + 1000);
  CHECK(kit::NowMs() - start < 900);
  CHECK(stored.Current() == Variant::kLight);
  CHECK(stored.EventFd() == -1);
  stored.Store(Variant::kDark);
  CHECK(stored.Current() == Variant::kLight);
  bool called = false;
  stored.Dispatch([&called](Variant) { called = true; });
  CHECK(!called);
}

// Covers: system-settings R33: an `Open` the library refuses prints R33's
// line and leaves a stored variant that is `light` at once, has no
// descriptor and stores nothing.
void TestARefusedOpenPrintsR33sLineAndStoresNothing() {
  // jscpd:ignore-start (a scripted config service, as the config library's own
  // tests have, and the scripts each case sets up)
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !peer->Next(3000).has_value()) {
      return false;
    }
    peer->Send(ServiceMessage(solibre::config::Welcome{1}));
    // jscpd:ignore-end
    if (!peer->Next(3000).has_value()) {
      return false;
    }
    peer->Send(
        ServiceMessage(solibre::config::Refused{WireRefusal::kNotPermitted}));
    // Nothing is stored: the client sends nothing more before it closes.
    return peer->Closed(2000);
  });
  CapturedError captured;
  {
    StoredVariant stored = StoredVariant::OpenAt(SocketIn(tree));
    ExpectItKeepsNothing(stored);
  }
  const std::string line = captured.Text();
  CHECK(line.starts_with("display-core: cannot keep the variant: "));
  CHECK(line.ends_with("\n"));
  CHECK(service.Finished());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestValuesInTimeAreCurrentAtOnce();
  TestLateValuesAreHeardAsAChange();
  TestAChangeFromElsewhereIsHeardOnce();
  TestValuesThatNeverComeLeaveLightAtTheDeadline();
  TestAnInvalidValueIsLight();
  TestAMissingSocketThenAServiceIsHeardAsAChange();
  TestStoreWritesTheKeyAndIsCurrentAtOnce();
  TestARefusedWriteLeavesTheVariantSwitchedAndHearsNothing();
  TestARefusedOpenPrintsR33sLineAndStoresNothing();
  return check_status();
}
