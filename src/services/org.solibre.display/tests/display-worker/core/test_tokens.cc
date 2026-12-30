// Covers: scene-workers R25; toolkit-demo R20, Tokens
//
// Resolving a property value ([Tokens]): a role, then a token, then a
// concrete value, then the fallback, for a colour, a radius and a font.
#include "core/tokens.h"
#include "scene/theme_fonts.h"

#include <string>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "drawing/colour.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "scene/values.h"

// The numbers are the sample theme's colours, radii and font ids.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Colour;
using solibre::display::ColourRole;
using solibre::display::ControlStates;
using solibre::display::LoadTheme;
using solibre::display::ResolveColour;
using solibre::display::ResolveDuration;
using solibre::display::ResolveFont;
using solibre::display::ResolveRadius;
using solibre::display::ResolveSpacing;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::scene::Quantity;
using solibre::display::testing::LightToken;
using solibre::display::testing::SampleColour;
using solibre::display::testing::SampleThemeText;
using solibre::testing::Expect;

constexpr Colour kClear{.red = 0, .green = 0, .blue = 0, .alpha = 0};

// The sample theme (colour tokens c0 to c22, radii big, mid and small, fonts
// body, title and window-title) with more roles and tokens added.
Theme Extended(const std::string &replace_from = "",
               const std::string &replace_to = "") {
  std::string text = SampleThemeText();
  if (!replace_from.empty()) {
    text.replace(text.find(replace_from), replace_from.size(), replace_to);
  }
  text += R"(radius "wide" 30
font "mono" bundle="org.example.fonts" file="m.ttf" size=10 weight=400
role "my.colour" "c5"
role "my.radius" "wide"
role "my.font" "mono"
role "c7" "c9"
role "big" "c3"
role "ghost" "nowhere"
)";
  const auto theme = LoadTheme(text);
  Expect(theme.has_value());
  return theme.value_or(Theme{});
}

void TestARoleNamesItsTokensColourInTheVariant() {
  const Theme theme = Extended();
  Expect(ResolveColour(theme, Variant::kLight, "card.fill") ==
         SampleColour(ColourRole::kCardFill, Variant::kLight));
  Expect(ResolveColour(theme, Variant::kDark, "card.fill") ==
         SampleColour(ColourRole::kCardFill, Variant::kDark));
  Expect(ResolveColour(theme, Variant::kLight, "my.colour") == LightToken(5));
}

void TestAColourTokenNamesItsColourInTheVariant() {
  const Theme theme = Extended();
  Expect(ResolveColour(theme, Variant::kLight, "c5") == LightToken(5));
  Expect(ResolveColour(theme, Variant::kDark, "c5") ==
         (Colour{.red = 115, .green = 125, .blue = 135, .alpha = 255}));
}

void TestAConcreteColourIsRead() {
  const Theme theme = Extended();
  Expect(ResolveColour(theme, Variant::kLight, "#102030") ==
         (Colour{.red = 16, .green = 32, .blue = 48, .alpha = 255}));
  Expect(ResolveColour(theme, Variant::kDark, "#10203040") ==
         (Colour{.red = 16, .green = 32, .blue = 48, .alpha = 64}));
  Expect(ResolveColour(theme, Variant::kLight, "#AABBCC") ==
         (Colour{.red = 170, .green = 187, .blue = 204, .alpha = 255}));
}

void TestAnythingElseIsATransparentColour() {
  const Theme theme = Extended();
  for (const char *value : {"", "nothing", "#12", "#1020304", "#gggggg", "c999",
                            "ghost", "my.radius", "my.font", " c5"}) {
    Expect(ResolveColour(theme, Variant::kLight, value) == kClear);
  }
}

void TestARoleIsFirstEvenWhenATokenHasItsName() {
  // The role `c7` names token c9, and a token c7 exists too.
  const Theme theme = Extended();
  Expect(ResolveColour(theme, Variant::kLight, "c7") == LightToken(9));
}

