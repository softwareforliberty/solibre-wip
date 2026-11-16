// Covers: scene-workers R25
//
// Resolving a property value ([Tokens]): a role, then a token, then a
// concrete value, then the fallback, for a colour, a radius and a font.
#include "core/tokens.h"

#include <cstdint>
#include <string>

#include "../../../support/check.h"
#include "../../drawing/fixtures.h"
#include "../../expect.h"
#include "drawing/colour.h"
#include "drawing/roles.h"
#include "drawing/theme.h"

// The numbers are the sample theme's colours, radii and font ids.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Colour;
using solibre::display::ColourRole;
using solibre::display::LoadTheme;
using solibre::display::ResolveColour;
using solibre::display::ResolveFont;
using solibre::display::ResolveRadius;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::testing::Expect;
using solibre::display::testing::SampleColour;
using solibre::display::testing::SampleThemeText;

constexpr Colour kClear{0, 0, 0, 0};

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
  auto theme = LoadTheme(text);
  Expect(theme.has_value());
  return theme.value_or(Theme{});
}

Colour LightToken(int index) {
  return {static_cast<std::uint8_t>(10 + index),
          static_cast<std::uint8_t>(20 + index),
          static_cast<std::uint8_t>(30 + index), 255};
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
         (Colour{115, 125, 135, 255}));
}

void TestAConcreteColourIsRead() {
  const Theme theme = Extended();
  Expect(ResolveColour(theme, Variant::kLight, "#102030") ==
         (Colour{16, 32, 48, 255}));
  Expect(ResolveColour(theme, Variant::kDark, "#10203040") ==
         (Colour{16, 32, 48, 64}));
  Expect(ResolveColour(theme, Variant::kLight, "#AABBCC") ==
         (Colour{170, 187, 204, 255}));
}

void TestAnythingElseIsATransparentColour() {
  const Theme theme = Extended();
  for (const char *value : {"", "nothing", "#12", "#1020304", "#gggggg", "c99",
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
  return check_status();
}
