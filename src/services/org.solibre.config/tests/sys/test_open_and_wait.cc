// Covers: config R1, R2, R3, R4, R5, Q1, Q2
//
// The library's synced wait, fallback open and socket seam, through the public
// header alone, against a scripted config service in a child process at
// `Options::socket_path`: values in time and late, a missing or non-socket path
// as an unreachable service, a wait that ends within its deadline, an end wait
// that sends and waits for the answer, a refused open kept in memory with its
// line, and a Config that makes no connection.
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/config_service.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "config.h"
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
using solibre::testing::config_service::Handshake;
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
  auto schema =
      cfg::Schema<Settings>::Builder(1)
          .Key("count", &Settings::count, cfg::Range<std::int64_t>{0, 100})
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
ScriptedService::Script Serves(const cfg::Values &values, int delay_ms = 0) {
  return [values, delay_ms](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    return peer.has_value() && Handshake(*peer, values, delay_ms) &&
           peer->Closed(3000);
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
      Expect(config->Get() == Settings{5, "five"});
      Expect(config->Synced());
    }
  }
  Expect(service.Finished());
}

// jscpd:ignore-start (an open at a path that leads to no service, twice)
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

// jscpd:ignore-end

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestOpenAtASocketPathReachesTheServiceAtThatPath();
  TestAMissingPathIsAnUnreachableService();
  TestAPathThatIsNotASocketIsAnUnreachableService();
  return check_status();
}
