// R7, R10, R11: the list as the config holds it, through the config library.
#ifndef SOLIBRE_PINNED_PLACES_SERVICE_CONFIG_CONFIG_LIST_H_
#define SOLIBRE_PINNED_PLACES_SERVICE_CONFIG_CONFIG_LIST_H_

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/pin_list.h"
#include "service/sys/stored_list.h"

namespace solibre::pinned_places::service {

/// The `StoredList` over the service's config, `pinned` of the bundle's own
/// app id, opened with the fallback open: when the config service refuses, it
/// says so on standard error after `lead` and keeps the list in memory.
class ConfigList final : public StoredList {
 public:
  /// `socket_path` is the config service's socket, empty for its own.
  ConfigList(std::string_view lead, std::string_view socket_path);
  ~ConfigList() override;
  ConfigList(const ConfigList &) = delete;
  ConfigList &operator=(const ConfigList &) = delete;
  ConfigList(ConfigList &&) = delete;
  ConfigList &operator=(ConfigList &&) = delete;

  /// R7: one Edit of `pinned`, autosaved.
  void Store(const List &list) override;
  [[nodiscard]] const std::vector<std::string> &Values() const override;
  void OnChange(
      std::function<void(const std::vector<std::string> &)> fn) override;
  [[nodiscard]] int EventFd() const override;
  void Dispatch() override;
  [[nodiscard]] bool Synced() const override;
  void AwaitSynced(std::chrono::steady_clock::time_point deadline) override;

 private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::pinned_places::service

#endif  // SOLIBRE_PINNED_PLACES_SERVICE_CONFIG_CONFIG_LIST_H_
