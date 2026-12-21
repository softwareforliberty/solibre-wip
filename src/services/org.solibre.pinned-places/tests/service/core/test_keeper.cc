// Covers: pinned-folders R7, R8, R9, R10
//
// The Keeper against a fake store and log: what it loads, what each request
// stores, and when a stored change is news.
#include "service/core/keeper.h"

#include <expected>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "core/pin_list.h"
#include "core/pin_types.h"
#include "fakes.h"

namespace {

using solibre::pinned_places::DropRequest;
using solibre::pinned_places::List;
using solibre::pinned_places::PinRequest;
using solibre::pinned_places::Refusal;
using solibre::pinned_places::service::Keeper;
using solibre::pinned_places::testing::FakeLog;
using solibre::pinned_places::testing::FakeStore;

void TestLoadOfNoValuesIsAnEmptyListNothingStoredOrLogged() {
  FakeStore store;
  FakeLog log;
  Keeper keeper(store, log);
  keeper.Load({});
  CHECK(keeper.Current().empty());
  CHECK(store.stored.empty());
  CHECK(log.lines.empty());
}

void TestLoadOfACleanListKeepsItWithoutStoring() {
  FakeStore store;
  FakeLog log;
  Keeper keeper(store, log);
  keeper.Load({"/a", "/b"});
  CHECK((keeper.Current() == List{"/a", "/b"}));
  CHECK(store.stored.empty());
}

void TestLoadOfABadListCleansStoresAndLogsTheCount() {
  FakeStore store;
  FakeLog log;
  Keeper keeper(store, log);
  keeper.Load({"/a", "not a path", "/a", "/b"});
  CHECK((keeper.Current() == List{"/a", "/b"}));
  CHECK((store.stored == std::vector<List>{List{"/a", "/b"}}));
  CHECK((log.lines == std::vector<std::string>{
                          "pinned-places-service: dropped 2 stored pins that "
                          "break the rules"}));
}

void TestAChangingRequestStoresTheListOnce() {
  FakeStore store;
  FakeLog log;
  Keeper keeper(store, log);
  const auto applied = keeper.Apply(PinRequest{"/a"});
  CHECK((applied.result == std::expected<bool, Refusal>(true)));
  CHECK((applied.list == List{"/a"}));
  CHECK((store.stored == std::vector<List>{List{"/a"}}));
}

void TestARequestThatChangesNothingStoresNothing() {
  FakeStore store;
  FakeLog log;
  Keeper keeper(store, log);
  keeper.Load({"/a"});
  const auto applied = keeper.Apply(PinRequest{"/a"});
  CHECK((applied.result == std::expected<bool, Refusal>(false)));
  CHECK((applied.list == List{"/a"}));
  CHECK(store.stored.empty());
}

void TestARefusedRequestStoresNothingAndGivesTheList() {
  FakeStore store;
  FakeLog log;
  Keeper keeper(store, log);
  keeper.Load({"/a"});
  const auto applied = keeper.Apply(DropRequest{"nope"});
  CHECK((applied.result == std::unexpected(Refusal::kInvalidPath)));
  CHECK((applied.list == List{"/a"}));
  CHECK(store.stored.empty());
}

void TestStoredGivesTheListOnlyWhenItDiffers() {
  FakeStore store;
  FakeLog log;
  Keeper keeper(store, log);
  keeper.Load({"/a"});
  CHECK(!keeper.Stored({"/a"}).has_value());
  CHECK((keeper.Stored({"/a", "/b"}) == std::optional<List>(List{"/a", "/b"})));
  CHECK((keeper.Current() == List{"/a", "/b"}));
  CHECK(!keeper.Stored({"/a", "/b"}).has_value());
  CHECK(store.stored.empty());
}

void TestStoredCleansAndStoresABadListAndLogs() {
  FakeStore store;
  FakeLog log;
  Keeper keeper(store, log);
  keeper.Load({});
  const auto news = keeper.Stored({"/a", "/a", "x"});
  CHECK((news == std::optional<List>(List{"/a"})));
  CHECK((store.stored == std::vector<List>{List{"/a"}}));
  CHECK(log.lines.size() == 1);
}

}  // namespace

int main() {
  TestLoadOfNoValuesIsAnEmptyListNothingStoredOrLogged();
  TestLoadOfACleanListKeepsItWithoutStoring();
  TestLoadOfABadListCleansStoresAndLogsTheCount();
  TestAChangingRequestStoresTheListOnce();
  TestARequestThatChangesNothingStoresNothing();
  TestARefusedRequestStoresNothingAndGivesTheList();
  TestStoredGivesTheListOnlyWhenItDiffers();
  TestStoredCleansAndStoresABadListAndLogs();
  return check_status();
}
