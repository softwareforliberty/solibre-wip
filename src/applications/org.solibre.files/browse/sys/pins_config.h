// The pinned folders as the `sidebar` config of `org.solibre.files` keeps them
// (files-app R19, R20, Files config): the schema's mapping over a config
// library `Config`, which this header hides behind `Impl`. Files and Text
// Editor's Save and Open windows both open it, with this one schema.
#ifndef SOLIBRE_FILES_SYS_PINS_CONFIG_H_
#define SOLIBRE_FILES_SYS_PINS_CONFIG_H_

#include <chrono>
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
  /// refuses, says so on standard error in a `files: cannot keep the sidebar
  /// config: ` line and keeps the paths in memory only.
  [[nodiscard]] static ConfigPins Open();

  /// As `Open`, to the config service at `socket_path`: the seam the tests use
  /// to reach a scripted service.
  [[nodiscard]] static ConfigPins OpenAt(const std::string &socket_path);

  ~ConfigPins() override;
  ConfigPins(const ConfigPins &) = delete;
  ConfigPins &operator=(const ConfigPins &) = delete;
  ConfigPins(ConfigPins &&) = delete;
  ConfigPins &operator=(ConfigPins &&) = delete;

  /// The paths last heard from the service or stored, in order: a plain read,
  /// which does no I/O.
  [[nodiscard]] std::vector<std::string> Pinned() override;

  /// Keeps `paths`, at most 16 of at most 1,024 bytes each, as the pinned
  /// folders. They are `Pinned()` at once; the service gets them at the next
  /// `Dispatch` that is due.
  void Store(std::vector<std::string> paths) override;

  /// Does the work that is due, without blocking.
  void Dispatch();
  /// Whether the service holds what the config holds. Always true for the
  /// In-memory config of a refused open.
  [[nodiscard]] bool Synced() const;
  /// A descriptor that is readable while `Dispatch` has work; -1 for the
  /// In-memory config of a refused open.
  [[nodiscard]] int EventFd() const;
  /// Dispatches until the service holds the config, the paths that have
  /// arrived and every store, or until `deadline`.
  void AwaitSynced(std::chrono::steady_clock::time_point deadline);

 private:
  class Impl;
  explicit ConfigPins(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_SYS_PINS_CONFIG_H_
