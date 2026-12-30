// Covers: files-app R29, config R11, R12
//
// The remembered windows as the `windows` config keeps them, with the
// production schema, against a scripted config service in a child process
// reached through `OpenAt`: the schema the service is sent, the records the
// service holds, a write of new records, the four lists cut to the shortest,
// and a plain read of what was last heard or stored.
#include "sys/windows_config.h"

#include <chrono>
#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/file-chooser/listing.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/config_service.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "core/protocol.h"
#include "core/system_ports.h"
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
using solibre::filechooser::Column;
using solibre::files::ConfigWindows;
using solibre::files::WindowRecord;
// jscpd:ignore-start (the usings of a test with a scripted service)
using solibre::testing::Expect;
using solibre::testing::ScratchTree;
using solibre::testing::config_service::AcceptWithin;
using solibre::testing::config_service::CapturedError;
// jscpd:ignore-end
using solibre::testing::config_service::Handshake;
using solibre::testing::config_service::ScriptedService;

using Records = std::vector<WindowRecord>;

std::string SocketIn(const ScratchTree &tree) {
  return tree.Root() + "/socket";
}

cfg::Value Strings(const std::vector<std::string> &texts) {
  std::vector<cfg::Scalar> scalars;
  scalars.reserve(texts.size());
  for (const std::string &text : texts) {
    scalars.emplace_back(text);
  }
  return cfg::Value::List(std::move(scalars));
}

cfg::Value Flags(const std::vector<bool> &flags) {
  std::vector<cfg::Scalar> scalars;
  scalars.reserve(flags.size());
  for (const bool flag : flags) {
    scalars.emplace_back(flag);
  }
  return cfg::Value::List(std::move(scalars));
}

// The four lists the schema has, in the order of its keys.
cfg::Values Held(const std::vector<std::string> &folders,
                 const std::vector<std::string> &sorts,
                 const std::vector<bool> &descending,
                 const std::vector<bool> &hidden) {
  return cfg::Values{Strings(folders), Strings(sorts), Flags(descending),
                     Flags(hidden)};
}

std::vector<std::string> TextsOf(const cfg::Value &value) {
  std::vector<std::string> texts;
  if (const auto *list = std::get_if<std::vector<cfg::Scalar>>(&value.data)) {
    for (const cfg::Scalar &scalar : *list) {
      texts.push_back(std::get<std::string>(scalar));
    }
  }
  return texts;
}

std::vector<bool> FlagsOf(const cfg::Value &value) {
  std::vector<bool> flags;
  if (const auto *list = std::get_if<std::vector<cfg::Scalar>>(&value.data)) {
    for (const cfg::Scalar &scalar : *list) {
      flags.push_back(std::get<bool>(scalar));
    }
  }
  return flags;
}

// jscpd:ignore-start (the handshake as the pins config test scripts it)
void TestTheServiceIsOpenedWithTheWindowsSchemaOfFilesApp() {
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
    // jscpd:ignore-end
    const auto &schema = opened.schema;
    const bool shape =
        opened.name == "windows" && schema.version == 1 &&
        schema.KeyCount() == 4 && schema.Key(0).path == "folders" &&
        schema.Key(1).path == "sorts" && schema.Key(2).path == "descending" &&
        schema.Key(3).path == "hidden" &&
        schema.Key(0).kind ==
            cfg::Kind{.base = cfg::Base::kString, .list = true} &&
        schema.Key(1).kind ==
            cfg::Kind{.base = cfg::Base::kEnum, .list = true} &&
        schema.Key(2).kind ==
            cfg::Kind{.base = cfg::Base::kBool, .list = true} &&
        schema.Key(3).kind ==
            cfg::Kind{.base = cfg::Base::kBool, .list = true} &&
        schema.Key(0).constraints.max_count == 8 &&
        schema.Key(0).constraints.max_length == 1024 &&
        schema.Key(1).constraints.max_count == 8 &&
        schema.Key(2).constraints.max_count == 8 &&
        schema.Key(3).constraints.max_count == 8;
    peer->Send(cfg::ServiceMessage(
        cfg::Opened{.handle = 1, .values = Held({}, {}, {}, {})}));
    return shape && peer->Closed(3000);
  });
  {
    ConfigWindows windows = ConfigWindows::OpenAt(SocketIn(tree));
    windows.AwaitSynced(Soon(1000));
    Expect(windows.Load().empty());
  }
  Expect(service.Finished());
}

void TestTheRecordsTheServiceHoldsAreLoadedInOrder() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    return peer.has_value() &&
           Handshake(*peer, Held({"/users/user", "/users/user/work"},
                                 {"name", "modified"}, {false, true},
                                 {true, false})) &&
           peer->Closed(3000);
  });
  {
    ConfigWindows windows = ConfigWindows::OpenAt(SocketIn(tree));
    windows.AwaitSynced(Soon(1000));

    const Records loaded = windows.Load();

    Expect(windows.Synced());
    Expect(loaded.size() == 2);
    Expect(loaded.at(0) == WindowRecord{.folder = "/users/user",
                                        .column = Column::kName,
                                        .descending = false,
                                        .hidden = true});
    Expect(loaded.at(1) == WindowRecord{.folder = "/users/user/work",
                                        .column = Column::kModified,
                                        .descending = true,
                                        .hidden = false});
  }
  Expect(service.Finished());
}

