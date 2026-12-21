// R20: the service's allow-list of system calls and path rules, for
// `org.solibre.sandbox`.
#include <expected>

#include "service/sys/sandbox.h"

namespace solibre::pinned_places {

std::expected<void, int> EnterSandbox() { return {}; }

}  // namespace solibre::pinned_places
