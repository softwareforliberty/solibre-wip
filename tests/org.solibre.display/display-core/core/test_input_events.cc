// Covers: display-core R15, R23
//
// The input events are plain values that a variant can hold and tell apart.
#include "core/input_events.h"

#include <variant>

#include "../../../support/check.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::InputEvent;
using solibre::display::KeyPress;
using solibre::display::KeyRelease;
using solibre::display::PointerAbsolute;
using solibre::display::PointerButton;
using solibre::display::PointerMotion;

void TestAKeyPressKeepsItsTextAndWhetherItIsBackspace() {
  const InputEvent press = KeyPress{"a", false};
  const InputEvent back = KeyPress{"", true};
  CHECK(std::get<KeyPress>(press).text == "a");
  CHECK(!std::get<KeyPress>(press).backspace);
  CHECK(std::get<KeyPress>(back).backspace);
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
  const InputEvent button = PointerButton{true, true};
  CHECK(std::get<PointerButton>(button).left);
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
  TestAKeyPressKeepsItsTextAndWhetherItIsBackspace();
  TestPointerEventsKeepTheirCoordinates();
  TestAButtonEventKeepsWhichButtonAndItsState();
  TestTheKindsAreDistinct();
  return check_status();
}
