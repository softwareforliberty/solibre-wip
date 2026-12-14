// The pinned folders as the `sidebar` config of `org.solibre.files` keeps them
// (files-app R19, R20, Files config): the schema's mapping over the config
// driver, which this header hides behind `Impl`. Files and Text Editor's Save
// and Open windows both open it, with this one schema.
#ifndef SOLIBRE_FILES_SYS_PINS_CONFIG_H_
#define SOLIBRE_FILES_SYS_PINS_CONFIG_H_

#include <memory>
#include <string>
#include <vector>

#include "core/files_ports.h"

namespace solibre::files {

/// The pinned folders in the config service. Used from the thread of the event
/// loop alone.
class ConfigPins final : public PinStore {
 public:
  /// Opens the config `sidebar` of `org.solibre.files`. When the library
  /// refuses, says so on standard error and keeps the paths in memory only.
  [[nodiscard]] static ConfigPins Open();

  /// As `Open`, to the config service at `socket_path`: the seam the tests use
  /// to reach a scripted service.
  [[nodiscard]] static ConfigPins OpenAt(const std::string &socket_path);

  ~ConfigPins() override;
  ConfigPins(const ConfigPins &) = delete;
  ConfigPins &operator=(const ConfigPins &) = delete;
  ConfigPins(ConfigPins &&) = delete;
  ConfigPins &operator=(ConfigPins &&) = delete;

  /// The time `AwaitFirst` and `Flush` take their deadlines in: milliseconds
  /// on the steady clock.
  [[nodiscard]] static double NowMs();

  /// The paths last heard from the service or stored, in order: a plain read,
  /// which does no I/O.
  [[nodiscard]] std::vector<std::string> Pinned() override;

  /// Keeps `paths`, at most 16 of at most 1,024 bytes each, as the pinned
  /// folders. They are `Pinned()` at once; the service gets them at the next
  /// `Dispatch` that is due.
  void Store(std::vector<std::string> paths) override;

  /// Does the work that is due, without blocking.
  void Dispatch();
  /// Whether the service holds what the config holds.
  [[nodiscard]] bool Synced() const;
  /// Dispatches until the paths have arrived, or until `deadline_ms` on the
  /// clock of `NowMs`.
  void AwaitFirst(double deadline_ms);
  /// Dispatches until the service has every store, or until `deadline_ms`.
  void Flush(double deadline_ms);

 private:
  class Impl;
  explicit ConfigPins(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_SYS_PINS_CONFIG_H_
