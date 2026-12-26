// A recent store the tests read and set.
#ifndef TESTS_ORG_SOLIBRE_APP_FRAMEWORK_SUPPORT_FAKE_RECENT_STORE_H_
#define TESTS_ORG_SOLIBRE_APP_FRAMEWORK_SUPPORT_FAKE_RECENT_STORE_H_

#include <string>
#include <vector>

#include <solibre/app-framework/recent_store.h>

namespace solibre::appframework::testing {

// A fake is a bundle of what the test sets and reads.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
class FakeRecentStore final : public RecentStore {
 public:
  [[nodiscard]] std::vector<std::string> Load() override { return held; }
  [[nodiscard]] bool Store(const std::vector<std::string> &paths) override {
    ++stores;
    if (fail) {
      return false;
    }
    held = paths;
    return true;
  }

  std::vector<std::string> held;
  int stores = 0;
  bool fail = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

}  // namespace solibre::appframework::testing

#endif  // TESTS_ORG_SOLIBRE_APP_FRAMEWORK_SUPPORT_FAKE_RECENT_STORE_H_
