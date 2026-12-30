// Covers: toolkit-demo R36
//
// Key repeat: a key the keymap marks as repeating, held 500 ms, repeats every
// 33 ms until its release, another key's press or the loss of keyboard focus.
#include "core/key_repeat.h"

#include <cstdint>
#include <optional>

#include "../../../../../../tests/support/check.h"
#include "core/input_events.h"

// The numbers are the keys' codes and the times of the cases.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::KeyPress;
using solibre::display::KeyRepeat;

constexpr std::uint32_t kA = 30;
constexpr std::uint32_t kB = 48;

KeyPress Press(std::uint32_t keycode, bool repeats) {
  return KeyPress{
      .text = "x", .keysym = 0x78, .keycode = keycode, .repeats = repeats};
}

void TestAKeyHeldFiveHundredMillisecondsRepeatsEveryThirtyThree() {
  KeyRepeat repeat;
  repeat.Press(kA, true, Press(kA, true), 1000);
  CHECK(repeat.Deadline() == std::optional<KeyRepeat::Millis>(1500));
  CHECK(!repeat.OnTime(1499).has_value());
  const auto first = repeat.OnTime(1500);
  CHECK(first.has_value());
  const KeyPress sent = first.value_or(KeyPress{});
  CHECK(sent.text == "x");
  CHECK(sent.keysym == 0x78);
  CHECK(sent.keycode == kA);
}

void TestEachRepeatIsThirtyThreeMillisecondsAfterTheOneBefore() {
  KeyRepeat repeat;
  repeat.Press(kA, true, Press(kA, true), 1000);
  CHECK(repeat.OnTime(1500).has_value());
  CHECK(repeat.Deadline() == std::optional<KeyRepeat::Millis>(1533));
  CHECK(!repeat.OnTime(1532).has_value());
  CHECK(repeat.OnTime(1533).has_value());
  CHECK(repeat.Deadline() == std::optional<KeyRepeat::Millis>(1566));
}

void TestARepeatThatIsLateIsNotFollowedByABurst() {
  KeyRepeat repeat;
  repeat.Press(kA, true, Press(kA, true), 0);
  CHECK(repeat.OnTime(700).has_value());
  CHECK(repeat.Deadline() == std::optional<KeyRepeat::Millis>(733));
  CHECK(!repeat.OnTime(700).has_value());
}

void TestARepeatLessThanAnIntervalLateKeepsItsPlaceInTheBeat() {
  KeyRepeat repeat;
  repeat.Press(kA, true, Press(kA, true), 1000);
  CHECK(repeat.OnTime(1510).has_value());
  CHECK(repeat.Deadline() == std::optional<KeyRepeat::Millis>(1533));
}

void TestARepeatExactlyAnIntervalLateIsNextAnIntervalAfterItsTime() {
  KeyRepeat repeat;
  repeat.Press(kA, true, Press(kA, true), 1000);
  CHECK(repeat.OnTime(1533).has_value());
  CHECK(repeat.Deadline() == std::optional<KeyRepeat::Millis>(1566));
}

void TestAKeyTheKeymapDoesNotRepeatNeverRepeats() {
  KeyRepeat repeat;
  repeat.Press(kA, false, Press(kA, false), 0);
  CHECK(!repeat.Deadline().has_value());
  CHECK(!repeat.OnTime(5000).has_value());
}

void TestTheReleaseOfTheKeyStopsItsRepeat() {
  KeyRepeat repeat;
  repeat.Press(kA, true, Press(kA, true), 0);
  repeat.Release(kB);
  CHECK(repeat.Deadline().has_value());
  repeat.Release(kA);
  CHECK(!repeat.Deadline().has_value());
  CHECK(!repeat.OnTime(5000).has_value());
}

void TestAnotherKeysPressStopsItAndTheNewKeyRepeatsInsteadIfItShould() {
  KeyRepeat repeat;
  repeat.Press(kA, true, Press(kA, true), 0);
  CHECK(repeat.OnTime(500).has_value());
  repeat.Press(kB, false, Press(kB, false), 520);
  CHECK(!repeat.Deadline().has_value());
  repeat.Press(kA, true, Press(kA, true), 600);
  repeat.Press(kB, true, Press(kB, true), 700);
  CHECK(repeat.Deadline() == std::optional<KeyRepeat::Millis>(1200));
  const auto again = repeat.OnTime(1200);
  CHECK(again.has_value());
  CHECK(again.value_or(KeyPress{}).keycode == kB);
}

void TestLosingKeyboardFocusStopsTheRepeat() {
  KeyRepeat repeat;
  repeat.Press(kA, true, Press(kA, true), 0);
  repeat.FocusLost();
  CHECK(!repeat.Deadline().has_value());
  CHECK(!repeat.OnTime(5000).has_value());
  // Nothing was held, so there is nothing to lose.
  repeat.FocusLost();
  CHECK(!repeat.Deadline().has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAKeyHeldFiveHundredMillisecondsRepeatsEveryThirtyThree();
  TestEachRepeatIsThirtyThreeMillisecondsAfterTheOneBefore();
  TestARepeatThatIsLateIsNotFollowedByABurst();
  TestARepeatLessThanAnIntervalLateKeepsItsPlaceInTheBeat();
  TestARepeatExactlyAnIntervalLateIsNextAnIntervalAfterItsTime();
  TestAKeyTheKeymapDoesNotRepeatNeverRepeats();
  TestTheReleaseOfTheKeyStopsItsRepeat();
  TestAnotherKeysPressStopsItAndTheNewKeyRepeatsInsteadIfItShould();
  TestLosingKeyboardFocusStopsTheRepeat();
  return check_status();
}
