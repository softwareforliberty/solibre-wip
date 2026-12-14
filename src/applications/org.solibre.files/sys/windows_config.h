// The remembered windows as the `windows` config of `org.solibre.files` keeps
// them (files-app R29, Files config): the schema's mapping over the config
// driver, which this header hides behind `Impl`.
#ifndef SOLIBRE_FILES_SYS_WINDOWS_CONFIG_H_
#define SOLIBRE_FILES_SYS_WINDOWS_CONFIG_H_

#include <memory>
#include <string>
#include <vector>

#include "core/system_ports.h"

namespace solibre::files {

/// The remembered windows in the config service. Used from the thread of the
/// event loop alone.
class ConfigWindows final : public WindowStore {
 public:
  /// Opens the config `windows` of `org.solibre.files`. When the library
  /// refuses, says so on standard error and keeps the records in memory only.
  [[nodiscard]] static ConfigWindows Open();

  /// As `Open`, to the config service at `socket_path`: the seam the tests use
  /// to reach a scripted service.
  [[nodiscard]] static ConfigWindows OpenAt(const std::string &socket_path);

  ~ConfigWindows() override;
  ConfigWindows(const ConfigWindows &) = delete;
  ConfigWindows &operator=(const ConfigWindows &) = delete;
  ConfigWindows(ConfigWindows &&) = delete;
  ConfigWindows &operator=(ConfigWindows &&) = delete;

  /// The time `AwaitFirst` and `Flush` take their deadlines in: milliseconds
  /// on the steady clock.
  [[nodiscard]] static double NowMs();

  /// The records last heard from the service or stored, in order: a plain
  /// read, which does no I/O. The four lists, which have the same length when
  /// they are written, are cut to the shortest; a sort name that isn't known
  /// is `Name`.
  [[nodiscard]] std::vector<WindowRecord> Load() override;

  /// Keeps `records`, at most 8, as the four lists. They are `Load()` at once;
  /// the service gets them at the next `Dispatch` that is due.
  void Store(std::vector<WindowRecord> records) override;

  /// Does the work that is due, without blocking.
  void Dispatch();
  /// Whether the service holds what the config holds.
  [[nodiscard]] bool Synced() const;
  /// Dispatches until the records have arrived, or until `deadline_ms` on the
  /// clock of `NowMs`.
  void AwaitFirst(double deadline_ms);
  /// Dispatches until the service has every store, or until `deadline_ms`.
  void Flush(double deadline_ms);

 private:
  class Impl;
  explicit ConfigWindows(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_SYS_WINDOWS_CONFIG_H_