void TestARoleThatNamesATokenOfAnotherKindFallsToTheNextStep() {
  // The role `big` names the colour c3; `big` is also a radius token.
  const Theme theme = Extended();
  Expect(ResolveColour(theme, Variant::kLight, "big") == LightToken(3));
  Expect(ResolveRadius(theme, "big") == 12);
  // A role that names a radius is no colour, and no token named so either.
  Expect(ResolveColour(theme, Variant::kLight, "my.radius") == kClear);
}

void TestARoleThatNamesNoTokenFallsThrough() {
  const Theme theme = Extended();
  Expect(ResolveColour(theme, Variant::kLight, "ghost") == kClear);
  Expect(ResolveRadius(theme, "ghost") == 0);
  Expect(ResolveFont(theme, "ghost") == ResolveFont(theme, "font.body"));
}

void TestARadiusIsARoleATokenOrADecimal() {
  const Theme theme = Extended();
  Expect(ResolveRadius(theme, "card.radius") == 12);
  Expect(ResolveRadius(theme, "field.radius") == 6);
  Expect(ResolveRadius(theme, "my.radius") == 30);
  Expect(ResolveRadius(theme, "wide") == 30);
  Expect(ResolveRadius(theme, "small") == 8);
  Expect(ResolveRadius(theme, "7") == 7);
  Expect(ResolveRadius(theme, "8.5") == 8.5);
  Expect(ResolveRadius(theme, "12.25") == 12.25);
  Expect(ResolveRadius(theme, "1000") == 1000);
  Expect(ResolveRadius(theme, "0") == 0);
}

void TestAnythingElseIsARadiusOfNothing() {
  const Theme theme = Extended();
  for (const char *value :
       {"", "abc", "-1", "+1", "1000.5", "1001", ".5", "5.", "1e2", "1 ", " 1",
        "1.2.3", "99999999999999999999", "c5", "my.colour"}) {
    Expect(ResolveRadius(theme, value) == 0);
  }
}

void TestAFontIsARoleOrAnyFontTokenOfTheTheme() {
  // The tokens sorted by name are body, mono, title, window-title.
  const Theme theme = Extended();
  Expect(ResolveFont(theme, "font.body") == 0);
  Expect(ResolveFont(theme, "my.font") == 1);
  Expect(ResolveFont(theme, "font.title") == 2);
  Expect(ResolveFont(theme, "font.window.title") == 3);
  Expect(ResolveFont(theme, "mono") == 1);
  Expect(ResolveFont(theme, "window-title") == 3);
  Expect(ResolveFont(theme, "title") == 2);
}

void TestAnythingElseIsTheFontOfTheBodyRole() {
  const Theme sample = Extended();
  Expect(ResolveFont(sample, "") == 0);
  Expect(ResolveFont(sample, "nothing") == 0);
  Expect(ResolveFont(sample, "card.fill") == 0);
  Expect(ResolveFont(sample, "c5") == 0);
  // With the body role on another token, that is the fallback.
  const Theme remapped =
      Extended(R"(role "font.body" "body")", R"(role "font.body" "mono")");
  Expect(ResolveFont(remapped, "nothing") == 1);
  Expect(ResolveFont(remapped, "font.body") == 1);
  Expect(ResolveFont(remapped, "body") == 0);
}

constexpr ControlStates kNone{};

Colour Sample(ColourRole role, Variant variant = Variant::kLight) {
  return SampleColour(role, variant);
}

void TestAControlInNoStateResolvesItsRoleAlone() {
  const Theme theme = Extended();
  Expect(ResolveColour("button.fill", kNone, theme, Variant::kLight) ==
         Sample(ColourRole::kButtonFill));
  Expect(ResolveColour("button.fill", kNone, theme, Variant::kDark) ==
         Sample(ColourRole::kButtonFill, Variant::kDark));
}

