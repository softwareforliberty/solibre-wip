// R20: the service's sandbox.
#ifndef SOLIBRE_PINNED_PLACES_SERVICE_SYS_SANDBOX_H_
#define SOLIBRE_PINNED_PLACES_SERVICE_SYS_SANDBOX_H_

#include <expected>

namespace solibre::pinned_places {

/// Enters `org.solibre.sandbox`'s sandbox with the allow-list of the calls the
/// service makes and its two path rules; any other call kills the process.
/// Defined in `service/sandbox_rules.cc`, which no test kind links, since the
/// sandbox is not entered under the sanitizers. The errno on a failure.
[[nodiscard]] std::expected<void, int> EnterSandbox();

/// The syscall half of `EnterSandbox()`: the allow-list and the rule that
/// `socket` makes only a unix socket (R20), with no path rule, so a test can
/// enter it where the runtime folders are not. The errno on a failure.
[[nodiscard]] std::expected<void, int> EnterSyscallRules();

}  // namespace solibre::pinned_places

#endif  // SOLIBRE_PINNED_PLACES_SERVICE_SYS_SANDBOX_H_
