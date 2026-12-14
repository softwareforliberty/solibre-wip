// Who may use which app id (R42, R43, R76). Pure; no system call.
#ifndef SOLIBRE_CONFIG_SERVICE_CORE_ACCESS_H_
#define SOLIBRE_CONFIG_SERVICE_CORE_ACCESS_H_

#include <string>
#include <string_view>
#include <vector>

#include "ports.h"

namespace solibre::config {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// The spec's Access table, with the identities and bundles it names, built
/// once in `main.cc`.
struct AccessPolicy {
  Uid display_uid = 0;
  Uid app_uid = 0;
  /// The one app id the display may use.
  std::string display_bundle;
  /// The app ids that belong to system components (R76), which `app` may not
  /// use.
  std::vector<std::string> reserved;

  /// Whether a caller with `uid` may use `app_id`: uid 0 any, `display` its
  /// own bundle, `app` any but a reserved id, and any other uid none.
  [[nodiscard]] bool MayUse(Uid uid, std::string_view app_id) const;

  /// R40's cap class of a caller, the one place its identity rule is decided:
  /// uid 0 and `display` are `exempt`, `app` is `app`, any other uid `other`.
  [[nodiscard]] CapClass ClassOf(Uid uid) const;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_CORE_ACCESS_H_
