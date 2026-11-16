// R51: the server's sandbox.
#ifndef SOLIBRE_CONFIG_SERVER_SYS_SANDBOX_H_
#define SOLIBRE_CONFIG_SERVER_SYS_SANDBOX_H_

#include <expected>

namespace solibre::config {

/// Enters `org.solibre.sandbox`'s sandbox with the allow-list of the calls the
/// server makes; any other call kills the process. Defined in
/// `server/sandbox_rules.cc`, which no test kind links, since the sandbox is
/// not entered under the sanitizers. The errno on a failure.
[[nodiscard]] std::expected<void, int> EnterSandbox();

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVER_SYS_SANDBOX_H_
