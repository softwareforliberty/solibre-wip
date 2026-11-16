// Covers: display-core R17; scene-workers R59
//
// The role lists: one name for each enum value, in the spec's order.
#include "drawing/roles.h"

#include <array>
#include <cstddef>
#include <string_view>
#include <utility>

#include "../../support/check.h"

namespace {

using solibre::display::ColourRole;
using solibre::display::FontRole;
using solibre::display::IndexOf;
using solibre::display::kColourRoleNames;
using solibre::display::kFontRoleNames;
using solibre::display::kRadiusRoleNames;
using solibre::display::kSpacingRoleNames;
using solibre::display::RadiusRole;
using solibre::display::SpacingRole;

void TestEachEnumValueIndexesItsName() {
  CHECK(kColourRoleNames.at(IndexOf(ColourRole::kDesktopBackground)) ==
        "desktop.background");
  CHECK(kColourRoleNames.at(IndexOf(ColourRole::kButtonFillPressed)) ==
        "button.fill.pressed");
  CHECK(kColourRoleNames.at(IndexOf(ColourRole::kCursorBorder)) ==
        "cursor.border");
  CHECK(kRadiusRoleNames.at(IndexOf(RadiusRole::kFieldRadius)) ==
        "field.radius");
  CHECK(kRadiusRoleNames.at(IndexOf(RadiusRole::kButtonRadius)) ==
        "button.radius");
  CHECK(kSpacingRoleNames.at(IndexOf(SpacingRole::kCardGap)) == "card.gap");
  CHECK(kFontRoleNames.at(IndexOf(FontRole::kTitle)) == "font.title");
  CHECK(kFontRoleNames.at(IndexOf(FontRole::kBody)) == "font.body");
}

void TestTheDecorationRolesFollowTheSceneRolesInTheSpecsOrder() {
  const std::array<std::pair<ColourRole, std::string_view>, 9> wanted = {{
      {ColourRole::kWindowBackground, "window.background"},
      {ColourRole::kWindowTitleFill, "window.title.fill"},
      {ColourRole::kWindowTitleFillInactive, "window.title.fill.inactive"},
      {ColourRole::kWindowTitleFillUnresponsive,
       "window.title.fill.unresponsive"},
      {ColourRole::kWindowTitleText, "window.title.text"},
      {ColourRole::kWindowCloseFill, "window.close.fill"},
      {ColourRole::kWindowCloseFillHover, "window.close.fill.hover"},
      {ColourRole::kWindowBorder, "window.border"},
      {ColourRole::kWindowUnresponsiveOverlay, "window.unresponsive.overlay"},
  }};
  std::size_t index = IndexOf(ColourRole::kCursorBorder);
  for (const auto &[role, name] : wanted) {
    CHECK(IndexOf(role) == ++index);
    CHECK(kColourRoleNames.at(IndexOf(role)) == name);
  }
  CHECK(kFontRoleNames.at(IndexOf(FontRole::kWindowTitle)) ==
        "font.window.title");
}

void TestTheListsHoldEveryRoleOfTheScene() {
  CHECK(kColourRoleNames.size() == 23);
  CHECK(kRadiusRoleNames.size() == 3);
  CHECK(kSpacingRoleNames.size() == 2);
  CHECK(kFontRoleNames.size() == 3);
  CHECK(IndexOf(ColourRole::kWindowUnresponsiveOverlay) ==
        kColourRoleNames.size() - 1);
}

}  // namespace

int main() {
  TestEachEnumValueIndexesItsName();
  TestTheDecorationRolesFollowTheSceneRolesInTheSpecsOrder();
  TestTheListsHoldEveryRoleOfTheScene();
  return check_status();
}
