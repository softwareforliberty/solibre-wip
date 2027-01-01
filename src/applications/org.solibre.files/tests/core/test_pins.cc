// Covers: files-app R19, R20, pinned-folders R36; files-whole-filesystem R8
//
// The pinned folders' rules: which folders may be pinned, the cap of 16 and of
// 1,024 bytes a path, unpinning, and how the pins follow a folder that Files
// renames or moves to the Trash, each sent to the store as a request.
#include <solibre/file-operations/entry_texts.h>
#include <solibre/file-operations/places.h>
#include "core/pins.h"

#include <functional>
#include <string>
#include <vector>

#include <solibre/file-chooser/pins_port.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "fakes.h"

// The limits are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,bugprone-unchecked-optional-access,readability-magic-numbers)
namespace {

using solibre::filechooser::PinRefusal;
using solibre::fileoperations::PlacesOf;
using solibre::files::Pins;
using solibre::files::fakes::PinStore;
using solibre::testing::Expect;

using Paths = std::vector<std::string>;

const solibre::fileoperations::Places kPlaces = PlacesOf("/users/user");

void TestThePinsStartAsTheStoreHoldsThem() {
  PinStore store;
  store.paths = {"/users/user/a", "/users/user/b"};

  const Pins pins(store, kPlaces);

  Expect(pins.List() == store.paths);
  store.paths.emplace_back("/users/user/c");
  Expect(pins.List().size() == 3);
}

void TestAFolderBelowTheHomeFolderMayBePinned() {
  PinStore store;
  const Pins pins(store, kPlaces);

  Expect(pins.CanAdd("/users/user/projects"));
  Expect(pins.CanAdd("/users/user/documents/projects"));
}

// Covers: files-whole-filesystem R8
void TestAFolderAnywhereMayBePinned() {
  PinStore store;
  const Pins pins(store, kPlaces);

  Expect(pins.CanAdd("/system"));
  Expect(pins.CanAdd("/data/x"));
  Expect(pins.CanAdd("/users/other/a"));
}

void TestTheHomeFolderAPlaceAndTheTrashMayNotBePinned() {
  PinStore store;
  const Pins pins(store, kPlaces);

  Expect(!pins.CanAdd("/"));
  Expect(!pins.CanAdd("/users/user"));
  Expect(!pins.CanAdd("/users/user/desktop"));
  Expect(!pins.CanAdd("/users/user/videos"));
  Expect(!pins.CanAdd("/users/user/library/trash"));
  Expect(!pins.CanAdd("/users/user/library/trash/items"));
  Expect(!pins.CanAdd("/users/user/library/trash/items/folder"));
  Expect(!pins.CanAdd("/users/user/library/trash/records"));
}

void TestAPinnedFolderMayNotBePinnedAgain() {
  PinStore store;
  store.paths = {"/users/user/a"};
  const Pins pins(store, kPlaces);

  Expect(!pins.CanAdd("/users/user/a"));
  Expect(pins.CanAdd("/etc"));
}

void TestARelativePathMayNotBePinned() {
  PinStore store;
  const Pins pins(store, kPlaces);

  Expect(!pins.CanAdd("relative"));
  Expect(!pins.CanAdd("/a/../b"));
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

  Expect(pins.Add("/users/user/last").has_value());

  Expect(pins.List().size() == 16);
  Expect(!pins.CanAdd("/users/user/more"));
  Expect(pins.Add("/users/user/more").has_value());
  Expect(pins.List().size() == 16);
}

void TestAddSendsPinAndTheFolderIsTheLast() {
  PinStore store;
  store.paths = {"/users/user/a"};
  Pins pins(store, kPlaces);

  const auto failure = pins.Add("/users/user/b");

  Expect(failure.has_value());
  Expect(store.requests == Paths{"pin /users/user/b"});
  Expect(pins.List() == Paths{"/users/user/a", "/users/user/b"});
}

void TestAddOfAFolderThatMayNotBePinnedSendsNothing() {
  PinStore store;
  Pins pins(store, kPlaces);

  const auto failure = pins.Add("/users/user/desktop");

  Expect(failure.has_value());
  Expect(pins.List().empty());
  Expect(store.requests.empty());
}

void TestAnInvalidPathRefusalGivesTheOver1024BytesFailure() {
  PinStore store;
  Pins pins(store, kPlaces);
  const std::string too_long =
      "/users/user/" + std::string(1024 - 12 - 1, 'a') + "bc";
  Expect(pins.CanAdd(too_long));
  store.refusal = PinRefusal::kInvalidPath;

  const auto refused = pins.Add(too_long);

  Expect(pins.List().empty());
  Expect(!refused.has_value());
  Expect(!refused.has_value() &&
         refused.error().name == solibre::fileoperations::DisplayName(
                                     std::string(1024 - 12 - 1, 'a') + "bc"));
}

void TestAFullRefusalGivesNoFailure() {
  PinStore store;
  Pins pins(store, kPlaces);
  store.refusal = PinRefusal::kFull;

  Expect(pins.Add("/users/user/a").has_value());
  Expect(pins.List().empty());
}

void TestRemoveSendsUnpinOfAPinnedFolderOnly() {
  PinStore store;
  store.paths = {"/users/user/a", "/users/user/b"};
  Pins pins(store, kPlaces);
  Expect(pins.CanRemove("/users/user/a"));
  Expect(!pins.CanRemove("/users/user/c"));

  Expect(pins.Remove("/users/user/a"));

  Expect(pins.List() == Paths{"/users/user/b"});
  Expect(store.requests == Paths{"unpin /users/user/a"});
  Expect(!pins.Remove("/users/user/a"));
  Expect(store.requests.size() == 1);
}

void TestFollowSendsTheRenameAndTheStoreMovesThePins() {
  PinStore store;
  store.paths = {"/users/user/old", "/users/user/old/deep", "/users/user/older",
                 "/users/user/other"};
  Pins pins(store, kPlaces);

  const bool changed = pins.Follow("/users/user/old", "/users/user/new");

  Expect(changed);
  Expect(store.requests == Paths{"follow /users/user/old /users/user/new"});
  Expect(pins.List() == Paths{"/users/user/new", "/users/user/new/deep",
                              "/users/user/older", "/users/user/other"});
}

void TestFollowOfAFolderNoPinIsAtOrBelowSendsNothing() {
  PinStore store;
  store.paths = {"/users/user/a"};
  Pins pins(store, kPlaces);

  Expect(!pins.Follow("/users/user/b", "/users/user/c"));
  Expect(store.requests.empty());
}

void TestARefusedFollowChangesNothingAndGivesNoFailure() {
  PinStore store;
  store.paths = {"/users/user/old"};
  Pins pins(store, kPlaces);
  store.refusal = PinRefusal::kInvalidPath;

  Expect(
      !pins.Follow("/users/user/old", "/users/user/" + std::string(2000, 'n')));

  Expect(pins.List() == Paths{"/users/user/old"});
}

void TestRemoveBelowSendsDropForTheTrashedFolder() {
  PinStore store;
  store.paths = {"/users/user/a", "/users/user/a/b", "/users/user/ab",
                 "/users/user/c"};
  Pins pins(store, kPlaces);

  Expect(pins.RemoveBelow("/users/user/a"));

  Expect(store.requests == Paths{"drop /users/user/a"});
  Expect(pins.List() == Paths{"/users/user/ab", "/users/user/c"});
  Expect(!pins.RemoveBelow("/users/user/zzz"));
  Expect(store.requests.size() == 1);
}

void TestOnChangedForwardsTheListenerToTheStore() {
  PinStore store;
  Pins pins(store, kPlaces);
  int heard = 0;

  pins.OnChanged([&heard] { ++heard; });

  Expect(store.listeners.size() == 1);
  for (const auto &listener : store.listeners) {
    listener();
  }
  Expect(heard == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,bugprone-unchecked-optional-access,readability-magic-numbers)

int main() {
  TestThePinsStartAsTheStoreHoldsThem();
  TestAFolderBelowTheHomeFolderMayBePinned();
  TestAFolderAnywhereMayBePinned();
  TestTheHomeFolderAPlaceAndTheTrashMayNotBePinned();
  TestAPinnedFolderMayNotBePinnedAgain();
  TestARelativePathMayNotBePinned();
  TestAPathThatIsNotUtf8MayNotBePinned();
  TestOnly16FoldersMayBePinned();
  TestAddSendsPinAndTheFolderIsTheLast();
  TestAddOfAFolderThatMayNotBePinnedSendsNothing();
  TestAnInvalidPathRefusalGivesTheOver1024BytesFailure();
  TestAFullRefusalGivesNoFailure();
  TestRemoveSendsUnpinOfAPinnedFolderOnly();
  TestFollowSendsTheRenameAndTheStoreMovesThePins();
  TestFollowOfAFolderNoPinIsAtOrBelowSendsNothing();
  TestARefusedFollowChangesNothingAndGivesNoFailure();
  TestRemoveBelowSendsDropForTheTrashedFolder();
  TestOnChangedForwardsTheListenerToTheStore();
  return check_status();
}
