// What the server's pure core takes from, and gives to, its edges: a config's
// address and the user ids that connections come from. `server/sys` implements
// the ports that join them. Pure; no system call.
#ifndef SOLIBRE_CONFIG_SERVER_CORE_PORTS_H_
#define SOLIBRE_CONFIG_SERVER_CORE_PORTS_H_

#include <compare>
#include <cstdint>
#include <string>

#include "core/types.h"

namespace solibre::config {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// A user id, as `SO_PEERCRED` gives it.
using Uid = std::uint32_t;

/// A config's address: scope, app id, schema version and config name.
struct Address {
  Scope scope = Scope::kEdition;
  std::string app;
  int version = 0;
  std::string name;

  auto operator<=>(const Address &) const = default;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVER_CORE_PORTS_H_
