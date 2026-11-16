// Covers: display-core R46
//
// The input events are plain values that a variant can hold and tell apart.
#include "core/input_events.h"

#include <variant>

#include "../../../support/check.h"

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
  const InputEvent press = KeyPress{"a", 0x61};
  const InputEvent back = KeyPress{"", solibre::display::kKeysymBackSpace};
  const InputEvent release = KeyRelease{0x61};
  CHECK(std::get<KeyPress>(press).text == "a");
  CHECK(std::get<KeyPress>(press).keysym == 0x61);
  CHECK(std::get<KeyPress>(back).keysym == 0xFF08);
  CHECK(std::get<KeyRelease>(release).keysym == 0x61);
}

void TestPointerEventsKeepTheirCoordinates() {
  const InputEvent motion = PointerMotion{1.5, -2};
  const InputEvent absolute = PointerAbsolute{0.25, 0.75};
  CHECK(std::get<PointerMotion>(motion).dx == 1.5);
  CHECK(std::get<PointerMotion>(motion).dy == -2);
  CHECK(std::get<PointerAbsolute>(absolute).x == 0.25);
  CHECK(std::get<PointerAbsolute>(absolute).y == 0.75);
}

void TestAButtonEventKeepsWhichButtonAndItsState() {
  const InputEvent button = PointerButton{Button::kMiddle, true};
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
  TestPointerEventsKeepTheirCoordinates();
  TestAButtonEventKeepsWhichButtonAndItsState();
  TestTheKindsAreDistinct();
  return check_status();
}
