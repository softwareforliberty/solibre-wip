// Covers: config R1, R2, R3, R4, R5, Q1, Q2
//
// The library's synced wait, fallback open and socket seam, through the public
// header alone, against a scripted config service in a child process at
// `Options::socket_path`: values in time and late, a missing or non-socket path
// as an unreachable service, a wait that ends within its deadline, an end wait
// that sends and waits for the answer, a refused open kept in memory with its
// line, and a Config that makes no connection.
#include <signal.h>  // NOLINT(modernize-deprecated-headers): sigaction is POSIX.
#include <sys/time.h>

#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <thread>
#include <variant>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/config_service.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "config.h"
#include "core/protocol.h"
#include "core/types.h"
#include "core/values.h"

// The numbers below are waits in milliseconds and the values of a test config.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (the scripted service's config and script, which Files'
// edges' tests also spell out)
namespace cfg = solibre::config;
using solibre::testing::Expect;
using solibre::testing::ScratchTree;
using solibre::testing::config_service::AcceptWithin;
using solibre::testing::config_service::CapturedError;
using solibre::testing::config_service::Handshake;
using solibre::testing::config_service::Readable;
using solibre::testing::config_service::ScriptedService;

// A config of two keys.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Settings {
  std::int64_t count = 1;
  std::string name = "x";

  bool operator==(const Settings &) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

cfg::Schema<Settings> SettingsSchema() {
  auto schema = cfg::Schema<Settings>::Builder(1)
                    .Key("count", &Settings::count,
                         cfg::Range<std::int64_t>{.min = 0, .max = 100})
                    .Key("name", &Settings::name, cfg::MaxLength{16})
                    .Build();
  // The schema is fixed in this file, so it builds or the test is wrong.
  return *schema;
}

std::string Scratch() {
  return std::filesystem::temp_directory_path().string();
}

std::string SocketIn(const ScratchTree &tree) {
  return tree.Root() + "/socket";
}

cfg::Values Wire(std::int64_t count, const std::string &name) {
  return cfg::Values{cfg::Value::Int(count), cfg::Value::String(name)};
}

cfg::Options OptionsAt(const std::string &socket) {
  return {.app = "org.solibre.x", .name = "settings", .socket_path = socket};
}

// A script that accepts one client, answers its open with `values` sent
// `delay_ms` after it, and reads it to its close.
ScriptedService::Script Serves(const cfg::Values &values, int delay_ms = 0,
                               int close_wait_ms = 3000) {
  return [values, delay_ms, close_wait_ms](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    return peer.has_value() && Handshake(*peer, values, delay_ms) &&
           peer->Closed(close_wait_ms);
  };
}

// jscpd:ignore-end

// ── The socket seam (R5) ────────────────────────────────────────────────────

void TestOpenAtASocketPathReachesTheServiceAtThatPath() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), Serves(Wire(5, "five")));
  {
    auto config = cfg::Config<Settings>::Open(OptionsAt(SocketIn(tree)),
                                              SettingsSchema());
    Expect(config.has_value());
    if (config.has_value()) {
      Expect(config->Get() == Settings{.count = 5, .name = "five"});
      Expect(config->Synced());
    }
  }
  Expect(service.Finished());
}

// jscpd:ignore-start (the opens and scripts of the tests, which differ in what
// they check)
void TestAMissingPathIsAnUnreachableService() {
  const ScratchTree tree(Scratch());

  auto config =
      cfg::Config<Settings>::Open(OptionsAt(SocketIn(tree)), SettingsSchema());

  Expect(config.has_value());
  if (config.has_value()) {
    Expect(config->Get() == Settings{});
    Expect(!config->Synced());
    Expect(config->EventFd() >= 0);
  }
}

void TestAPathThatIsNotASocketIsAnUnreachableService() {
  const ScratchTree tree(Scratch());
  const std::string path = SocketIn(tree);
  Expect(std::ofstream(path).good());

  auto config = cfg::Config<Settings>::Open(OptionsAt(path), SettingsSchema());

  Expect(config.has_value());
  if (config.has_value()) {
    Expect(config->Get() == Settings{});
    Expect(!config->Synced());
  }
}

// ── The synced wait (R1) ────────────────────────────────────────────────────

using Clock = std::chrono::steady_clock;

