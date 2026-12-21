// Owns the list the service serves: loads it, applies each request to it and
// stores it on a change (R7 to R10). Pure; no system call.
#ifndef SOLIBRE_PINNED_PLACES_SERVICE_CORE_KEEPER_H_
#define SOLIBRE_PINNED_PLACES_SERVICE_CORE_KEEPER_H_

#include <expected>
#include <optional>
#include <string>
#include <vector>

#include "core/pin_list.h"
#include "core/pin_types.h"
#include "service/core/ports.h"

namespace solibre::pinned_places::service {

/// What a request did: whether the list changed or why it was refused, and
/// the list as it then is.
struct Applied {
  std::expected<bool, Refusal> result;
  List list;
};

/// The pinned list and its rules (R1 to R4, R8, R9): applies each request to
/// the list, stores the result and says whether it changed.
class Keeper {
 public:
  Keeper(ListStore &store, Log &log);

  /// R8, R9: takes the values the config holds on the first sync as the list,
  /// cleaned. When the cleaning dropped any, stores the cleaned list and logs
  /// how many.
  void Load(const std::vector<std::string> &values);

  /// R1 to R4, R7: applies `request`, and stores the list once if it changed.
  Applied Apply(const Request &request);

  /// R10: the values the config now holds, such as after a hand edit. Cleaned
  /// and stored as `Load` does; gives the list only when it differs from the
  /// one served.
  std::optional<List> Stored(const std::vector<std::string> &values);

  /// The list now.
  [[nodiscard]] const List &Current() const { return list_; }

 private:
  /// The cleaned values, stored and logged when it dropped any.
  List Clean(const std::vector<std::string> &values);

  // The store and the log outlive the keeper, which `main.cc` makes from them.
  // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
  ListStore &store_;
  Log &log_;
  // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
  List list_;
};

}  // namespace solibre::pinned_places::service

#endif  // SOLIBRE_PINNED_PLACES_SERVICE_CORE_KEEPER_H_
