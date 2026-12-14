// Covers: config-service R67
//
// Where the service's roots and socket are, from the generated paths header,
// and what may be an edition id.
#include "service/sys/locations.h"

#include <string>

#include "../../../../../../tests/support/check.h"
#include "service/core/layout.h"

namespace {

using solibre::config::IsEditionId;
using solibre::config::ScopeRoots;
using solibre::config::SettingsRoots;
using solibre::config::SocketPath;

void TestTheRootsAreTheEditionsAndTheMachines() {
  const ScopeRoots roots = SettingsRoots("dev");
  CHECK(roots.edition == "/library/settings/editions/dev");
  CHECK(roots.machine == "/library/settings/machine");
}

void TestTheSocketIsInTheBundlesRuntimeFolder() {
  CHECK(SocketPath("org.solibre.config") ==
        "/virtual/runtime/machine/org.solibre.config/socket");
}

void TestAnEditionIdIsOnePathSegmentOfTheNamingRule() {
  CHECK(IsEditionId("dev"));
  CHECK(IsEditionId("edition-2"));
  CHECK(!IsEditionId(""));
  CHECK(!IsEditionId("a/b"));
  CHECK(!IsEditionId(".."));
  CHECK(!IsEditionId("Dev"));
}

}  // namespace

int main() {
  TestTheRootsAreTheEditionsAndTheMachines();
  TestTheSocketIsInTheBundlesRuntimeFolder();
  TestAnEditionIdIsOnePathSegmentOfTheNamingRule();
  return check_status();
}