// Values that come after Open's own second of waiting end the wait at
// `Synced()`, and the listeners hear of them.
void TestValuesBeforeTheDeadlineEndTheWaitSyncedWithTheListenersCalled() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), Serves(Wire(5, "five"), 1300));
  {
    auto config = cfg::Config<Settings>::Open(OptionsAt(SocketIn(tree)),
                                              SettingsSchema());
    Expect(config.has_value());
    if (!config.has_value()) {
      return;
    }
    Expect(!config->Synced());
    int heard = 0;
    config->OnChange(
        [&heard](const Settings &, const cfg::ChangedKeys &) { ++heard; });

    config->AwaitSynced(Clock::now() + std::chrono::seconds(3));

    Expect(config->Synced());
    Expect(config->Get() == Settings{.count = 5, .name = "five"});
    Expect(heard == 1);
  }
  Expect(service.Finished());
}

// The milliseconds since `start`.
std::int64_t MillisSince(Clock::time_point start) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() -
                                                               start)
      .count();
}

// Values that come after the deadline leave the wait at the deadline, unsynced.
void TestLateValuesEndTheWaitAtTheDeadline() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), Serves(Wire(5, "five"), 1300));
  {
    auto config = cfg::Config<Settings>::Open(OptionsAt(SocketIn(tree)),
                                              SettingsSchema());
    Expect(config.has_value());
    if (!config.has_value()) {
      return;
    }
    const Clock::time_point start = Clock::now();

    config->AwaitSynced(start + std::chrono::milliseconds(100));

    Expect(MillisSince(start) >= 100);
    Expect(MillisSince(start) < 150);
    Expect(!config->Synced());
    Expect(config->Get() == Settings{});
    config->AwaitSynced(Clock::now() + std::chrono::seconds(3));
    Expect(config->Get() == Settings{.count = 5, .name = "five"});
  }
  Expect(service.Finished());
}

// Begun synced, or past its deadline, the wait dispatches once and returns.
void TestAWaitBegunSyncedOrLateDispatchesOnceAndReturns() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Handshake(*peer, Wire(1, "x"))) {
      return false;
    }
    peer->Send(cfg::ServiceMessage(
        cfg::Changed{.handle = 1,
                     .changed = {cfg::KeyValue{.path = "count",
                                               .value = cfg::Value::Int(9)}}}));
    return peer->Closed(3000);
  });
  {
    auto config = cfg::Config<Settings>::Open(OptionsAt(SocketIn(tree)),
                                              SettingsSchema());
    Expect(config.has_value());
    if (!config.has_value()) {
      return;
    }
    Expect(config->Synced());
    Expect(Readable(config->EventFd(), 3000));
    const Clock::time_point start = Clock::now();

    config->AwaitSynced(start - std::chrono::seconds(1));

    Expect(MillisSince(start) < 50);
    Expect(config->Get().count == 9);
    config->AwaitSynced(start + std::chrono::seconds(3));
    Expect(MillisSince(start) < 50);
  }
  Expect(service.Finished());
}

extern "C" void DoNothing(int /*signal*/) {}

// A signal that interrupts the block doesn't end the wait early.
void TestASignalDoesNotEndTheWaitEarly() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), Serves(Wire(5, "five"), 1500));
  {
    auto config = cfg::Config<Settings>::Open(OptionsAt(SocketIn(tree)),
                                              SettingsSchema());
    Expect(config.has_value());
    if (!config.has_value()) {
      return;
    }
    struct sigaction action {};
    action.sa_handler = DoNothing;
    struct sigaction before {};
    Expect(::sigaction(SIGALRM, &action, &before) == 0);
    const itimerval alarm{.it_interval = {},
                          .it_value = {.tv_sec = 0, .tv_usec = 100'000}};
    const Clock::time_point start = Clock::now();
    Expect(::setitimer(ITIMER_REAL, &alarm, nullptr) == 0);

    config->AwaitSynced(start + std::chrono::seconds(3));

    Expect(config->Synced());
    Expect(MillisSince(start) >= 400);
    Expect(::sigaction(SIGALRM, &before, nullptr) == 0);
  }
  Expect(service.Finished());
}

// An Edit that the service hasn't answered is sent by the wait, which returns
// once the write is answered (R2).
void TestTheWaitSendsAnUnansweredEditAndReturnsOnceItIsAnswered() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Handshake(*peer, Wire(1, "x"))) {
      return false;
    }
    const auto message = peer->Next(3000);
    if (!message.has_value() || !std::holds_alternative<cfg::Write>(*message)) {
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    peer->Send(cfg::ServiceMessage(cfg::Written{.handle = 1, .rejected = {}}));
    return peer->Closed(3000);
  });
  {
    auto config = cfg::Config<Settings>::Open(OptionsAt(SocketIn(tree)),
                                              SettingsSchema());
    Expect(config.has_value());
    if (!config.has_value()) {
      return;
    }
    config->Edit([](Settings &held) { held.count = 7; });
    Expect(!config->Synced());
    const Clock::time_point start = Clock::now();

    config->AwaitSynced(start + std::chrono::seconds(3));

    Expect(config->Synced());
    Expect(MillisSince(start) >= 300);
    Expect(MillisSince(start) < 1000);
  }
  Expect(service.Finished());
}

