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

/// A system identity, such as the display's or the pinned-places service's,
/// that may use one app id alone (R40, R42): its uid and the bundle it is
/// limited to.
struct SystemIdentity {
  Uid uid = 0;
  std::string bundle;
};

/// The spec's Access table, with the identities and bundles it names, built
/// once in `main.cc`.
struct AccessPolicy {
  Uid app_uid = 0;
  /// The system identities, each limited to its own bundle and counted with
  /// root's (R40, R42).
  std::vector<SystemIdentity> systems;
  /// The app ids that belong to system components (R76), which `app` may not
  /// use.
  std::vector<std::string> reserved;

  /// Whether a caller with `uid` may use `app_id`: uid 0 any, a system
  /// identity its own bundle alone, `app` any but a reserved id, and any other
  /// uid none.
  [[nodiscard]] bool MayUse(Uid uid, std::string_view app_id) const;

  /// R40's cap class of a caller, the one place its identity rule is decided:
  /// uid 0 and each system identity are `exempt`, `app` is `app`, any other uid
  /// `other`.
  [[nodiscard]] CapClass ClassOf(Uid uid) const;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_CORE_ACCESS_H_
