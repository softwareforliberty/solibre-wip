#include "commands.h"

#include <kdl.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/schema.h"
#include "core/types.h"
#include "file/fixup.h"

namespace solibre::config::probe {

namespace {

// How long a command waits for the service to hold what it holds (R60).
constexpr double kSyncWaitMs = 5000;
constexpr double kMillisecondsPerSecond = 1000;

// The most seconds a watch takes: a day.
constexpr int kMostWatchSeconds = 86400;
constexpr int kDecimalBase = 10;

constexpr std::string_view kNoService = "config-probe: no service";

// Whole seconds as decimal digits, within a day.
std::optional<int> SecondsOf(std::string_view text) {
  if (text.empty()) {
    return std::nullopt;
  }
  int seconds = 0;
  for (const char digit : text) {
    if (digit < '0' || digit > '9') {
      return std::nullopt;
    }
    seconds = (seconds * kDecimalBase) + (digit - '0');
    if (seconds > kMostWatchSeconds) {
      return std::nullopt;
    }
  }
  return seconds;
}

// The key with no constraint, so that a value is read for its type alone: an
// enum is read as the string it is, and the library's Edit rejects what fails
// the constraints (R60).
KeySpec TypeOnly(KeySpec spec) {
  spec.constraints.has_range = false;
  spec.constraints.max_length = std::numeric_limits<std::uint32_t>::max();
  spec.constraints.max_count = std::numeric_limits<std::uint32_t>::max();
  if (spec.kind.base == Base::kEnum) {
    spec.kind.base = Base::kString;
  }
  return spec;
}

// Parses a `set` value as the key's type, by wrapping it as a KDL node.
std::optional<Value> ParseValue(const KeySpec &key, std::string_view text) {
  const auto parsed = kdl::Parse("k " + std::string(text));
  if (!parsed.has_value() || parsed->nodes.size() != 1) {
    return std::nullopt;
  }
  const KeySpec spec = TypeOnly(key);
  ReadResult read = ReadKey(spec, parsed->nodes.data());
  if (read.state != ReadState::kValid) {
    return std::nullopt;
  }
  return std::move(read.value);
}

// One `<path>=<value>` of a `set`, or nothing for one that doesn't fit.
std::optional<std::pair<KeyId, Value>> ParseAssignment(
    std::string_view arg, const std::vector<KeySpec> &keys) {
  const std::size_t equals = arg.find('=');
  if (equals == std::string_view::npos) {
    return std::nullopt;
  }
  const std::string_view path = arg.substr(0, equals);
  const auto found = std::ranges::find(keys, path, &KeySpec::path);
  if (found == keys.end()) {
    return std::nullopt;
  }
  std::optional<Value> value = ParseValue(*found, arg.substr(equals + 1));
  if (!value.has_value()) {
    return std::nullopt;
  }
  return std::make_pair(static_cast<KeyId>(found - keys.begin()),
                        std::move(*value));
}

std::optional<Command> ParseSet(std::span<const std::string_view> assignments,
                                const std::vector<KeySpec> &keys) {
  if (assignments.empty()) {
    return std::nullopt;
  }
  Command command;
  command.kind = Command::Kind::kSet;
  for (const std::string_view arg : assignments) {
    auto assignment = ParseAssignment(arg, keys);
    if (!assignment.has_value()) {
      return std::nullopt;
    }
    command.assignments.push_back(std::move(*assignment));
  }
  return command;
}

void Show(const std::vector<KeySpec> &keys, ProbeConfig &config,
          Output &output) {
  const std::vector<Value> values = config.Current();
  for (KeyId id = 0; id < values.size(); ++id) {
    output.Line(keys[id].path + " " + ValueText(values[id]));
  }
}

int RunSet(const Command &command, ProbeConfig &config, Output &output) {
  for (const std::string &path : config.Set(command.assignments)) {
    output.Line("rejected " + path);
  }
  if (!config.WaitSynced(kSyncWaitMs)) {
    output.Line(std::string(kNoService));
    return kExitNoService;
  }
  return kExitOk;
}

int RunWatch(const Command &command, const std::vector<KeySpec> &keys,
             ProbeConfig &config, Output &output) {
  output.Line("watching");
  const auto changed =
      config.WaitChange(command.seconds * kMillisecondsPerSecond);
  if (!changed.has_value()) {
    return kExitTimedOut;
  }
  for (const std::string &path : *changed) {
    output.Line("changed " + path);
  }
  Show(keys, config, output);
  return kExitOk;
}

int Usage(Output &output) {
  output.Line(std::string(kUsage));
  return kExitUsage;
}

}  // namespace

std::optional<int> VersionOf(std::span<const std::string_view> args) {
  if (args.size() < 2) {
    return std::nullopt;
  }
  if (args[1] == "1") {
    return 1;
  }
  if (args[1] == "2") {
    return 2;
  }
  return std::nullopt;
}

std::optional<Command> ParseCommand(std::span<const std::string_view> args,
                                    const std::vector<KeySpec> &keys) {
  if (!VersionOf(args).has_value()) {
    return std::nullopt;
  }
  if (args[0] == "show" && args.size() == 2) {
    return Command{};
  }
  if (args[0] == "set") {
    return ParseSet(args.subspan(2), keys);
  }
  if (args[0] == "watch" && args.size() == 3) {
    const std::optional<int> seconds = SecondsOf(args[2]);
    if (seconds.has_value()) {
      return Command{.kind = Command::Kind::kWatch,
                     .assignments = {},
                     .seconds = *seconds};
    }
  }
  return std::nullopt;
}

int RunCommand(const Command &command, const std::vector<KeySpec> &keys,
               ProbeConfig &config, Output &output) {
  if (!config.WaitSynced(kSyncWaitMs)) {
    output.Line(std::string(kNoService));
    return kExitNoService;
  }
  switch (command.kind) {
    case Command::Kind::kShow:
      Show(keys, config, output);
      return kExitOk;
    case Command::Kind::kSet:
      return RunSet(command, config, output);
    case Command::Kind::kWatch:
      return RunWatch(command, keys, config, output);
  }
  return kExitUsage;
}

int RunProbe(std::span<const std::string_view> args, ProbeOpener &opener,
             Output &output) {
  const std::optional<int> version = VersionOf(args);
  if (!version.has_value()) {
    return Usage(output);
  }
  const std::vector<KeySpec> keys = opener.Keys(*version);
  const std::optional<Command> command = ParseCommand(args, keys);
  if (!command.has_value()) {
    return Usage(output);
  }
  const std::unique_ptr<ProbeConfig> config = opener.Open(*version);
  if (config == nullptr) {
    output.Line(std::string(kNoService));
    return kExitNoService;
  }
  return RunCommand(*command, keys, *config, output);
}

}  // namespace solibre::config::probe
