// Covers: pinned-folders R36, R38; file-libraries R4, R11
//
// The pinned folders as the pinned-places service keeps them, through the
// client library, against a scripted service in a child process reached
// through `OpenAt`: the four requests that reach it, the refusals that map to
// Files' own, the list and the listener of another client's change, and the
// synced wait.
#include "file_chooser/pinned_places_store.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include <solibre/file-chooser/pins_port.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/pinned_places_service.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"

// The numbers below are waits in milliseconds and the paths of a test list.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace scripted = solibre::pinned_places::scripted;
using scripted::AcceptWithin;
using scripted::CapturedError;
using scripted::Described;
using scripted::Greet;
using scripted::ScriptedService;
using solibre::filechooser::PinRefusal;
using solibre::pinned_places::PinnedPlacesStore;
using solibre::testing::Expect;
using solibre::testing::ScratchTree;

using Clock = std::chrono::steady_clock;
using Paths = std::vector<std::string>;

constexpr const char *kLead = "test: ";

std::string SocketIn(const ScratchTree &tree) {
  return tree.Root() + "/socket";
}

std::string Scratch() {
  return std::filesystem::temp_directory_path().string();
}

PinnedPlacesStore OpenAt(const ScratchTree &tree) {
  return PinnedPlacesStore::OpenAt(SocketIn(tree), kLead);
}

void TestEachOfTheFourRequestsReachesTheService() {
  const ScratchTree tree(Scratch());
  const Paths seen = {"pin /h/a", "unpin /h/other", "follow /h/old /h/new",
                      "drop /h/a"};
  ScriptedService service(SocketIn(tree), [seen](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Greet(*peer, {"/h/old", "/h/other"})) {
      return false;
    }
    for (const std::string &expected : seen) {
      if (Described(peer->Next(3000)) != expected) {
        return false;
      }
      peer->Answer({});
    }
    return peer->Closed(3000);
  });
  {
    PinnedPlacesStore store = OpenAt(tree);
    store.AwaitSynced(Clock::now() + std::chrono::seconds(3));

    const auto pinned = store.Pin("/h/a");
    const auto unpinned = store.Unpin("/h/other");
    const auto followed = store.Follow("/h/old", "/h/new");
    const auto dropped = store.Drop("/h/a");

    Expect(pinned.has_value() && *pinned);
    Expect(unpinned.has_value() && *unpinned);
    Expect(followed.has_value() && *followed);
    Expect(dropped.has_value() && *dropped);
    Expect(store.Pinned() == Paths{"/h/new"});
    store.AwaitSynced(Clock::now() + std::chrono::seconds(3));
    Expect(store.Synced());
  }
  Expect(service.Finished());
}

void TestARefusalIsFilesOwnRefusal() {
  const ScratchTree tree(Scratch());
  const CapturedError captured;
  PinnedPlacesStore store = OpenAt(tree);

  const auto invalid = store.Pin("not a path");
  Expect(!invalid.has_value() && invalid.error() == PinRefusal::kInvalidPath);
  for (int each = 0; each < 16; ++each) {
    Expect(store.Pin("/h/f" + std::to_string(each)).has_value());
  }
  const auto full = store.Pin("/h/more");

  Expect(!full.has_value() && full.error() == PinRefusal::kFull);
  Expect(store.Pinned().size() == 16);
}

void TestTheListAndAnotherClientsChangeReachTheListener() {
  const ScratchTree tree(Scratch());
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !Greet(*peer, {"/h/a"})) {
      return false;
    }
    peer->Changed({"/h/a", "/h/b"});
    return peer->Closed(3000);
  });
  {
    PinnedPlacesStore store = OpenAt(tree);
    int heard = 0;
    store.OnChanged([&heard] { ++heard; });

    const auto deadline = Clock::now() + std::chrono::seconds(3);
    while (store.Pinned().size() < 2 && Clock::now() < deadline) {
      store.AwaitSynced(Clock::now() + std::chrono::milliseconds(20));
      store.Dispatch();
    }

    Expect(store.Pinned() == Paths({"/h/a", "/h/b"}));
    // The welcome's list, then the other client's change.
    Expect(heard == 2);
  }
  Expect(service.Finished());
}

void TestTheSyncedWaitEndsOnTheListAndTheDescriptorIsMade() {
  const ScratchTree tree(Scratch());
  // jscpd:ignore-start (a scripted service's script, as the config's own tests
  // have it)
  ScriptedService service(SocketIn(tree), [](int listener) {
    auto peer = AcceptWithin(listener, 3000);
    if (!peer.has_value() || !peer->Next(3000).has_value()) {
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    peer->Welcome({"/h/a"});
    return peer->Closed(3000);
  });
  // jscpd:ignore-end
  {
    PinnedPlacesStore store = OpenAt(tree);
    const Clock::time_point start = Clock::now();
    Expect(!store.Synced());
    Expect(store.EventFd() >= 0);

    store.AwaitSynced(start + std::chrono::seconds(3));

    Expect(store.Synced());
    Expect(Clock::now() - start < std::chrono::milliseconds(1500));
    Expect(store.Pinned() == Paths{"/h/a"});
  }
  Expect(service.Finished());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEachOfTheFourRequestsReachesTheService();
  TestARefusalIsFilesOwnRefusal();
  TestTheListAndAnotherClientsChangeReachTheListener();
  TestTheSyncedWaitEndsOnTheListAndTheDescriptorIsMade();
  return check_status();
}
