// Covers: files-app R19, R20, config R11, R12
//
// The pinned folders as the `sidebar` config keeps them, with the production
// schema, against a scripted config service in a child process reached through
// `OpenAt`: the schema the service is sent, the paths it holds, a write of a
// new list, and a plain read of what was last heard or stored.
#include "browse/sys/pins_config.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/config_service.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "core/protocol.h"
#include "core/types.h"
#include "core/values.h"

// The limits are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace cfg = solibre::config;
// jscpd:ignore-start (the clock aliases of a test with a deadline)
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

// The deadline `wait_ms` from now.
Clock::time_point Soon(int wait_ms) {
  return Clock::now() + milliseconds(wait_ms);
}
// jscpd:ignore-end
using solibre::files::ConfigPins;
using solibre::testing::Expect;
using solibre::testing::ScratchTree;
using solibre::testing::config_service::AcceptWithin;
using solibre::testing::config_service::CapturedError;
using solibre::testing::config_service::Handshake;
using solibre::testing::config_service::ScriptedService;

using Paths = std::vector<std::string>;

std::string SocketIn(const ScratchTree &tree) {
  return tree.Root() + "/socket";
}

// The value of a `pinned` key holding `paths`.
cfg::Value Listed(const Paths &paths) {
  std::vector<cfg::Scalar> scalars;
  for (const std::string &path : paths) {
    scalars.emplace_back(path);
  }
  return cfg::Value::List(std::move(scalars));
}

// The text of a list value, one path each.
Paths PathsOf(const cfg::Value &value) {
  Paths paths;
  if (const auto *list = std::get_if<std::vector<cfg::Scalar>>(&value.data)) {
    for (const cfg::Scalar &scalar : *list) {
      paths.push_back(std::get<std::string>(scalar));
    }
  }
  return paths;
}

void TestTheServiceIsOpenedWithTheSidebarSchemaOfFilesApp() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value()) {
      return false;
    }
    const auto hello = peer->Next(3000);
    if (!hello.has_value() || !std::holds_alternative<cfg::Hello>(*hello) ||
        std::get<cfg::Hello>(*hello).app != "org.solibre.files") {
      return false;
    }
    peer->Send(cfg::ServiceMessage(cfg::Welcome{1}));
    const auto open = peer->Next(3000);
    if (!open.has_value() || !std::holds_alternative<cfg::Open>(*open)) {
      return false;
    }
    const auto &opened = std::get<cfg::Open>(*open);
    const bool shape =
        opened.name == "sidebar" && opened.schema.version == 1 &&
        opened.schema.KeyCount() == 1 &&
        opened.schema.Key(0).path == "pinned" &&
        opened.schema.Key(0).kind == cfg::Kind{cfg::Base::kString, true} &&
        opened.schema.Key(0).constraints.max_count == 16 &&
        opened.schema.Key(0).constraints.max_length == 1024 &&
        opened.schema.Key(0).default_value == Listed({});
    peer->Send(cfg::ServiceMessage(cfg::Opened{1, cfg::Values{Listed({})}}));
    return shape && peer->Closed(3000);
  });
  {
    ConfigPins pins = ConfigPins::OpenAt(SocketIn(tree));
    pins.AwaitSynced(Soon(1000));
    Expect(pins.Pinned().empty());
  }
  Expect(service.Finished());
}

void TestThePathsTheServiceHoldsArePinned() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  const Paths held = {"/users/user/work", "/users/user/a b/c"};
  ScriptedService service(SocketIn(tree), [held](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    return peer.has_value() && Handshake(*peer, cfg::Values{Listed(held)}) &&
           peer->Closed(3000);
  });
  {
    ConfigPins pins = ConfigPins::OpenAt(SocketIn(tree));
    pins.AwaitSynced(Soon(1000));
    Expect(pins.Synced());
    Expect(pins.Pinned() == held);
  }
  Expect(service.Finished());
}

void TestStoreWritesTheListAndPinnedReadsItAtOnce() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  const Paths stored = {"/users/user/one", "/users/user/two"};
  ScriptedService service(SocketIn(tree), [stored](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Handshake(*peer, cfg::Values{Listed({})})) {
      return false;
    }
    const auto message = peer->Next(3000);
    if (!message.has_value() || !std::holds_alternative<cfg::Write>(*message)) {
      return false;
    }
    const auto &write = std::get<cfg::Write>(*message);
    const bool shape = write.keys.size() == 1 &&
                       write.keys.at(0).path == "pinned" &&
                       PathsOf(write.keys.at(0).value) == stored;
    peer->Send(cfg::ServiceMessage(cfg::Written{1, {}}));
    return shape && peer->Closed(3000);
  });
  {
    ConfigPins pins = ConfigPins::OpenAt(SocketIn(tree));
    pins.AwaitSynced(Soon(1000));

    pins.Store(stored);

    Expect(pins.Pinned() == stored);
    pins.AwaitSynced(Soon(2000));
    Expect(pins.Synced());
  }
  Expect(service.Finished());
}

void TestWithNoServiceTheStoredPathsAreKeptInMemoryAndNothingBlocks() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  const auto start = Clock::now();

  ConfigPins pins = ConfigPins::OpenAt(SocketIn(tree));
  pins.Store({"/users/user/kept"});
  pins.Dispatch();

  Expect(Clock::now() - start < milliseconds(900));
  Expect(pins.Pinned() == Paths{"/users/user/kept"});
  Expect(!pins.Synced());
}

void TestLateValuesComeAfterTheWait() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  const Paths held = {"/users/user/late"};
  ScriptedService service(SocketIn(tree), [held](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    return peer.has_value() &&
           Handshake(*peer, cfg::Values{Listed(held)}, 1300) &&
           peer->Closed(3000);
  });
  {
    ConfigPins pins = ConfigPins::OpenAt(SocketIn(tree));
    pins.AwaitSynced(Soon(100));
    Expect(pins.Pinned().empty());
    Expect(!pins.Synced());
    pins.AwaitSynced(Soon(3000));
    Expect(pins.Pinned() == held);
  }
  Expect(service.Finished());
}

// jscpd:ignore-start (a scripted service's script, as the config's own tests
// have it)
void TestARefusedOpenKeepsThePathsInMemoryAndSaysSo() {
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
    ConfigPins pins = ConfigPins::OpenAt(SocketIn(tree));
    const auto start = Clock::now();
    pins.AwaitSynced(Soon(1000));
    Expect(Clock::now() - start < milliseconds(900));
    Expect(pins.Synced());
    Expect(pins.EventFd() == -1);
    pins.Store({"/users/user/memory"});
    pins.Dispatch();
    Expect(pins.Pinned() == Paths{"/users/user/memory"});
  }
  const std::string line = captured.Text();
  Expect(line.starts_with("files: cannot keep the sidebar config: "));
  Expect(line.ends_with("\n"));
  Expect(service.Finished());
}
// jscpd:ignore-end

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheServiceIsOpenedWithTheSidebarSchemaOfFilesApp();
  TestThePathsTheServiceHoldsArePinned();
  TestStoreWritesTheListAndPinnedReadsItAtOnce();
  TestWithNoServiceTheStoredPathsAreKeptInMemoryAndNothingBlocks();
  TestLateValuesComeAfterTheWait();
  TestARefusedOpenKeepsThePathsInMemoryAndSaysSo();
  return check_status();
}
