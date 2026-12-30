// Covers: display-core R46; toolkit-demo R36
//
// The input events are plain values that a variant can hold and tell apart.
#include "core/input_events.h"

#include <variant>

#include "../../../../../../tests/support/check.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Button;
using solibre::display::InputEvent;
using solibre::display::KeyPress;
using solibre::display::KeyRelease;
using solibre::display::PointerAbsolute;
using solibre::display::PointerButton;
using solibre::display::PointerMotion;

void TestAKeyPressAndAReleaseKeepTheirKeysym() {
  const InputEvent press = KeyPress{.text = "a", .keysym = 0x61};
  const InputEvent back =
      KeyPress{.text = "", .keysym = solibre::display::kKeysymBackSpace};
  const InputEvent release = KeyRelease{.keysym = 0x61};
  CHECK(std::get<KeyPress>(press).text == "a");
  CHECK(std::get<KeyPress>(press).keysym == 0x61);
  CHECK(std::get<KeyPress>(back).keysym == 0xFF08);
  CHECK(std::get<KeyRelease>(release).keysym == 0x61);
}

// Covers: toolkit-demo R36: the key's evdev code and whether it repeats.
// Covers: toolkit-demo R37: a scroll's source, its amounts and a finger's lift.
void TestAScrollKeepsItsSourceItsAmountsAndWhetherItStops() {
  const InputEvent wheel =
      solibre::display::Scroll{.source = solibre::display::ScrollSource::kWheel,
                               .dx = 3,
                               .dy = -120,
                               .stop = false};
  const auto &scroll = std::get<solibre::display::Scroll>(wheel);
  CHECK(scroll.source == solibre::display::ScrollSource::kWheel);
  CHECK(scroll.dx == 3);
  CHECK(scroll.dy == -120);
  CHECK(!scroll.stop);
  const solibre::display::Scroll lifted{};
  CHECK(lifted.source == solibre::display::ScrollSource::kWheel);
  CHECK(lifted.dx == 0);
  CHECK(lifted.dy == 0);
  CHECK(!lifted.stop);
}

void TestAKeyKeepsItsKeycodeAndWhetherItRepeats() {
  const InputEvent press =
      KeyPress{.text = "a", .keysym = 0x61, .keycode = 30, .repeats = true};
  const InputEvent release = KeyRelease{.keysym = 0x61, .keycode = 30};
  CHECK(std::get<KeyPress>(press).keycode == 30);
  CHECK(std::get<KeyPress>(press).repeats);
  CHECK(!std::get<KeyPress>(InputEvent{KeyPress{"a", 0x61}}).repeats);
  CHECK(std::get<KeyRelease>(release).keycode == 30);
}

void TestPointerEventsKeepTheirCoordinates() {
  const InputEvent motion = PointerMotion{.dx = 1.5, .dy = -2};
  const InputEvent absolute = PointerAbsolute{.x = 0.25, .y = 0.75};
  CHECK(std::get<PointerMotion>(motion).dx == 1.5);
  CHECK(std::get<PointerMotion>(motion).dy == -2);
  CHECK(std::get<PointerAbsolute>(absolute).x == 0.25);
  CHECK(std::get<PointerAbsolute>(absolute).y == 0.75);
}

void TestAButtonEventKeepsWhichButtonAndItsState() {
  const InputEvent button =
      PointerButton{.button = Button::kMiddle, .pressed = true};
  CHECK(std::get<PointerButton>(button).button == Button::kMiddle);
  CHECK(std::get<PointerButton>(button).pressed);
}

void TestTheKindsAreDistinct() {
  const InputEvent release = KeyRelease{};
  CHECK(std::holds_alternative<KeyRelease>(release));
  CHECK(!std::holds_alternative<KeyPress>(release));
  CHECK(InputEvent{}.index() == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAKeyPressAndAReleaseKeepTheirKeysym();
  TestAKeyKeepsItsKeycodeAndWhetherItRepeats();
  TestAScrollKeepsItsSourceItsAmountsAndWhetherItStops();
  TestPointerEventsKeepTheirCoordinates();
  TestAButtonEventKeepsWhichButtonAndItsState();
  TestTheKindsAreDistinct();
  return check_status();
}
