// Covers: toolkit-demo R46, R48, R49; steadier-speed-checks R19
//
// The not-responding watch: a ping is due after an event that sent the app a
// message, goes at once while none is outstanding, and one unanswered for 5
// seconds from when it was sent or kept marks the app, with no timer while
// the app is idle.
#include "core/ping.h"

#include <cstdint>
#include <optional>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// The numbers are times in microseconds and serials.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::PingWatch;
using solibre::testing::Expect;

constexpr std::int64_t kSecond = 1000000;

// A watch with ping 0 sent at 1 second and taken.
PingWatch Pinged() {
  PingWatch watch;
  Expect(watch.AfterEvent(kSecond, true) == std::optional<std::uint32_t>(0));
  watch.Taken(0);
  return watch;
}

void TestAnEventThatSentNothingMakesNoPingAndNoTimer() {
  PingWatch watch;
  Expect(!watch.AfterEvent(kSecond, false).has_value());
  Expect(!watch.Deadline().has_value());
  Expect(!watch.OnTime(100 * kSecond));
  Expect(!watch.NotResponding());
}

void TestAnEventThatSentTheAppAMessageGivesAPingAtOnce() {
  PingWatch watch;
  Expect(watch.AfterEvent(kSecond, true) == std::optional<std::uint32_t>(0));
  Expect(watch.Deadline() == std::optional<std::int64_t>(6 * kSecond));
}

void TestWhileOneIsOutstandingLaterEventsLeaveOneDue() {
  PingWatch watch = Pinged();
  Expect(!watch.AfterEvent(2 * kSecond, true).has_value());
  Expect(!watch.AfterEvent(3 * kSecond, true).has_value());
  Expect(!watch.AfterEvent(4 * kSecond, false).has_value());
  // The deadline is still the first ping's.
  Expect(watch.Deadline() == std::optional<std::int64_t>(6 * kSecond));

  const auto result = watch.Pong(0, 5 * kSecond);
  Expect(result.has_value());
  Expect(!result->ends_not_responding);
  // One due ping stood for both events, and is outstanding from now.
  Expect(result->ping == std::optional<std::uint32_t>(1));
  Expect(watch.Deadline() == std::optional<std::int64_t>(10 * kSecond));
}

void TestAPongWithNothingDueLeavesNoPingAndNoTimer() {
  PingWatch watch = Pinged();
  const auto result = watch.Pong(0, 2 * kSecond);
  Expect(result.has_value());
  Expect(!result->ping.has_value());
  Expect(!watch.Deadline().has_value());
  Expect(!watch.AfterEvent(3 * kSecond, false).has_value());
}

void TestAPingNotAnsweredInFiveSecondsMarksTheApp() {
  PingWatch watch = Pinged();
  Expect(!watch.OnTime((6 * kSecond) - 1));
  Expect(!watch.NotResponding());
  Expect(watch.OnTime(6 * kSecond));
  Expect(watch.NotResponding());
  // Said once, and no timer after.
  Expect(!watch.OnTime(7 * kSecond));
  Expect(!watch.Deadline().has_value());
}

void TestAKeptPingIsOutstandingFromWhenItWasKept() {
  PingWatch watch;
  Expect(watch.AfterEvent(kSecond, true) == std::optional<std::uint32_t>(0));
  // The connection never takes it: the app is marked 5 seconds after the ping
  // was kept, all the same.
  Expect(watch.Deadline() == std::optional<std::int64_t>(6 * kSecond));
  Expect(watch.OnTime(6 * kSecond));
  Expect(watch.NotResponding());
  // A late take of it changes nothing.
  watch.Taken(0);
  Expect(watch.NotResponding());
}

void TestThePongOfAMarkedAppEndsItAndGivesTheDuePing() {
  PingWatch watch = Pinged();
  Expect(!watch.AfterEvent(2 * kSecond, true).has_value());
  Expect(watch.OnTime(6 * kSecond));

  const auto result = watch.Pong(0, 20 * kSecond);
  Expect(result.has_value());
  Expect(result->ends_not_responding);
  Expect(result->ping == std::optional<std::uint32_t>(1));
  Expect(!watch.NotResponding());
  Expect(watch.Deadline() == std::optional<std::int64_t>(25 * kSecond));
}

