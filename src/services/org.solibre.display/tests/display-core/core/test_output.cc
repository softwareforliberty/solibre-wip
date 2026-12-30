// Covers: display-core R10, R11
//
// Which screen, connector and mode the core takes.
#include "core/output.h"

#include <array>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Choice;
using solibre::display::ChooseScreen;
using solibre::display::ConnectorInfo;
using solibre::display::ModeInfo;
using solibre::display::ScreenInfo;

ModeInfo Mode(int width, bool preferred = false) {
  return {.width = width, .height = width / 2, .preferred = preferred};
}

ScreenInfo Screen(bool master, std::vector<ConnectorInfo> connectors) {
  return {.holds_master = master, .connectors = std::move(connectors)};
}

ConnectorInfo Connected(std::vector<ModeInfo> modes) {
  return {.connected = true, .modes = std::move(modes)};
}

// What `ChooseScreen` chose, which a test has already seen is something.
Choice Chosen(std::span<const ScreenInfo> screens) {
  const std::optional<Choice> choice = ChooseScreen(screens);
  CHECK(choice.has_value());
  return choice.value_or(Choice{});
}

void TestNoScreenGivesNothing() { CHECK(!ChooseScreen({})); }

void TestTheFirstScreenThatHoldsMasterWins() {
  const std::array screens = {
      Screen(false, {Connected({Mode(800)})}),
      Screen(true, {Connected({Mode(1024)})}),
      Screen(true, {Connected({Mode(1280)})}),
  };
  CHECK(Chosen(screens).screen == 1);
}

void TestAScreenWithoutAConnectedConnectorWithAModeIsSkipped() {
  const std::array screens = {
      Screen(true, {}),
      Screen(true, {ConnectorInfo{.connected = false, .modes = {Mode(800)}}}),
      Screen(true, {Connected({})}),
      Screen(true, {Connected({Mode(1280)})}),
  };
  CHECK(Chosen(screens).screen == 3);
}

void TestNoUsableScreenGivesNothing() {
  const std::array screens = {
      Screen(false, {Connected({Mode(800)})}),
      Screen(true, {Connected({})}),
  };
  CHECK(!ChooseScreen(screens));
}

void TestItTakesThePreferredModeElseTheFirst() {
  const std::array preferred = {Screen(
      true, {Connected({Mode(800), Mode(1280, true), Mode(1024, true)})})};
  CHECK(Chosen(preferred).mode == 1);
  const std::array none = {Screen(true, {Connected({Mode(800), Mode(1280)})})};
  CHECK(Chosen(none).mode == 0);
}

void TestItTakesTheFirstUsableConnector() {
  const std::array screens = {Screen(
      true,
      {ConnectorInfo{.connected = false, .modes = {Mode(640)}}, Connected({}),
       Connected({Mode(800), Mode(1024, true)}), Connected({Mode(1280)})})};
  const Choice choice = Chosen(screens);
  CHECK(choice.connector == 2);
  CHECK(choice.mode == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestNoScreenGivesNothing();
  TestTheFirstScreenThatHoldsMasterWins();
  TestAScreenWithoutAConnectedConnectorWithAModeIsSkipped();
  TestNoUsableScreenGivesNothing();
  TestItTakesThePreferredModeElseTheFirst();
  TestItTakesTheFirstUsableConnector();
  return check_status();
}
