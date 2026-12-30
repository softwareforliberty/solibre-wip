// Covers: file-tracking R26, R27
//
// The recent store an app gets: without an id to name its state folder, one
// that holds the list in memory for the run, each app its own.
#include <memory>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "solibre/app-framework/recent_store.h"
#include "solibre/toolkit/application.h"

namespace {

using solibre::appframework::MakeRecentStore;
using solibre::testing::Expect;

using Paths = std::vector<std::string>;

void TestAnAppWithNoIdKeepsTheListInMemory() {
  const solibre::toolkit::Application application;
  const auto store = MakeRecentStore(application);
  Expect(store->Load().empty());

  Expect(store->Store({"/a", "/b"}));

  Expect(store->Load() == (Paths{"/a", "/b"}));
}

void TestTwoStoresOfAppsWithNoIdShareNothing() {
  const solibre::toolkit::Application application;
  const auto first = MakeRecentStore(application);
  const auto second = MakeRecentStore(application);

  Expect(first->Store({"/a"}));

  Expect(second->Load().empty());
}

}  // namespace

int main() {
  TestAnAppWithNoIdKeepsTheListInMemory();
  TestTwoStoresOfAppsWithNoIdShareNothing();
  return check_status();
}
