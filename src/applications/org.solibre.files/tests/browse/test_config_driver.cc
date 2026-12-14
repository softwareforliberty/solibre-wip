// Covers: files-app R19, R29
//
// The one holder of the config library's plumbing that Files' two configs and
// Text Editor's share, against a scripted config service in a child process,
// reached through the library's socket-path seam: values in time, late, a
// missing socket, a write that is sent and answered, and a refused `Open`
// that keeps the values in memory.
#include "browse/sys/config_driver.h"

#include <poll.h>  // NOLINT(misc-include-cleaner): musl and glibc both have it.

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <variant>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/config_service.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "core/protocol.h"
#include "core/types.h"
#include "core/values.h"

// The numbers below are waits in milliseconds and the values of a test config.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace cfg = solibre::config;
using solibre::files::ConfigDriver;
using solibre::testing::Expect;
using solibre::testing::ScratchTree;
using solibre::testing::config_service::AcceptWithin;
using solibre::testing::config_service::CapturedError;
using solibre::testing::config_service::Handshake;
using solibre::testing::config_service::ScriptedService;

// A config of two keys, which stands for Files' own.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Settings {
  std::int64_t count = 1;
  std::string name = "x";

  bool operator==(const Settings &) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

cfg::Schema<Settings> SettingsSchema() {
  auto schema =
      cfg::Schema<Settings>::Builder(1)
          .Key("count", &Settings::count, cfg::Range<std::int64_t>{0, 100})
          .Key("name", &Settings::name, cfg::MaxLength{16})
          .Build();
  // The schema is fixed in this file, so it builds or the test is wrong.
  return *schema;
}

std::string SocketIn(const ScratchTree &tree) {
  return tree.Root() + "/socket";
}

cfg::Values Wire(std::int64_t count, const std::string &name) {
  return cfg::Values{cfg::Value::Int(count), cfg::Value::String(name)};
}

// A script that accepts one client, answers its open with `values` sent
// `delay_ms` after it, and reads it to its close.
ScriptedService::Script Serves(const cfg::Values &values, int delay_ms = 0) {
  return [values, delay_ms](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    return peer.has_value() && Handshake(*peer, values, delay_ms) &&
           peer->Closed(3000);
  };
}

double Now() { return ConfigDriver<Settings>::NowMs(); }

// Dispatches until `done` holds, for at most `wait_ms`.
bool DispatchUntil(ConfigDriver<Settings> &driver, int wait_ms,
                   const std::function<bool()> &done) {
  const double deadline = Now() + wait_ms;
  while (Now() < deadline) {
    driver.Dispatch();
    if (done()) {
      return true;
    }
    static_cast<void>(
        solibre::testing::config_service::Readable(driver.EventFd(), 20));
  }
  driver.Dispatch();
  return done();
}

// jscpd:ignore-start (a scripted service's script, as the config's own tests
// have it)
void TestValuesInTimeAreTheValuesAtOnce() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  ScriptedService service(SocketIn(tree), Serves(Wire(5, "five")));
  {
    auto driver = ConfigDriver<Settings>::OpenAt("settings", SettingsSchema(),
                                                 SocketIn(tree));
    const double start = Now();
    driver.AwaitFirst(start + 1000);
    Expect(Now() - start < 900);
    Expect(driver.Values() == Settings{5, "five"});
    Expect(driver.Synced());
  }
  Expect(service.Finished());
}
// jscpd:ignore-end

void TestLateValuesComeAfterTheWait() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  ScriptedService service(SocketIn(tree), Serves(Wire(5, "five"), 1300));
  {
    auto driver = ConfigDriver<Settings>::OpenAt("settings", SettingsSchema(),
                                                 SocketIn(tree));
    driver.AwaitFirst(Now() + 100);
    Expect(driver.Values() == Settings{});
    Expect(!driver.Synced());
    Expect(DispatchUntil(driver, 3000, [&driver] { return driver.Synced(); }));
    Expect(driver.Values() == Settings{5, "five"});
  }
  Expect(service.Finished());
}

// jscpd:ignore-start (a scripted service's script, as the config's own tests
// have it)
void TestASetIsWrittenAsTheKeysItChangedAndFlushWaitsForTheAnswer() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Handshake(*peer, Wire(1, "x"))) {
      return false;
    }
    const auto message = peer->Next(3000);
    if (!message.has_value() || !std::holds_alternative<cfg::Write>(*message)) {
      return false;
    }
    const auto &write = std::get<cfg::Write>(*message);
    const bool shape = write.keys.size() == 1 &&
                       write.keys.at(0).path == "count" &&
                       write.keys.at(0).value == cfg::Value::Int(7);
    peer->Send(cfg::ServiceMessage(cfg::Written{1, {}}));
    return shape && peer->Closed(3000);
  });
  {
    auto driver = ConfigDriver<Settings>::OpenAt("settings", SettingsSchema(),
                                                 SocketIn(tree));
    driver.AwaitFirst(Now() + 1000);

    driver.Set(Settings{7, "x"});

    Expect(driver.Values() == Settings{7, "x"});
    driver.Flush(Now() + 2000);
    Expect(driver.Synced());
  }
  Expect(service.Finished());
}
// jscpd:ignore-end

void TestAMissingSocketReturnsAtOnceAndKeepsWhatIsSet() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  const double start = Now();

  auto driver = ConfigDriver<Settings>::OpenAt("settings", SettingsSchema(),
                                               SocketIn(tree));

  Expect(Now() - start < 900);
  Expect(driver.Values() == Settings{});
  Expect(!driver.Synced());
  driver.Set(Settings{3, "kept"});
  Expect(driver.Values() == Settings{3, "kept"});
  const double waiting = Now();
  driver.AwaitFirst(waiting + 300);
  Expect(Now() - waiting >= 250);
}

// jscpd:ignore-start (a scripted service's script, as the config's own tests
// have it)
void TestARefusedOpenKeepsTheValuesInMemoryAndSaysSo() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  ScriptedService service(SocketIn(tree), [](int listener) {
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
    // Nothing is stored: the client sends nothing more before it closes.
    return peer->Closed(2000);
  });
  CapturedError captured;
  {
    auto driver = ConfigDriver<Settings>::OpenAt("settings", SettingsSchema(),
                                                 SocketIn(tree));
    const double start = Now();
    driver.AwaitFirst(start + 1000);
    Expect(Now() - start < 900);
    Expect(driver.Synced());
    Expect(driver.EventFd() == -1);
    Expect(driver.Values() == Settings{});
    driver.Set(Settings{9, "memory"});
    driver.Dispatch();
    driver.Flush(Now() + 1000);
    Expect(driver.Values() == Settings{9, "memory"});
    Expect(driver.Synced());
  }
  const std::string line = captured.Text();
  Expect(line.starts_with("files: cannot keep the settings config: "));
  Expect(line.ends_with("\n"));
  Expect(service.Finished());
}
// jscpd:ignore-end

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestValuesInTimeAreTheValuesAtOnce();
  TestLateValuesComeAfterTheWait();
  TestASetIsWrittenAsTheKeysItChangedAndFlushWaitsForTheAnswer();
  TestAMissingSocketReturnsAtOnceAndKeepsWhatIsSet();
  TestARefusedOpenKeepsTheValuesInMemoryAndSaysSo();
  return check_status();
}
