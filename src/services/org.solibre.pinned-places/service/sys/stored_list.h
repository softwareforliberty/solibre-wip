// R7, R10, R11: the list as the config holds it. The port of the service's
// loop over the config library, which `service/config/` implements and the
// integration test replaces with a list it controls.
#ifndef SOLIBRE_PINNED_PLACES_SERVICE_SYS_STORED_LIST_H_
#define SOLIBRE_PINNED_PLACES_SERVICE_SYS_STORED_LIST_H_

#include <chrono>
#include <functional>
#include <string>
#include <vector>

#include "service/core/ports.h"

namespace solibre::pinned_places::service {

/// The list as a config holds it, with the descriptor, dispatch and synced
/// wait the service's loop needs.
class StoredList : public ListStore {
 public:
  ~StoredList() override = default;

  /// The values the config holds now.
  [[nodiscard]] virtual const std::vector<std::string> &Values() const = 0;

  /// Calls `fn` with the values after each change from elsewhere (R10).
  virtual void OnChange(
      std::function<void(const std::vector<std::string> &)> fn) = 0;

  /// A descriptor readable while `Dispatch` has work, or -1 with none.
  [[nodiscard]] virtual int EventFd() const = 0;

  /// Does the work that is due and calls the change listeners.
  virtual void Dispatch() = 0;

  /// Whether the config service holds what this holds (R11).
  [[nodiscard]] virtual bool Synced() const = 0;

  /// Dispatches until `Synced()` or `deadline` (R21).
  virtual void AwaitSynced(std::chrono::steady_clock::time_point deadline) = 0;

 protected:
  StoredList() = default;
  StoredList(const StoredList &) = default;
  StoredList &operator=(const StoredList &) = default;
  StoredList(StoredList &&) = default;
  StoredList &operator=(StoredList &&) = default;
};

}  // namespace solibre::pinned_places::service

#endif  // SOLIBRE_PINNED_PLACES_SERVICE_SYS_STORED_LIST_H_
