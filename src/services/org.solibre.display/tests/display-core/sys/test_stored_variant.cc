// Covers: system-settings R2, R3, R5, R6, R28, R33, config R13
//
// The stored variant against a scripted config service in a child process,
// reached through the config library's socket-path seam: values in time, late,
// never, invalid, a missing socket then a service, a refused write and a
// refused `Open`.
#include "sys/stored_variant.h"

#include <poll.h>  // NOLINT(misc-include-cleaner): musl and glibc both have it.

#include <chrono>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/config_service.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "core/protocol.h"
#include "core/types.h"
#include "core/values.h"
#include "drawing/theme.h"
#include "kit/clock.h"

// The numbers below are waits in milliseconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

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
using solibre::testing::ScratchTree;
using solibre::testing::config_service::AcceptWithin;
using solibre::testing::config_service::CapturedError;
using solibre::testing::config_service::Peer;
using solibre::testing::config_service::Readable;
using solibre::testing::config_service::ScriptedService;
namespace kit = solibre::kit;
// jscpd:ignore-end

// ── The scripted service: tests/support/cxx/config_service.h ───────────────

// What the service answers an open with.
struct Answer {
  // The variant's value as the file holds it, `light` or `dark`, or anything.
  std::string variant = "light";
  // How long after the open the values are sent.
  int delay_ms = 0;
};

// Answers hello, then the open with the values `answer` says.
bool Greet(Peer &peer, const Answer &answer) {
  return solibre::testing::config_service::Handshake(
      peer, Values{Value::String(answer.variant)}, answer.delay_ms);
}

void SendChanged(Peer &peer, const std::string &variant) {
  peer.Send(ServiceMessage(solibre::config::Changed{
      .handle = 1,
      .changed = {
          KeyValue{.path = "variant", .value = Value::String(variant)}}}));
}

// A script that accepts one client, answers it as `answer` says, and reads it
// to its close.
ScriptedService::Script Serves(const Answer &answer) {
  return [answer](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    return peer.has_value() && Greet(*peer, answer) && peer->Closed(3000);
  };
}

// ── The parent's side ───────────────────────────────────────────────────────

std::string SocketIn(const ScratchTree &tree) {
  return tree.Root() + "/socket";
}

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

// The deadline `wait_ms` from now.
std::chrono::steady_clock::time_point Soon(int wait_ms) {
  return std::chrono::steady_clock::now() + std::chrono::milliseconds(wait_ms);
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
    stored.AwaitFirst(Soon(1000));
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
    stored.AwaitFirst(Soon(100));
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
    if (!peer.has_value() || !Greet(*peer, {})) {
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
    stored.AwaitFirst(Soon(1000));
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
    stored.AwaitFirst(Soon(300));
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
    stored.AwaitFirst(Soon(1000));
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
    if (!peer.has_value() || !Greet(*peer, {})) {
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
    stored.AwaitFirst(Soon(1000));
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
    if (!peer.has_value() || !Greet(*peer, {})) {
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
    stored.AwaitFirst(Soon(1000));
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
// in memory only, nothing heard.
void ExpectItIsInMemory(StoredVariant &stored) {
  const double start = kit::NowMs();
  stored.AwaitFirst(Soon(1000));
  CHECK(kit::NowMs() - start < 900);
  CHECK(stored.Current() == Variant::kLight);
  CHECK(stored.EventFd() == -1);
  stored.Store(Variant::kDark);
  CHECK(stored.Current() == Variant::kDark);
  bool called = false;
  stored.Dispatch([&called](Variant) { called = true; });
  CHECK(!called);
}

// Covers: system-settings R33: an `Open` the library refuses prints R33's
// line and leaves an In-memory stored variant: `light` at once, no
// descriptor, and what `Store` is given kept in memory only.
void TestARefusedOpenPrintsR33sLineAndKeepsTheVariantInMemory() {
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
    ExpectItIsInMemory(stored);
  }
  const std::string line = captured.Text();
  CHECK(line.starts_with("display-core: cannot keep the variant: "));
  CHECK(line.ends_with('\n'));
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
  TestARefusedOpenPrintsR33sLineAndKeepsTheVariantInMemory();
  return check_status();
}
