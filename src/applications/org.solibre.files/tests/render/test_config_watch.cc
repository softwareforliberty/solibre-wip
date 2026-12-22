// Covers: config R8, R9, R10, Q2
//
// The loop watch helper over the toolkit's application, as Files wires it:
// one dispatch for each turn a config's descriptor is readable, none while
// the app is idle, and a watch the loop refuses said in one line with the
// other configs still watched.
// jscpd:ignore-start (each test names the symbols it uses)
#include <array>
#include <cstddef>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/pipe.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/in_turns.h"
#include "config_watch.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/error.h"
// jscpd:ignore-end

namespace {

using solibre::config::ConfigWatches;
using solibre::config::WatchedConfig;
using solibre::testing::Expect;
using solibre::testing::Pipe;
using solibre::toolkit::Application;
using solibre::toolkit::Error;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;

// A sink that keeps the lines said.
std::function<void(const std::string &)> Saying(
    std::vector<std::string> &said) {
  return [&said](const std::string &line) { said.push_back(line); };
}

// Covers: config R8: the config is dispatched once in each turn its descriptor
// is readable, and the watch ends with the helper.
void TestAReadableDescriptorDispatchesOncePerTurn() {
  Harness harness;
  const Pipe pipe;
  int dispatches = 0;
  std::optional<ConfigWatches<Application>> watches;
  const std::array<WatchedConfig, 1> configs{
      {{.name = "sidebar",
        .descriptor = pipe.Descriptor(),
        .dispatch = [&dispatches] { ++dispatches; }}}};
  std::vector<std::string> said;
  InTurns(
      harness,
      {[&] { watches.emplace(harness.App(), "files", configs, Saying(said)); },
       [&] { Expect(dispatches == 0); },
       [&] {
         pipe.Put();
         Expect(dispatches == 0);
       },
       [&] { Expect(dispatches == 0); },
       [&] {
         Expect(dispatches == 1);
         pipe.Take();
         watches.reset();
       }});
  Expect(dispatches == 1);
  Expect(said.empty());
}

// Covers: config R8, Q2: an idle app dispatches nothing and holds no timer, so
// it wakes for no reason of the config's.
void TestAnIdleAppNeverDispatchesAndAddsNoTimer() {
  Harness harness;
  const Pipe pipe;
  int dispatches = 0;
  std::optional<ConfigWatches<Application>> watches;
  const std::array<WatchedConfig, 1> configs{
      {{.name = "windows",
        .descriptor = pipe.Descriptor(),
        .dispatch = [&dispatches] { ++dispatches; }}}};
  std::vector<std::function<void()>> turns;
  turns.emplace_back([&] {
    watches.emplace(harness.App(), "files", configs,
                    [](const std::string &) {});
  });
  constexpr std::size_t kIdleTurns = 50;
  for (std::size_t turn = 0; turn < kIdleTurns; ++turn) {
    turns.emplace_back([&] { Expect(dispatches == 0); });
  }
  InTurns(harness, turns);
  Expect(dispatches == 0);
  for (const auto &deadline : harness.Platform().deadlines) {
    Expect(!deadline.has_value());
  }
}

// Covers: config R9, R10: a descriptor of -1 is not watched and says nothing; a
// watch the loop refuses says its line, and the config after it is watched.
void TestAMissingOrRefusedWatchDoesNotStopTheRest() {
  Harness harness;
  const Pipe taken;
  const Pipe pipe;
  // The loop refuses a descriptor that is watched already.
  auto held = harness.App().Watch(taken.Descriptor(), [] {});
  Expect(held.has_value());
  int refused_dispatches = 0;
  int watched_dispatches = 0;
  std::optional<ConfigWatches<Application>> watches;
  const std::array<WatchedConfig, 3> configs{
      {{.name = "memory",
        .descriptor = -1,
        .dispatch = [&refused_dispatches] { ++refused_dispatches; }},
       {.name = "sidebar",
        .descriptor = taken.Descriptor(),
        .dispatch = [&refused_dispatches] { ++refused_dispatches; }},
       {.name = "windows",
        .descriptor = pipe.Descriptor(),
        .dispatch = [&watched_dispatches] { ++watched_dispatches; }}}};
  std::vector<std::string> said;
  InTurns(harness, {[&] {
                      watches.emplace(harness.App(), "files", configs,
                                      Saying(said));
                      pipe.Put();
                    },
                    [] {}, [] {},
                    [&] {
                      pipe.Take();
                      watches.reset();
                      held = std::unexpected(Error::kNotConnected);
                    }});
  Expect(said ==
         std::vector<std::string>{"files: cannot watch the sidebar config"});
  Expect(watched_dispatches >= 1);
  Expect(refused_dispatches == 0);
}

}  // namespace

int main() {
  TestAReadableDescriptorDispatchesOncePerTurn();
  TestAnIdleAppNeverDispatchesAndAddsNoTimer();
  TestAMissingOrRefusedWatchDoesNotStopTheRest();
  return check_status();
}
