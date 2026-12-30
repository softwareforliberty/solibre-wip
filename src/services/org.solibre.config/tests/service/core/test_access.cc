// Covers: config-service R42, R43, R76; pinned-folders R40
//
// Who may use which app id: the spec's Access table, and the reserved app ids
// that `app` is refused.
#include "service/core/access.h"

#include "../../../../../../tests/support/check.h"
#include "service/core/ports.h"

// The uids are the spec's own: `display` 100, `app` 102.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::AccessPolicy;
using solibre::config::CapClass;

constexpr const char *kDisplay = "org.solibre.display";
constexpr const char *kPinned = "org.solibre.pinned-places";

AccessPolicy MakePolicy() {
  return AccessPolicy{
      .app_uid = 102,
      .systems = {{.uid = 100, .bundle = kDisplay},
                  {.uid = 106, .bundle = kPinned}},
      .reserved = {kDisplay, "org.solibre.accounts", kPinned},
  };
}

void TestRootMayUseAnyAppIdReservedOnesIncluded() {
  const AccessPolicy policy = MakePolicy();
  for (const char *app :
       {"org.example", kDisplay, "org.solibre.accounts", "a.b"}) {
    CHECK(policy.MayUse(0, app));
  }
}

void TestTheDisplayMayUseItsOwnBundleOnly() {
  const AccessPolicy policy = MakePolicy();
  CHECK(policy.MayUse(100, kDisplay));
  CHECK(!policy.MayUse(100, "org.example"));
  CHECK(!policy.MayUse(100, "org.solibre.accounts"));
  CHECK(!policy.MayUse(100, "org.solibre.display.extra"));
}

void TestPinnedPlacesMayUseItsOwnBundleOnly() {
  const AccessPolicy policy = MakePolicy();
  CHECK(policy.MayUse(106, kPinned));
  CHECK(!policy.MayUse(106, kDisplay));
  CHECK(!policy.MayUse(106, "org.example"));
  CHECK(!policy.MayUse(106, "org.solibre.pinned-places.extra"));
  CHECK(!policy.MayUse(100, kPinned));
}

void TestAppMayNotUseTheReservedPinnedPlacesId() {
  const AccessPolicy policy = MakePolicy();
  CHECK(!policy.MayUse(102, kPinned));
  CHECK(policy.MayUse(102, "org.solibre.pinned-places-other"));
}

void TestAppMayUseAnyAppIdButAReservedOne() {
  const AccessPolicy policy = MakePolicy();
  CHECK(policy.MayUse(102, "org.example"));
  CHECK(policy.MayUse(102, "org.solibre.display-other"));
  CHECK(!policy.MayUse(102, kDisplay));
  CHECK(!policy.MayUse(102, "org.solibre.accounts"));
}

void TestAnyOtherUidMayUseNone() {
  const AccessPolicy policy = MakePolicy();
  for (const unsigned uid : {1U, 99U, 101U, 103U, 4242U, 4294967295U}) {
    CHECK(!policy.MayUse(uid, "org.example"));
    CHECK(!policy.MayUse(uid, kDisplay));
  }
}

void TestAPolicyWithNoReservedIdsRefusesAppNothing() {
  AccessPolicy policy = MakePolicy();
  policy.reserved.clear();
  CHECK(policy.MayUse(102, kDisplay));
}

void TestRootAndTheDisplayAreExemptAppIsAppAndEveryOtherUidIsOther() {
  const AccessPolicy policy = MakePolicy();
  CHECK(policy.ClassOf(0) == CapClass::kExempt);
  CHECK(policy.ClassOf(100) == CapClass::kExempt);
  CHECK(policy.ClassOf(106) == CapClass::kExempt);
  CHECK(policy.ClassOf(102) == CapClass::kApp);
  for (const unsigned uid : {1U, 101U, 103U, 105U, 4242U}) {
    CHECK(policy.ClassOf(uid) == CapClass::kOther);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestRootMayUseAnyAppIdReservedOnesIncluded();
  TestTheDisplayMayUseItsOwnBundleOnly();
  TestPinnedPlacesMayUseItsOwnBundleOnly();
  TestAppMayNotUseTheReservedPinnedPlacesId();
  TestAppMayUseAnyAppIdButAReservedOne();
  TestAnyOtherUidMayUseNone();
  TestAPolicyWithNoReservedIdsRefusesAppNothing();
  TestRootAndTheDisplayAreExemptAppIsAppAndEveryOtherUidIsOther();
  return check_status();
}
