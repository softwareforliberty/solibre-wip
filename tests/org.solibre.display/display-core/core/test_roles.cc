// Covers: display-core R17
//
// The role lists: one name for each enum value, in the spec's order.
#include "core/roles.h"

#include <cstddef>

#include "../../../support/check.h"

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

void TestTheListsHoldEveryRoleOfTheScene() {
  CHECK(kColourRoleNames.size() == 14);
  CHECK(kRadiusRoleNames.size() == 3);
  CHECK(kSpacingRoleNames.size() == 2);
  CHECK(kFontRoleNames.size() == 2);
  CHECK(IndexOf(ColourRole::kCursorBorder) == kColourRoleNames.size() - 1);
}

}  // namespace

int main() {
  TestEachEnumValueIndexesItsName();
  TestTheListsHoldEveryRoleOfTheScene();
  return check_status();
}
