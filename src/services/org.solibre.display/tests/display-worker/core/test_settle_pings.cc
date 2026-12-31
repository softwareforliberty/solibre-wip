// Covers: steadier-speed-checks R19
//
// The settle pings held for an app: answered oldest first, only once taken,
// and none after the app is gone.
#include "core/settle_pings.h"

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
  Expect(pings.Answer(3) == kSettle);
  Expect(pings.Answer(5) == kSettle);
  Expect(pings.Answer(5) == kNone);
}

void TestOnlyATakenPingIsAnswered() {
  SettlePings pings;
  pings.Add(3, false);
  Expect(pings.Answer(3) == kNone);
  pings.Taken(3);
  Expect(pings.Answer(3) == kSettle);
}

void TestALaterSerialDoesNotAnswerTheOldest() {
  SettlePings pings;
  pings.Add(3, true);
  pings.Add(5, true);
  Expect(pings.Answer(5) == kNone);
  Expect(pings.Answer(3) == kSettle);
  Expect(pings.Answer(5) == kSettle);
}

void TestClearLeavesNone() {
  SettlePings pings;
  pings.Add(3, true);
  pings.Add(5, true);
  pings.Clear();
  Expect(pings.Answer(3) == kNone);
  Expect(pings.Answer(5) == kNone);
}

void TestAnOrphanedPingIsAnsweredInOrderAsAnOrphan() {
  SettlePings pings;
  pings.Add(3, true);
  pings.Orphan();
  pings.Add(5, true);
  Expect(pings.Answer(5) == kNone);
  Expect(pings.Answer(3) == kOrphan);
  Expect(pings.Answer(5) == kSettle);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheOldestTakenPingIsAnsweredFirst();
  TestOnlyATakenPingIsAnswered();
  TestALaterSerialDoesNotAnswerTheOldest();
  TestClearLeavesNone();
  TestAnOrphanedPingIsAnsweredInOrderAsAnOrphan();
  return check_status();
}