void TestEachStateTakesItsRoleWhenTheThemeDefinesIt() {
  const Theme theme = Extended();
  Expect(
      ResolveColour("button.fill", {.hover = true}, theme, Variant::kLight) ==
      Sample(ColourRole::kButtonFillHover));
  Expect(
      ResolveColour("button.fill", {.pressed = true}, theme, Variant::kLight) ==
      Sample(ColourRole::kButtonFillPressed));
  Expect(ResolveColour("button.fill", {.disabled = true}, theme,
                       Variant::kLight) ==
         Sample(ColourRole::kButtonFillDisabled));
  Expect(
      ResolveColour("field.border", {.focus = true}, theme, Variant::kLight) ==
      Sample(ColourRole::kFieldBorderFocus));
}

// The sample theme with roles for a box: its fill and every state's, and a
// ghost role whose hover names no token.
Theme WithBoxRoles() {
  std::string text = SampleThemeText();
  text +=
      "role \"box.fill\" \"c1\"\nrole \"box.fill.disabled\" \"c2\"\n"
      "role \"box.fill.pressed\" \"c3\"\nrole \"box.fill.hover\" \"c4\"\n"
      "role \"box.fill.focus\" \"c5\"\n"
      "role \"ghost.fill\" \"c1\"\nrole \"ghost.fill.hover\" \"nowhere\"\n";
  const auto loaded = LoadTheme(text);
  Expect(loaded.has_value());
  return loaded.value_or(Theme{});
}

void TestTheFirstStateThatHoldsInTheOrderWins() {
  // Disabled, then pressed, then hover, then focus.
  const Theme theme = WithBoxRoles();
  const auto at = [&](ControlStates states) {
    return ResolveColour("box.fill", states, theme, Variant::kLight);
  };
  Expect(at({}) == LightToken(1));
  Expect(at({.focus = true}) == LightToken(5));
  Expect(at({.hover = true, .focus = true}) == LightToken(4));
  Expect(at({.pressed = true, .hover = true, .focus = true}) == LightToken(3));
  Expect(
      at({.disabled = true, .pressed = true, .hover = true, .focus = true}) ==
      LightToken(2));
  Expect(at({.disabled = true, .focus = true}) == LightToken(2));
}

void TestAStateTheThemeDoesNotDefineFallsToTheNextAndThenTheRole() {
  const Theme theme = Extended();
  // `card.fill` has no state roles at all.
  Expect(ResolveColour(
             "card.fill",
             {.disabled = true, .pressed = true, .hover = true, .focus = true},
             theme, Variant::kLight) == Sample(ColourRole::kCardFill));
  // `button.fill` has hover and pressed, and disabled, but no focus.
  Expect(ResolveColour("button.fill", {.focus = true}, theme,
                       Variant::kLight) == Sample(ColourRole::kButtonFill));
  // `field.border` has only focus: a hover is nothing.
  Expect(ResolveColour("field.border", {.hover = true}, theme,
                       Variant::kLight) == Sample(ColourRole::kFieldBorder));
}

void TestTheTokensStepsApplyToTheRoleFound() {
  const Theme theme = Extended();
  // A token's name, a concrete colour and anything else: no state role of
  // theirs, so each resolves as `ResolveColour` of the value does.
  Expect(ResolveColour("c5", {.hover = true}, theme, Variant::kLight) ==
         LightToken(5));
  Expect(ResolveColour("#102030", {.pressed = true}, theme, Variant::kLight) ==
         (Colour{.red = 16, .green = 32, .blue = 48, .alpha = 255}));
  Expect(ResolveColour("nothing", {.focus = true}, theme, Variant::kLight) ==
         kClear);
  // The role found is the state's, and the steps apply to it: a state role
  // naming no token gives a transparent colour, not its base role's.
  const Theme ghost = WithBoxRoles();
  Expect(ResolveColour("ghost.fill", {.hover = true}, ghost, Variant::kLight) ==
         kClear);
  Expect(ResolveColour("ghost.fill", {}, ghost, Variant::kLight) ==
         LightToken(1));
}

