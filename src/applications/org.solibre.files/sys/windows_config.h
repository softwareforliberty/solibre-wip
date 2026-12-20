// The remembered windows as the `windows` config of `org.solibre.files` keeps
// them (files-app R29, Files config): the schema's mapping over a config
// library `Config`, which this header hides behind `Impl`.
#ifndef SOLIBRE_FILES_SYS_WINDOWS_CONFIG_H_
#define SOLIBRE_FILES_SYS_WINDOWS_CONFIG_H_

#include <chrono>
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
  /// refuses, says so on standard error in a `files: cannot keep the windows
  /// config: ` line and keeps the records in memory only.
  [[nodiscard]] static ConfigWindows Open();

  /// As `Open`, to the config service at `socket_path`: the seam the tests use
  /// to reach a scripted service.
  [[nodiscard]] static ConfigWindows OpenAt(const std::string &socket_path);

  ~ConfigWindows() override;
  ConfigWindows(const ConfigWindows &) = delete;
  ConfigWindows &operator=(const ConfigWindows &) = delete;
  ConfigWindows(ConfigWindows &&) = delete;
  ConfigWindows &operator=(ConfigWindows &&) = delete;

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
  /// Whether the service holds what the config holds. Always true for the
  /// In-memory config of a refused open.
  [[nodiscard]] bool Synced() const;
  /// A descriptor that is readable while `Dispatch` has work; -1 for the
  /// In-memory config of a refused open.
  [[nodiscard]] int EventFd() const;
  /// Dispatches until the service holds the config, the records that have
  /// arrived and every store, or until `deadline`.
  void AwaitSynced(std::chrono::steady_clock::time_point deadline);

 private:
  class Impl;
  explicit ConfigWindows(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_SYS_WINDOWS_CONFIG_H_
