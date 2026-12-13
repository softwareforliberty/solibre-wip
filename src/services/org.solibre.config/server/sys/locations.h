// Where the server's files and socket are, from the paths header the build
// generates (R50, R67, filesystem-hierarchy's tree).
#ifndef SOLIBRE_CONFIG_SERVER_SYS_LOCATIONS_H_
#define SOLIBRE_CONFIG_SERVER_SYS_LOCATIONS_H_

#include <string>
#include <string_view>

#include "server/core/layout.h"

namespace solibre::config {

/// Whether `text` can be an edition id: one path segment of the rule that
/// names a config.
[[nodiscard]] bool IsEditionId(std::string_view text);

/// The settings roots of the booted edition, `edition_id`, and of the machine.
[[nodiscard]] ScopeRoots SettingsRoots(std::string_view edition_id);

/// The socket of the server of `bundle`: `socket` in its runtime folder.
[[nodiscard]] std::string SocketPath(std::string_view bundle);

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVER_SYS_LOCATIONS_H_