void TestASpacingIsARoleATokenOrANumber() {
  const Theme theme = Extended();
  Expect(ResolveSpacing(theme, Quantity{.name = "card.padding", .number = 0}) ==
         24);
  Expect(ResolveSpacing(
             theme, Quantity{.name = "scroll.bar.width", .number = 0}) == 12);
  Expect(ResolveSpacing(theme, Quantity{.name = "gap", .number = 0}) == 8);
  Expect(ResolveSpacing(theme, Quantity{.name = "", .number = 5}) == 5);
  Expect(ResolveSpacing(theme, Quantity{.name = "", .number = 0}) == 0);
  Expect(ResolveSpacing(theme, Quantity{.name = "", .number = 1000}) == 1000);
}

void TestASpacingThatNamesNothingOfItsKindIsZero() {
  const Theme theme = Extended();
  // Unknown, a colour role, a duration token and a radius token.
  Expect(ResolveSpacing(theme, Quantity{.name = "nothing", .number = 0}) == 0);
  Expect(ResolveSpacing(theme, Quantity{.name = "card.fill", .number = 0}) ==
         0);
  Expect(ResolveSpacing(theme, Quantity{.name = "quick", .number = 0}) == 0);
  Expect(ResolveSpacing(theme, Quantity{.name = "card.radius", .number = 0}) ==
         0);
  // A role naming a token of another kind falls to a token of the name.
  Expect(ResolveSpacing(theme, Quantity{.name = "big", .number = 0}) == 0);
}

void TestADurationIsARoleATokenOrANumber() {
  const Theme theme = Extended();
  Expect(ResolveDuration(theme,
                         Quantity{.name = "motion.state", .number = 0}) == 120);
  Expect(ResolveDuration(
             theme, Quantity{.name = "motion.scroll", .number = 0}) == 160);
  Expect(ResolveDuration(theme, Quantity{.name = "motion.fade", .number = 0}) ==
         200);
  Expect(ResolveDuration(
             theme, Quantity{.name = "motion.progress", .number = 0}) == 1200);
  Expect(ResolveDuration(theme, Quantity{.name = "progress", .number = 0}) ==
         1200);
  Expect(ResolveDuration(theme, Quantity{.name = "", .number = 350}) == 350);
  Expect(ResolveDuration(theme, Quantity{.name = "", .number = 10000}) ==
         10000);
}

void TestADurationThatNamesNothingOfItsKindIsZero() {
  const Theme theme = Extended();
  Expect(ResolveDuration(theme, Quantity{.name = "nothing", .number = 0}) == 0);
  Expect(ResolveDuration(theme,
                         Quantity{.name = "card.padding", .number = 0}) == 0);
  Expect(ResolveDuration(theme, Quantity{.name = "gap", .number = 0}) == 0);
  Expect(ResolveDuration(theme, Quantity{.name = "card.fill", .number = 0}) ==
         0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestARoleNamesItsTokensColourInTheVariant();
  TestAColourTokenNamesItsColourInTheVariant();
  TestAConcreteColourIsRead();
  TestAnythingElseIsATransparentColour();
  TestARoleIsFirstEvenWhenATokenHasItsName();
  TestARoleThatNamesATokenOfAnotherKindFallsToTheNextStep();
  TestARoleThatNamesNoTokenFallsThrough();
  TestARadiusIsARoleATokenOrADecimal();
  TestAnythingElseIsARadiusOfNothing();
  TestAFontIsARoleOrAnyFontTokenOfTheTheme();
  TestAnythingElseIsTheFontOfTheBodyRole();
  TestAControlInNoStateResolvesItsRoleAlone();
  TestEachStateTakesItsRoleWhenTheThemeDefinesIt();
  TestTheFirstStateThatHoldsInTheOrderWins();
  TestAStateTheThemeDoesNotDefineFallsToTheNextAndThenTheRole();
  TestTheTokensStepsApplyToTheRoleFound();
  TestASpacingIsARoleATokenOrANumber();
  TestASpacingThatNamesNothingOfItsKindIsZero();
  TestADurationIsARoleATokenOrANumber();
  TestADurationThatNamesNothingOfItsKindIsZero();
  return check_status();
}
