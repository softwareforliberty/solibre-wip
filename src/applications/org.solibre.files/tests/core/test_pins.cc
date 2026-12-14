// Covers: files-app R19, R20
//
// The pinned folders' rules: which folders may be pinned, the cap of 16 and of
// 1,024 bytes a path, unpinning, and how the pins follow a folder that Files
// renames or moves to the Trash.
#include "core/pins.h"

#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "browse/core/listing.h"
#include "browse/core/places.h"
#include "core/failure.h"
#include "fakes.h"

// The limits are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,bugprone-unchecked-optional-access,readability-magic-numbers)
namespace {

using solibre::files::Pins;
using solibre::files::PlacesOf;
using solibre::files::Reason;
using solibre::files::fakes::PinStore;
using solibre::testing::Expect;

using Paths = std::vector<std::string>;

const solibre::files::Places kPlaces = PlacesOf("/users/user");

void TestThePinsStartAsTheStoreHoldsThem() {
  PinStore store;
  store.paths = {"/users/user/a", "/users/user/b"};

  const Pins pins(store, kPlaces);

  Expect(pins.List() == store.paths);
}

void TestAFolderBelowTheHomeFolderMayBePinned() {
  PinStore store;
  const Pins pins(store, kPlaces);

  Expect(pins.CanAdd("/users/user/projects"));
  Expect(pins.CanAdd("/users/user/documents/projects"));
}

void TestTheHomeFolderAPlaceAndTheTrashMayNotBePinned() {
  PinStore store;
  const Pins pins(store, kPlaces);

  Expect(!pins.CanAdd("/users/user"));
  Expect(!pins.CanAdd("/users/user/desktop"));
  Expect(!pins.CanAdd("/users/user/videos"));
  Expect(!pins.CanAdd("/users/user/library/trash"));
  Expect(!pins.CanAdd("/users/user/library/trash/items"));
  Expect(!pins.CanAdd("/users/user/library/trash/items/folder"));
  Expect(!pins.CanAdd("/users/user/library/trash/records"));
}

void TestAPinnedFolderOrOneOutsideTheHomeFolderMayNotBePinned() {
  PinStore store;
  store.paths = {"/users/user/a"};
  const Pins pins(store, kPlaces);

  Expect(!pins.CanAdd("/users/user/a"));
  Expect(!pins.CanAdd("/etc"));
  Expect(!pins.CanAdd("/users/other/a"));
}

void TestAPathThatIsNotUtf8MayNotBePinned() {
  PinStore store;
  const Pins pins(store, kPlaces);

  Expect(!pins.CanAdd("/users/user/bad\xff"));
}

void TestOnly16FoldersMayBePinned() {
  PinStore store;
  for (int each = 0; each < 15; ++each) {
    store.paths.push_back("/users/user/f" + std::to_string(each));
  }
  Pins pins(store, kPlaces);
  Expect(pins.CanAdd("/users/user/last"));

  Expect(!pins.Add("/users/user/last"));

  Expect(pins.List().size() == 16);
  Expect(!pins.CanAdd("/users/user/more"));
  Expect(!pins.Add("/users/user/more"));
  Expect(pins.List().size() == 16);
}

void TestAddPinsAsTheLastFolderAndStoresTheList() {
  PinStore store;
  store.paths = {"/users/user/a"};
  Pins pins(store, kPlaces);

  const auto failure = pins.Add("/users/user/b");

  Expect(!failure);
  Expect(pins.List() == Paths{"/users/user/a", "/users/user/b"});
  Expect(store.paths == pins.List());
  Expect(store.stores == 1);
}

void TestAddOfAFolderThatMayNotBePinnedChangesNothing() {
  PinStore store;
  Pins pins(store, kPlaces);

  const auto failure = pins.Add("/users/user/desktop");

  Expect(!failure);
  Expect(pins.List().empty());
  Expect(store.stores == 0);
}

void TestAPathOver1024BytesGivesItsFailure() {
  PinStore store;
  Pins pins(store, kPlaces);
  const std::string longest =
      "/users/user/" + std::string(1024 - 12 - 1, 'a') + "b";
  const std::string too_long = longest + "c";
  Expect(longest.size() == 1024);
  Expect(pins.CanAdd(too_long));

  Expect(!pins.Add(longest));
  const auto failure = pins.Add(too_long);

  Expect(pins.List() == Paths{longest});
  Expect(failure.has_value());
  Expect(failure->reason == Reason::kPinTooLong);
  Expect(failure->name ==
         solibre::files::DisplayName(std::string(1024 - 12 - 1, 'a') + "bc"));
}

void TestRemoveUnpinsAndStoresTheList() {
  PinStore store;
  store.paths = {"/users/user/a", "/users/user/b"};
  Pins pins(store, kPlaces);
  Expect(pins.CanRemove("/users/user/a"));
  Expect(!pins.CanRemove("/users/user/c"));

  Expect(pins.Remove("/users/user/a"));

  Expect(pins.List() == Paths{"/users/user/b"});
  Expect(store.paths == pins.List());
  Expect(!pins.Remove("/users/user/a"));
  Expect(store.stores == 1);
}

void TestFollowMovesThePinsAtOrBelowTheRenamedFolder() {
  PinStore store;
  store.paths = {"/users/user/old", "/users/user/old/deep", "/users/user/older",
                 "/users/user/other"};
  Pins pins(store, kPlaces);

  const bool changed = pins.Follow("/users/user/old", "/users/user/new");

  Expect(changed);
  Expect(pins.List() == Paths{"/users/user/new", "/users/user/new/deep",
                              "/users/user/older", "/users/user/other"});
  Expect(store.paths == pins.List());
}

void TestFollowOfAFolderNoPinIsAtOrBelowChangesNothing() {
  PinStore store;
  store.paths = {"/users/user/a"};
  Pins pins(store, kPlaces);

  Expect(!pins.Follow("/users/user/b", "/users/user/c"));
  Expect(store.stores == 0);
}

void TestFollowDropsAPinThatWouldBeOver1024Bytes() {
  PinStore store;
  store.paths = {"/users/user/old/" + std::string(1000, 'x'),
                 "/users/user/old"};
  Pins pins(store, kPlaces);

  Expect(pins.Follow("/users/user/old", "/users/user/" + std::string(30, 'n')));

  Expect(pins.List() == Paths{"/users/user/" + std::string(30, 'n')});
}

void TestRemoveBelowUnpinsTheFolderMovedToTheTrashAndThoseBelowIt() {
  PinStore store;
  store.paths = {"/users/user/a", "/users/user/a/b", "/users/user/ab",
                 "/users/user/c"};
  Pins pins(store, kPlaces);

  Expect(pins.RemoveBelow("/users/user/a"));

  Expect(pins.List() == Paths{"/users/user/ab", "/users/user/c"});
  Expect(store.paths == pins.List());
  Expect(!pins.RemoveBelow("/users/user/zzz"));
  Expect(store.stores == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,bugprone-unchecked-optional-access,readability-magic-numbers)

int main() {
  TestThePinsStartAsTheStoreHoldsThem();
  TestAFolderBelowTheHomeFolderMayBePinned();
  TestTheHomeFolderAPlaceAndTheTrashMayNotBePinned();
  TestAPinnedFolderOrOneOutsideTheHomeFolderMayNotBePinned();
  TestAPathThatIsNotUtf8MayNotBePinned();
  TestOnly16FoldersMayBePinned();
  TestAddPinsAsTheLastFolderAndStoresTheList();
  TestAddOfAFolderThatMayNotBePinnedChangesNothing();
  TestAPathOver1024BytesGivesItsFailure();
  TestRemoveUnpinsAndStoresTheList();
  TestFollowMovesThePinsAtOrBelowTheRenamedFolder();
  TestFollowOfAFolderNoPinIsAtOrBelowChangesNothing();
  TestFollowDropsAPinThatWouldBeOver1024Bytes();
  TestRemoveBelowUnpinsTheFolderMovedToTheTrashAndThoseBelowIt();
  return check_status();
}