// The wait ends within 10 ms of the deadline (Q1), with a margin for the
// test's own scheduling.
void TestTheWaitEndsPromptlyAtTheDeadline() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), Serves(Wire(5, "five"), 1400));
  {
    auto config = cfg::Config<Settings>::Open(OptionsAt(SocketIn(tree)),
                                              SettingsSchema());
    Expect(config.has_value());
    if (!config.has_value()) {
      return;
    }
    const Clock::time_point start = Clock::now();
    config->AwaitSynced(start + std::chrono::milliseconds(100));
    Expect(MillisSince(start) <= 100 + 10 + 10);
    Expect(!config->Synced());
    // The service is let send its values before the Config closes.
    config->AwaitSynced(Clock::now() + std::chrono::seconds(3));
    Expect(config->Synced());
  }
  Expect(service.Finished());
}

// The wait ends within 10 ms of the values arriving (Q1): the service notes
// the monotonic time, which its child process shares, just before it sends.
void TestTheWaitEndsPromptlyAfterTheValuesCome() {
  const ScratchTree tree(Scratch());
  const std::string stamp = SocketIn(tree) + ".sent";
  ScriptedService service(SocketIn(tree), [stamp](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !peer->Next(3000).has_value()) {
      return false;
    }
    peer->Send(cfg::ServiceMessage(cfg::Welcome{1}));
    if (!peer->Next(3000).has_value()) {
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1300));
    std::ofstream(stamp) << Clock::now().time_since_epoch().count();
    peer->Send(cfg::ServiceMessage(
        cfg::Opened{.handle = 1, .values = Wire(5, "five")}));
    return peer->Closed(3000);
  });
  {
    auto config = cfg::Config<Settings>::Open(OptionsAt(SocketIn(tree)),
                                              SettingsSchema());
    Expect(config.has_value());
    if (!config.has_value()) {
      return;
    }
    config->AwaitSynced(Clock::now() + std::chrono::seconds(3));
    const Clock::time_point returned = Clock::now();
    Expect(config->Synced());
    Clock::rep sent = 0;
    std::ifstream(stamp) >> sent;
    const auto late = std::chrono::duration_cast<std::chrono::milliseconds>(
        returned - Clock::time_point(Clock::duration(sent)));
    Expect(sent != 0 && late.count() >= 0 && late.count() <= 10 + 20);
  }
  Expect(service.Finished());
}

// A wait begun past its deadline, on a Config the service never answers,
// returns at once and leaves it unsynced.
void TestAWaitBegunPastItsDeadlineOnAnUnsyncedConfigReturnsAtOnce() {
  const ScratchTree tree(Scratch());
  auto config =
      cfg::Config<Settings>::Open(OptionsAt(SocketIn(tree)), SettingsSchema());
  Expect(config.has_value());
  if (!config.has_value()) {
    return;
  }
  const Clock::time_point start = Clock::now();

  config->AwaitSynced(start - std::chrono::seconds(1));

  Expect(MillisSince(start) < 50);
  Expect(!config->Synced());
}

// A synced Config to which the service sends nothing has a descriptor that
// stays unreadable: the one long wait of the tests (Q2, the library's half).
void TestASyncedIdleConfigsDescriptorIsNotReadableOverFiveSeconds() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), Serves(Wire(5, "five"), 0, 8000));
  {
    auto config = cfg::Config<Settings>::Open(OptionsAt(SocketIn(tree)),
                                              SettingsSchema());
    Expect(config.has_value());
    if (!config.has_value()) {
      return;
    }
    config->Dispatch();
    Expect(config->Synced());

    Expect(!Readable(config->EventFd(), 5000));
  }
  Expect(service.Finished());
}

// ── The fallback open (R3, R4) ──────────────────────────────────────────────

constexpr std::string_view kLead = "test: cannot keep the settings config: ";

// A script that accepts one client, reads its hello and open, and refuses it.
bool RefusesTheOpen(int listener) {
  auto peer = AcceptWithin(listener, 3000);
  if (!peer.has_value() || !peer->Next(3000).has_value()) {
    return false;
  }
  peer->Send(cfg::ServiceMessage(cfg::Welcome{1}));
  if (!peer->Next(3000).has_value()) {
    return false;
  }
  peer->Send(
      cfg::ServiceMessage(cfg::Refused{cfg::WireRefusal::kNotPermitted}));
  return peer->Closed(2000);
}