void TestAPongOfNoOutstandingPingIsAProtocolError() {
  PingWatch watch;
  const auto none = watch.Pong(0, kSecond);
  Expect(!none.has_value());
  Expect(!none.error().empty());

  PingWatch other = Pinged();
  Expect(!other.Pong(7, 2 * kSecond).has_value());
  // The wrong pong leaves the ping outstanding.
  Expect(other.Deadline().has_value());
  Expect(other.Pong(0, 2 * kSecond).has_value());
  // Answered once only.
  Expect(!other.Pong(0, 3 * kSecond).has_value());
}

void TestAPongOfAPingTheConnectionHasNotTakenIsAProtocolError() {
  PingWatch watch;
  Expect(watch.AfterEvent(kSecond, true) == std::optional<std::uint32_t>(0));
  Expect(!watch.Pong(0, 2 * kSecond).has_value());
  watch.Taken(0);
  Expect(watch.Pong(0, 2 * kSecond).has_value());
}

void TestSerialsCountUpFromZero() {
  PingWatch watch;
  Expect(watch.AfterEvent(kSecond, true) == std::optional<std::uint32_t>(0));
  watch.Taken(0);
  Expect(watch.Pong(0, kSecond).has_value());
  Expect(watch.AfterEvent(2 * kSecond, true) ==
         std::optional<std::uint32_t>(1));
  watch.Taken(1);
  Expect(watch.Pong(1, 2 * kSecond).has_value());
  Expect(watch.AfterEvent(3 * kSecond, true) ==
         std::optional<std::uint32_t>(2));
}

void TestATakenSerialIsNeverTheWatchsNext() {
  PingWatch watch;
  Expect(watch.TakeSerial() == 0);
  Expect(watch.TakeSerial() == 1);
  Expect(watch.AfterEvent(kSecond, true) == std::optional<std::uint32_t>(2));
  Expect(watch.Awaits(2));
  Expect(!watch.Awaits(0));
  Expect(!watch.Awaits(1));
}

void TestTakingASerialLeavesTheWatchAsItWas() {
  PingWatch watch = Pinged();
  Expect(watch.TakeSerial() == 1);
  Expect(watch.Deadline() == std::optional<std::int64_t>(6 * kSecond));
  Expect(watch.Awaits(0));
  Expect(!watch.NotResponding());
  const auto result = watch.Pong(0, 2 * kSecond);
  Expect(result.has_value());
  Expect(!result->ping.has_value());
  Expect(!watch.Awaits(0));
}

void TestOnceTheAppIsGoneThereIsNoPingNoMarkAndNoTimer() {
  PingWatch watch = Pinged();
  Expect(!watch.AfterEvent(2 * kSecond, true).has_value());
  watch.AppGone();

  Expect(!watch.Deadline().has_value());
  Expect(!watch.OnTime(100 * kSecond));
  Expect(!watch.NotResponding());
  Expect(!watch.AfterEvent(101 * kSecond, true).has_value());
  Expect(!watch.Pong(0, 102 * kSecond).has_value());
}

void TestAMarkedAppThatIsGoneIsNoLongerMarked() {
  PingWatch watch = Pinged();
  Expect(watch.OnTime(6 * kSecond));
  watch.AppGone();
  Expect(!watch.NotResponding());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnEventThatSentNothingMakesNoPingAndNoTimer();
  TestAnEventThatSentTheAppAMessageGivesAPingAtOnce();
  TestWhileOneIsOutstandingLaterEventsLeaveOneDue();
  TestAPongWithNothingDueLeavesNoPingAndNoTimer();
  TestAPingNotAnsweredInFiveSecondsMarksTheApp();
  TestAKeptPingIsOutstandingFromWhenItWasKept();
  TestThePongOfAMarkedAppEndsItAndGivesTheDuePing();
  TestAPongOfNoOutstandingPingIsAProtocolError();
  TestAPongOfAPingTheConnectionHasNotTakenIsAProtocolError();
  TestSerialsCountUpFromZero();
  TestATakenSerialIsNeverTheWatchsNext();
  TestTakingASerialLeavesTheWatchAsItWas();
  TestOnceTheAppIsGoneThereIsNoPingNoMarkAndNoTimer();
  TestAMarkedAppThatIsGoneIsNoLongerMarked();
  return check_status();
}
