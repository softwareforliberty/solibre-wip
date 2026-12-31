// Covers: steadier-speed-checks R19
//
// The settle pings held for an app: answered oldest first, only once taken,
// at most 16 of them with the settles past that covered by the newest, and
// none after the app is gone.
#include "core/settle_pings.h"

#include <cstdint>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// The numbers are serials.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::SettlePings;
using solibre::testing::Expect;
constexpr auto kNone = SettlePings::Answered::kNone;
constexpr auto kOrphan = SettlePings::Answered::kOrphan;
constexpr auto kSettle = SettlePings::Answered::kSettle;

void TestTheOldestTakenPingIsAnsweredFirst() {
  SettlePings pings;
  pings.Add(3, true);
  pings.Add(5, true);
  Expect(pings.Answer(3).kind == kSettle);
  Expect(pings.Answer(5).kind == kSettle);
  Expect(pings.Answer(5).kind == kNone);
}

void TestOnlyATakenPingIsAnswered() {
  SettlePings pings;
  pings.Add(3, false);
  Expect(pings.Answer(3).kind == kNone);
  pings.Taken(3);
  Expect(pings.Answer(3).kind == kSettle);
}

void TestALaterSerialDoesNotAnswerTheOldest() {
  SettlePings pings;
  pings.Add(3, true);
  pings.Add(5, true);
  Expect(pings.Answer(5).kind == kNone);
  Expect(pings.Answer(3).kind == kSettle);
  Expect(pings.Answer(5).kind == kSettle);
}

void TestClearLeavesNone() {
  SettlePings pings;
  pings.Add(3, true);
  pings.Add(5, true);
  pings.Clear();
  Expect(pings.Answer(3).kind == kNone);
  Expect(pings.Answer(5).kind == kNone);
}

void TestAnOrphanedPingIsAnsweredInOrderAsAnOrphan() {
  SettlePings pings;
  pings.Add(3, true);
  pings.Orphan();
  pings.Add(5, true);
  Expect(pings.Answer(5).kind == kNone);
  Expect(pings.Answer(3).kind == kOrphan);
  Expect(pings.Answer(5).kind == kSettle);
}

void TestAnOrphanedPingCoversTheNewCoresSettles() {
  SettlePings pings;
  pings.Add(3, true);
  pings.Orphan();
  pings.Cover();
  const SettlePings::Result answered = pings.Answer(3);
  Expect(answered.kind == kSettle);
  Expect(answered.covered == 1);
}

void TestAPingCoversOneSettleUnlessMoreAreCoveredByIt() {
  SettlePings pings;
  pings.Add(3, true);
  pings.Add(5, true);
  pings.Cover();
  pings.Cover();
  Expect(pings.Answer(3).covered == 1);
  Expect(pings.Answer(5).covered == 3);
}

void TestTheSetIsFullAtSixteenPingsAndFreeAgainWhenOneIsAnswered() {
  SettlePings pings;
  for (std::uint32_t serial = 0; serial < 15; ++serial) {
    pings.Add(serial, true);
  }
  Expect(!pings.Full());
  pings.Add(15, true);
  Expect(pings.Full());
  Expect(pings.Answer(0).kind == kSettle);
  Expect(!pings.Full());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheOldestTakenPingIsAnsweredFirst();
  TestOnlyATakenPingIsAnswered();
  TestALaterSerialDoesNotAnswerTheOldest();
  TestClearLeavesNone();
  TestAnOrphanedPingIsAnsweredInOrderAsAnOrphan();
  TestAnOrphanedPingCoversTheNewCoresSettles();
  TestAPingCoversOneSettleUnlessMoreAreCoveredByIt();
  TestTheSetIsFullAtSixteenPingsAndFreeAgainWhenOneIsAnswered();
  return check_status();
}
