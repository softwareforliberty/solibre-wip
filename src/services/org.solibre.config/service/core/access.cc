#include "access.h"

#include <algorithm>
#include <string_view>

#include "ports.h"

namespace solibre::config {

bool AccessPolicy::MayUse(Uid uid, std::string_view app_id) const {
  if (uid == 0) {
    return true;
  }
  if (const auto found = std::ranges::find(systems, uid, &SystemIdentity::uid);
      found != systems.end()) {
    return app_id == found->bundle;
  }
  if (uid == app_uid) {
    return std::ranges::find(reserved, app_id) == reserved.end();
  }
  return false;
}

CapClass AccessPolicy::ClassOf(Uid uid) const {
  if (uid == 0 || std::ranges::contains(systems, uid, &SystemIdentity::uid)) {
    return CapClass::kExempt;
  }
  return uid == app_uid ? CapClass::kApp : CapClass::kOther;
}

}  // namespace solibre::config
