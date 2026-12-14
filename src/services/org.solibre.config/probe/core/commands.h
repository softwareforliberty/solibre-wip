// The probe's whole run: its command line, its commands and its lines, over
// ports that `probe/sys` implements (R60). Pure; no system call.
#ifndef SOLIBRE_CONFIG_PROBE_CORE_COMMANDS_H_
#define SOLIBRE_CONFIG_PROBE_CORE_COMMANDS_H_

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/schema.h"
#include "core/types.h"

namespace solibre::config::probe {

/// The exit statuses: 0, 1 when a watch ran out of time, 2 for usage, 3 when
/// no service answered.
inline constexpr int kExitOk = 0;
inline constexpr int kExitTimedOut = 1;
inline constexpr int kExitUsage = 2;
inline constexpr int kExitNoService = 3;

/// The usage line, which every other command line gets.
inline constexpr std::string_view kUsage =
    "usage: config-probe show|set|watch <version> [...]";

/// What the command line asks for.
struct Command {
  enum class Kind { kShow, kSet, kWatch };
  Kind kind = Kind::kShow;
  /// `set`'s keys with their parsed values.
  std::vector<std::pair<KeyId, Value>> assignments;
  /// `watch`'s seconds.
  int seconds = 0;
};

/// The version a command line names, when it is 1 or 2.
std::optional<int> VersionOf(std::span<const std::string_view> args);

/// Parses the arguments, `keys` being the keys of the version they name, by
/// `KeyId`. Nothing for any other arguments, or a path or a value that
/// doesn't fit. A `set` value is parsed as the file reads it.
std::optional<Command> ParseCommand(std::span<const std::string_view> args,
                                    const std::vector<KeySpec> &keys);

/// The config the commands run against, which `probe/sys` implements.
class ProbeConfig {
 public:
  ProbeConfig() = default;
  ProbeConfig(const ProbeConfig &) = delete;
  ProbeConfig &operator=(const ProbeConfig &) = delete;
  ProbeConfig(ProbeConfig &&) = delete;
  ProbeConfig &operator=(ProbeConfig &&) = delete;
  virtual ~ProbeConfig() = default;

  /// Each key's value now, by `KeyId`.
  virtual std::vector<Value> Current() = 0;
  /// Edits the keys, and gives the paths that kept their value.
  virtual std::vector<std::string> Set(
      const std::vector<std::pair<KeyId, Value>> &keys) = 0;
  /// Waits until the service holds what the config holds, or the time is up
  /// (R74). Whether it does.
  virtual bool WaitSynced(double limit_ms) = 0;
  /// Waits for a change event, and gives its key paths, or none when the time
  /// is up.
  virtual std::optional<std::vector<std::string>> WaitChange(
      double limit_ms) = 0;
};

/// How a version's config is made, which `probe/sys` implements.
class ProbeOpener {
 public:
  ProbeOpener() = default;
  ProbeOpener(const ProbeOpener &) = delete;
  ProbeOpener &operator=(const ProbeOpener &) = delete;
  ProbeOpener(ProbeOpener &&) = delete;
  ProbeOpener &operator=(ProbeOpener &&) = delete;
  virtual ~ProbeOpener() = default;

  /// The keys of the version's schema by `KeyId`, with no connection made.
  virtual std::vector<KeySpec> Keys(int version) = 0;
  /// Opens the version's config, or gives none when Open fails.
  virtual std::unique_ptr<ProbeConfig> Open(int version) = 0;
};

/// Where the probe's lines go.
class Output {
 public:
  Output() = default;
  Output(const Output &) = delete;
  Output &operator=(const Output &) = delete;
  Output(Output &&) = delete;
  Output &operator=(Output &&) = delete;
  virtual ~Output() = default;

  virtual void Line(const std::string &text) = 0;
};

/// Runs a command against `config`, printing its lines, and gives the exit
/// status.
int RunCommand(const Command &command, const std::vector<KeySpec> &keys,
               ProbeConfig &config, Output &output);

/// The whole run, in this order: the version, the keys of its schema, the
/// command, the open and the command run. A command line that doesn't fit
/// prints the usage line and gives 2 before anything is opened.
int RunProbe(std::span<const std::string_view> args, ProbeOpener &opener,
             Output &output);

}  // namespace solibre::config::probe

#endif  // SOLIBRE_CONFIG_PROBE_CORE_COMMANDS_H_