void TestAGrantedOpenGivesTheServicesConfigAndSaysNothing() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), Serves(Wire(5, "five")));
  CapturedError captured;
  {
    const auto config = cfg::Config<Settings>::OpenOrInMemory(
        OptionsAt(SocketIn(tree)), SettingsSchema(), kLead);

    Expect(config.Get() == Settings{.count = 5, .name = "five"});
    Expect(config.EventFd() >= 0);
  }
  Expect(captured.Text().empty());
  Expect(service.Finished());
}

void TestARefusedOpenSaysTheLeadAndTheMessageInOneLineAndGivesAConfig() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), RefusesTheOpen);
  CapturedError captured;
  {
    const auto config = cfg::Config<Settings>::OpenOrInMemory(
        OptionsAt(SocketIn(tree)), SettingsSchema(), kLead);

    Expect(config.Get() == Settings{});
  }
  const std::string line = captured.Text();
  Expect(line.starts_with(kLead));
  Expect(line.size() > kLead.size() + 1);
  Expect(line.ends_with('\n'));
  Expect(line.find('\n') == line.size() - 1);
  Expect(service.Finished());
}

void TestARefusalForABadNameIsAnInMemoryConfigToo() {
  CapturedError captured;
  cfg::Options options = OptionsAt("");
  options.app = "Bad";

  const auto config =
      cfg::Config<Settings>::OpenOrInMemory(options, SettingsSchema(), kLead);

  Expect(config.EventFd() == -1);
  Expect(captured.Text().starts_with(kLead));
}

// An In-memory Config: its own Edits over the defaults, always synced, no
// descriptor, no dispatch, and no connection at all.
void TestAnInMemoryConfigKeepsItsOwnEditsAndMakesNoConnection() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), [](int listener) {
    return !AcceptWithin(listener, 700).has_value();
  });
  const std::string socket = SocketIn(tree);
  CapturedError captured;
  {
    cfg::Options options = OptionsAt(socket);
    options.app = "Bad";
    auto config =
        cfg::Config<Settings>::OpenOrInMemory(options, SettingsSchema(), kLead);
    int heard = 0;
    config.OnChange(
        [&heard](const Settings &, const cfg::ChangedKeys &) { ++heard; });
    Expect(config.Synced());
    Expect(config.EventFd() == -1);

    Expect(config.Edit([](Settings &held) { held.count = 7; }).empty());
    Expect(config.Get() == Settings{.count = 7, .name = "x"});
    const auto kept = config.Edit([](Settings &held) { held.count = 500; });
    Expect(kept.size() == 1 && kept.front() == "count");
    Expect(config.Get().count == 7);
    config.Save();
    config.Dispatch();
    Expect(heard == 0);
    const Clock::time_point start = Clock::now();
    config.AwaitSynced(start + std::chrono::seconds(3));
    Expect(MillisSince(start) < 50);
    config.Reset();
    Expect(config.Get() == Settings{});
    Expect(config.Synced());
  }
  Expect(captured.Text().starts_with(kLead));
  Expect(service.Finished());
}

// jscpd:ignore-end

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  // A failed check is seen even when a test then ends the program.
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  TestOpenAtASocketPathReachesTheServiceAtThatPath();
  TestAMissingPathIsAnUnreachableService();
  TestAPathThatIsNotASocketIsAnUnreachableService();
  TestValuesBeforeTheDeadlineEndTheWaitSyncedWithTheListenersCalled();
  TestLateValuesEndTheWaitAtTheDeadline();
  TestAWaitBegunSyncedOrLateDispatchesOnceAndReturns();
  TestASignalDoesNotEndTheWaitEarly();
  TestTheWaitSendsAnUnansweredEditAndReturnsOnceItIsAnswered();
  TestTheWaitEndsPromptlyAtTheDeadline();
  TestTheWaitEndsPromptlyAfterTheValuesCome();
  TestAWaitBegunPastItsDeadlineOnAnUnsyncedConfigReturnsAtOnce();
  TestASyncedIdleConfigsDescriptorIsNotReadableOverFiveSeconds();
  TestAGrantedOpenGivesTheServicesConfigAndSaysNothing();
  TestARefusedOpenSaysTheLeadAndTheMessageInOneLineAndGivesAConfig();
  TestARefusalForABadNameIsAnInMemoryConfigToo();
  TestAnInMemoryConfigKeepsItsOwnEditsAndMakesNoConnection();
  return check_status();
}
