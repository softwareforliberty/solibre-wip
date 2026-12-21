// The probe's whole run: its command line, its commands and its lines, over
// ports that `probe/sys` implements (R52). Pure; no system call.
#ifndef SOLIBRE_PINNED_PLACES_PROBE_CORE_COMMANDS_H_
#define SOLIBRE_PINNED_PLACES_PROBE_CORE_COMMANDS_H_

#include <chrono>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/pin_types.h"

namespace solibre::pinned_places::probe {

/// The exit statuses: 0, 1 for a refusal, 2 for usage, 3 when no service
/// answered.
inline constexpr int kExitOk = 0;
inline constexpr int kExitRefused = 1;
inline constexpr int kExitUsage = 2;
inline constexpr int kExitNoService = 3;

/// The usage line, which every other command line gets.
inline constexpr std::string_view kUsage =
    "usage: pinned-places-probe list|pin|unpin [<path>]";

/// The line a wait that ends unsynced prints.
inline constexpr std::string_view kNoService =
    "pinned-places-probe: no service";

/// How long each wait for the service lasts (R52), in milliseconds.
inline constexpr std::chrono::milliseconds kWait{5000};

/// The pins the commands run against, which `probe/sys` implements.
class ProbePins {
 public:
  ProbePins() = default;
  ProbePins(const ProbePins &) = delete;
  ProbePins &operator=(const ProbePins &) = delete;
  ProbePins(ProbePins &&) = delete;
  ProbePins &operator=(ProbePins &&) = delete;
  virtual ~ProbePins() = default;

  /// Waits until the Pins client is synced, or `wait` has passed (R31).
  /// Whether it is.
  virtual bool AwaitSynced(std::chrono::milliseconds wait) = 0;
  /// The pins now, in order.
  virtual std::vector<std::string> Pinned() = 0;
  virtual std::expected<bool, Refusal> Pin(std::string_view path) = 0;
  virtual std::expected<bool, Refusal> Unpin(std::string_view path) = 0;
};

/// How the pins are opened, which `probe/sys` implements. It is called only
/// for a command line that parses, so a usage error opens nothing.
// jscpd:ignore-start (a counterpart of the config service's, each bundle
// keeping its own)
class ProbeOpener {
 public:
  ProbeOpener() = default;
  ProbeOpener(const ProbeOpener &) = delete;
  ProbeOpener &operator=(const ProbeOpener &) = delete;
  ProbeOpener(ProbeOpener &&) = delete;
  ProbeOpener &operator=(ProbeOpener &&) = delete;
  virtual ~ProbeOpener() = default;

  virtual std::unique_ptr<ProbePins> Open() = 0;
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
  // jscpd:ignore-end

  /// Prints `text` as one line.
  virtual void Line(const std::string &text) = 0;
};

/// Runs the command line `args`, which doesn't hold the program's name, and
/// gives the exit status.
int RunProbe(std::span<const std::string_view> args, ProbeOpener &opener,
             Output &output);

}  // namespace solibre::pinned_places::probe

#endif  // SOLIBRE_PINNED_PLACES_PROBE_CORE_COMMANDS_H_
