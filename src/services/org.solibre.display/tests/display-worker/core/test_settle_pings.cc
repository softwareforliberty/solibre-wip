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

void TestTheOldestTakenPingIsAnsweredFirst() {
  SettlePings pings;
  pings.Add(3, true);
  pings.Add(5, true);
  Expect(pings.Answer(3));
  Expect(pings.Answer(5));
  Expect(!pings.Answer(5));
}

void TestOnlyATakenPingIsAnswered() {
  SettlePings pings;
  pings.Add(3, false);
  Expect(!pings.Answer(3));
  pings.Taken(3);
  Expect(pings.Answer(3));
}

void TestALaterSerialDoesNotAnswerTheOldest() {
  SettlePings pings;
  pings.Add(3, true);
  pings.Add(5, true);
  Expect(!pings.Answer(5));
  Expect(pings.Answer(3));
  Expect(pings.Answer(5));
}

void TestClearLeavesNone() {
  SettlePings pings;
  pings.Add(3, true);
  pings.Add(5, true);
  pings.Clear();
  Expect(!pings.Answer(3));
  Expect(!pings.Answer(5));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheOldestTakenPingIsAnsweredFirst();
  TestOnlyATakenPingIsAnswered();
  TestALaterSerialDoesNotAnswerTheOldest();
  TestClearLeavesNone();
  return check_status();
}