// jscpd:ignore-start (a case sets up the service as the one before it does)
void TestListsOfUnequalLengthAreCutToTheShortest() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    return peer.has_value() &&
           Handshake(*peer, Held({"/users/user", "/users/a", "/users/b"},
                                 {"size", "kind"}, {true, true, true},
                                 {false, false, false})) &&
           peer->Closed(3000);
  });
  {
    ConfigWindows windows = ConfigWindows::OpenAt(SocketIn(tree));
    windows.AwaitSynced(Soon(1000));

    const Records loaded = windows.Load();

    Expect(loaded.size() == 2);
    Expect(loaded.at(0).column == Column::kSize);
    Expect(loaded.at(1).column == Column::kKind);
  }
  Expect(service.Finished());
}
// jscpd:ignore-end

void TestStoreWritesTheFourListsAndLoadReadsThemAtOnce() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  const Records stored = {{.folder = "/users/user/a",
                           .column = Column::kSize,
                           .descending = true,
                           .hidden = false},
                          {.folder = "/users/user/b",
                           .column = Column::kKind,
                           .descending = false,
                           .hidden = true}};
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Handshake(*peer, Held({}, {}, {}, {}))) {
      return false;
    }
    // jscpd:ignore-start (the write as the pins config test reads it)
    const auto message = peer->Next(3000);
    if (!message.has_value() || !std::holds_alternative<cfg::Write>(*message)) {
      return false;
    }
    const auto &write = std::get<cfg::Write>(*message);
    // jscpd:ignore-end
    std::map<std::string, const cfg::Value *> written;
    for (const auto &key : write.keys) {
      written[key.path] = &key.value;
    }
    const bool shape =
        written.size() == 4 && written.contains("folders") &&
        written.contains("sorts") && written.contains("descending") &&
        written.contains("hidden") &&
        TextsOf(*written.at("folders")) ==
            std::vector<std::string>{"/users/user/a", "/users/user/b"} &&
        TextsOf(*written.at("sorts")) ==
            std::vector<std::string>{"size", "kind"} &&
        FlagsOf(*written.at("descending")) == std::vector<bool>{true, false} &&
        FlagsOf(*written.at("hidden")) == std::vector<bool>{false, true};
    peer->Send(cfg::ServiceMessage(cfg::Written{.handle = 1, .rejected = {}}));
    return shape && peer->Closed(3000);
  });
  {
    ConfigWindows windows = ConfigWindows::OpenAt(SocketIn(tree));
    windows.AwaitSynced(Soon(1000));

    windows.Store(stored);

    Expect(windows.Load() == stored);
    windows.AwaitSynced(Soon(2000));
    Expect(windows.Synced());
  }
  Expect(service.Finished());
}

void TestWithNoServiceTheRecordsAreKeptInMemoryAndNothingBlocks() {
  const ScratchTree tree(std::filesystem::temp_directory_path().string());
  const auto start = Clock::now();
  const Records stored = {{.folder = "/users/user/kept",
                           .column = Column::kName,
                           .descending = false,
                           .hidden = false}};

  ConfigWindows windows = ConfigWindows::OpenAt(SocketIn(tree));
  windows.Store(stored);
  windows.Dispatch();

  Expect(Clock::now() - start < milliseconds(900));
  Expect(windows.Load() == stored);
  Expect(!windows.Synced());
}

// jscpd:ignore-start (a scripted service's script, as the config's own tests
// have it)
void TestARefusedOpenKeepsTheRecordsInMemoryAndSaysSo() {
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
    ConfigWindows windows = ConfigWindows::OpenAt(SocketIn(tree));
    windows.AwaitSynced(Soon(1000));
    Expect(windows.Synced());
    Expect(windows.EventFd() == -1);
    windows.Store({{.folder = "/users/user",
                    .column = Column::kSize,
                    .descending = true,
                    .hidden = false}});
    windows.Dispatch();
    const Records kept = windows.Load();
    Expect(kept.size() == 1);
    Expect(!kept.empty() && kept.front().column == Column::kSize);
  }
  const std::string line = captured.Text();
  Expect(line.starts_with("files: cannot keep the windows config: "));
  Expect(line.ends_with('\n'));
  Expect(service.Finished());
}
// jscpd:ignore-end

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheServiceIsOpenedWithTheWindowsSchemaOfFilesApp();
  TestTheRecordsTheServiceHoldsAreLoadedInOrder();
  TestListsOfUnequalLengthAreCutToTheShortest();
  TestStoreWritesTheFourListsAndLoadReadsThemAtOnce();
  TestWithNoServiceTheRecordsAreKeptInMemoryAndNothingBlocks();
  TestARefusedOpenKeepsTheRecordsInMemoryAndSaysSo();
  return check_status();
}
