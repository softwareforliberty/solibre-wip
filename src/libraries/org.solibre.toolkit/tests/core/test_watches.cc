// Covers: toolkit-parts R17, Q4
//
// The set of watched descriptors: what it refuses, the descriptors it asks the
// platform to wait on, and the handlers it runs, once in a turn for each ready
// descriptor, as the turn's event loop does.
#include "core/watches.h"

#include <cstddef>
#include <functional>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "solibre/toolkit/error.h"

// The numbers are descriptors and the limit.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::detail::Watches;

void TestADescriptorThatIsNotOpenOrIsWatchedAlreadyIsRefused() {
  Watches watches;
  Expect(watches.Add(-1, [] {}).error() == Error::kOutOfRange);
  Expect(watches.Add(5, [] {}).has_value());
  Expect(watches.Add(5, [] {}).error() == Error::kOutOfRange);
  Expect(watches.Descriptors() == std::vector<int>{5});
}

void TestA65thWatchIsRefusedAndARemovedOnesRoomIsGivenBack() {
  Watches watches;
  std::vector<Watches::Id> ids;
  for (int fd = 0; fd < 64; ++fd) {
    const auto added = watches.Add(fd, [] {});
    Expect(added.has_value());
    ids.push_back(*added);
  }
  Expect(watches.Add(64, [] {}).error() == Error::kLimit);
  watches.Remove(ids.at(10));
  Expect(watches.Add(64, [] {}).has_value());
  // The refused descriptor was never watched.
  Expect(watches.Descriptors().size() == 64);
}

void TestEachReadyDescriptorRunsItsHandlerOnceWhateverTheListHolds() {
  Watches watches;
  int five = 0;
  int six = 0;
  Expect(watches.Add(5, [&] { ++five; }).has_value());
  Expect(watches.Add(6, [&] { ++six; }).has_value());
  watches.Run({5, 5, 9});
  Expect(five == 1 && six == 0);
  watches.Run({6, 5});
  Expect(five == 2 && six == 1);
  watches.Run({});
  Expect(five == 2 && six == 1);
}

void TestARemovedWatchRunsNoMore() {
  Watches watches;
  int runs = 0;
  const auto id = watches.Add(5, [&] { ++runs; });
  Expect(id.has_value());
  watches.Remove(*id);
  watches.Remove(*id);
  watches.Run({5});
  Expect(runs == 0);
  Expect(watches.Descriptors().empty());
}

void TestAHandlerMayRemoveItsOwnWatchOrOneNotYetRun() {
  Watches watches;
  int first = 0;
  int second = 0;
  Watches::Id second_id = 0;
  const auto first_id = watches.Add(5, [&] {
    ++first;
    watches.Remove(second_id);
  });
  const auto second_added = watches.Add(6, [&] { ++second; });
  Expect(first_id.has_value() && second_added.has_value());
  second_id = *second_added;
  watches.Run({5, 6});
  // The second was gone before its turn came.
  Expect(first == 1 && second == 0);

  Watches own;
  int runs = 0;
  Watches::Id id = 0;
  const auto added = own.Add(7, [&] {
    ++runs;
    own.Remove(id);
  });
  Expect(added.has_value());
  id = *added;
  own.Run({7});
  own.Run({7});
  Expect(runs == 1);
}

void TestAWatchAddedByAHandlerWaitsForTheNextTurn() {
  Watches watches;
  int late = 0;
  int runs = 0;
  Expect(watches
             .Add(5,
                  [&] {
                    ++runs;
                    if (runs == 1) {
                      Expect(watches.Add(6, [&] { ++late; }).has_value());
                    }
                  })
             .has_value());
  watches.Run({5, 6});
  Expect(runs == 1 && late == 0);
  watches.Run({6});
  Expect(late == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestADescriptorThatIsNotOpenOrIsWatchedAlreadyIsRefused();
  TestA65thWatchIsRefusedAndARemovedOnesRoomIsGivenBack();
  TestEachReadyDescriptorRunsItsHandlerOnceWhateverTheListHolds();
  TestARemovedWatchRunsNoMore();
  TestAHandlerMayRemoveItsOwnWatchOrOneNotYetRun();
  TestAWatchAddedByAHandlerWaitsForTheNextTurn();
  return check_status();
}
