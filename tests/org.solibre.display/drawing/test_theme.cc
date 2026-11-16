// Covers: display-core R17, R18
//
// The theme file: every row of the spec's problem table with its `<where>`,
// the order of the whole-file checks and of the names within one, and
// resolving a variant into the roles.
#include "drawing/theme.h"

#include <kdl.h>

#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "../../support/check.h"
#include "drawing/colour.h"
#include "drawing/roles.h"

// The numbers are the spec's ranges and the sample theme's values.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Colour;
using solibre::display::ColourRole;
using solibre::display::FontRole;
using solibre::display::kColourRoleNames;
using solibre::display::kFontRoleNames;
using solibre::display::kRadiusRoleNames;
using solibre::display::kSpacingRoleNames;
using solibre::display::LoadTheme;
using solibre::display::RadiusRole;
using solibre::display::Resolve;
using solibre::display::SpacingRole;
using solibre::display::Theme;
using solibre::display::Variant;

using Lines = std::vector<std::string>;

// What a case wants of a node that is `Malformed`: the `where` of the node
// after the sample's.
constexpr std::string_view kMalformed = "@malformed";

// A theme that passes every check: two colours, a radius, a spacing and a
// font, with every role of the scene mapped to the token of its kind.
Lines SampleLines() {
  Lines lines = {
      R"(variant "light" {)",
      R"(  color "paper" "#ffffff")",
      R"(  color "ink" "#000000")",
      "}",
      R"(variant "dark" {)",
      R"(  color "paper" "#101010")",
      R"(  color "ink" "#f0f0f0")",
      "}",
      R"(radius "round" 4)",
      R"(spacing "space" 8)",
      R"(font "plain" bundle="org.example.fonts" file="A.ttf" size=14 weight=400)",
  };
  const auto map_roles = [&](const auto &names, std::string_view token) {
    for (const std::string_view name : names) {
      lines.push_back("role \"" + std::string(name) + "\" \"" +
                      std::string(token) + "\"");
    }
  };
  map_roles(kColourRoleNames, "ink");
  map_roles(kRadiusRoleNames, "round");
  map_roles(kSpacingRoleNames, "space");
  map_roles(kFontRoleNames, "plain");
  return lines;
}

std::string RoleLine(std::string_view role, std::string_view token) {
  return "role \"" + std::string(role) + "\" \"" + std::string(token) + "\"";
}

// The `where` of the first problem in a node added after the sample's.
std::string NextNode() {
  std::size_t nodes = 0;
  for (const std::string &line : SampleLines()) {
    nodes += line.starts_with(' ') || line == "}" ? 0 : 1;
  }
  return "node " + std::to_string(nodes + 1);
}

std::string Join(const Lines &lines) {
  std::string text;
  for (const std::string &line : lines) {
    text += line + "\n";
  }
  return text;
}

// `lines` with the line that equals `from` replaced by `to`.
Lines Replaced(std::string_view from, const std::string &to,
               Lines lines = SampleLines()) {
  for (std::string &line : lines) {
    if (line == from) {
      line = to;
    }
  }
  return lines;
}

Lines Without(std::string_view dropped, Lines lines = SampleLines()) {
  std::erase(lines, std::string(dropped));
  return lines;
}

Lines With(const std::string &extra, Lines lines = SampleLines()) {
  lines.push_back(extra);
  return lines;
}

// What loading the text says: the problem, or `ok`.
std::string Says(const Lines &lines) {
  const auto theme = LoadTheme(Join(lines));
  return theme ? "ok" : theme.error().text;
}

// Checks what the lines say. The case's name is in both strings, so a
// failure shows which one it was.
void ExpectSays(std::string_view name, const Lines &lines,
                std::string_view says) {
  const std::string prefix = std::string(name) + " => ";
  const std::string wanted =
      says == kMalformed ? NextNode() + ": malformed node" : std::string(says);
  const std::string got = prefix + Says(lines);
  const std::string want = prefix + wanted;
  if (got != want) {
    std::puts(("got '" + got + "', wanted '" + want + "'").c_str());
  }
  CHECK(got == want);
}

// A node added to the sample, and what loading says.
struct NodeCase {
  std::string node;
  std::string_view says;
};

void ExpectNodes(const std::vector<NodeCase> &cases) {
  for (const NodeCase &one : cases) {
    ExpectSays(one.node, With(one.node), one.says);
  }
}

// A line of the sample replaced, and what loading says.
struct ChangeCase {
  std::string from;
  std::string to;
  std::string_view says;
};

void ExpectChanges(const std::vector<ChangeCase> &cases) {
  for (const ChangeCase &one : cases) {
    ExpectSays(one.to, Replaced(one.from, one.to), one.says);
  }
}

// A whole theme, and what loading says.
struct ThemeCase {
  std::string name;
  Lines lines;
  std::string_view says;
};

void ExpectThemes(const std::vector<ThemeCase> &cases) {
  for (const ThemeCase &one : cases) {
    ExpectSays(one.name, one.lines, one.says);
  }
}

std::string Font(const std::string &properties) {
  return R"(font "g" )" + properties;
}

void TestTheSampleThemePasses() { ExpectSays("sample", SampleLines(), "ok"); }

void TestAnUnknownNodeOrWrongArgumentsAreMalformed() {
  ExpectNodes({
      {R"(shadow "x" 1)", kMalformed},
      {R"(radius "r")", kMalformed},
      {R"(radius "r" 1 2)", kMalformed},
      {R"(radius "r" "x")", kMalformed},
      {R"(radius "r" 1 extra=1)", kMalformed},
      {R"(radius "r" 1 { })", kMalformed},
      {R"(spacing "s")", kMalformed},
      {R"(duration "d" "x")", kMalformed},
      {R"(role "x")", kMalformed},
      {R"(role "x" 1)", kMalformed},
      {R"(role "x" "y" { })", kMalformed},
      {R"(role "x" "y" k=1)", kMalformed},
  });
}

void TestAVariantThatIsNotShapedRightIsMalformed() {
  ExpectNodes({
      {R"(variant "other" { })", kMalformed},
      {R"(variant "light")", kMalformed},
      {R"(variant { })", kMalformed},
      {R"(variant "light" k=1 { })", kMalformed},
  });
}

void TestATypeAnnotationIsMalformed() {
  ExpectNodes({
      {R"((t)radius "r" 1)", kMalformed},
      {R"(radius "r" (t)1)", kMalformed},
      {R"x(radius (t)"r" 1)x", kMalformed},
      {Font(R"(bundle="org.a" file="f" size=(t)1 weight=1)"), kMalformed},
  });
}

void TestAColourNodeIsCheckedAmongItsSiblings() {
  const std::string paper = R"(  color "paper" "#ffffff")";
  const std::string ink = R"(  color "ink" "#000000")";
  ExpectChanges({
      {paper, R"(  color "paper" "#ffffff" "extra")", "node 1: malformed node"},
      {ink, R"(  tint "ink" "#000000")", "node 2: malformed node"},
      {ink, R"(  color "ink" "#000000" { })", "node 2: malformed node"},
      {ink, R"(  color "ink" 1)", "node 2: malformed node"},
      {ink, R"(  color "ink" "#000000" k=1)", "node 2: malformed node"},
      {ink, R"(  (t)color "ink" "#000000")", "node 2: malformed node"},
  });
}

void TestAFontBundleThatBreaksTheBundleIdRuleIsMalformed() {
  const auto font = [](const std::string &bundle) {
    return Font("bundle=\"" + bundle + R"(" file="f" size=1 weight=1)");
  };
  ExpectNodes({
      {font("org.a"), "ok"},
      {font("o-1.a-b.c9"), "ok"},
      {font("org"), kMalformed},
      {font("Org.a"), kMalformed},
      {font("org.a-"), kMalformed},
      {font("org.-a"), kMalformed},
      {font("org..a"), kMalformed},
      {font("org.a--b"), kMalformed},
      {font("org.a b"), kMalformed},
      {font(""), kMalformed},
  });
}

void TestAFontFileThatBreaksItsRuleIsMalformed() {
  const auto font = [](const std::string &file) {
    return Font(R"(bundle="org.a" file=")" + file + R"(" size=1 weight=1)");
  };
  ExpectNodes({
      {font("..a"), "ok"},
      {font("a.ttf"), "ok"},
      {font("a/b"), kMalformed},
      {font("/a"), kMalformed},
      {font("."), kMalformed},
      {font(".."), kMalformed},
  });
}

void TestAFontWithTheWrongPropertiesIsMalformed() {
  ExpectNodes({
      {Font(R"(bundle="org.a" file="f" size=1)"), kMalformed},
      {Font(R"(bundle="org.a" file="f" size=1 weight=1 extra=1)"), kMalformed},
      {Font(R"(bundle="org.a" file="f" size=1 slant=1)"), kMalformed},
      {Font(R"(bundle=1 file="f" size=1 weight=1)"), kMalformed},
      {Font(R"(bundle="org.a" file=1 size=1 weight=1)"), kMalformed},
      {Font(R"(bundle="org.a" file="f" size="1" weight=1)"), kMalformed},
      {Font(R"(bundle="org.a" file="f" size=1 weight="1")"), kMalformed},
      {R"(font bundle="org.a" file="f" size=1 weight=1 x=1)", kMalformed},
      {Font(R"(bundle="org.a" file="f" size=1 weight=1 { })"), kMalformed},
  });
}

void TestANameThatBreaksTheRuleIsInvalid() {
  ExpectNodes({
      {R"(radius "Bad" 1)", "Bad: invalid name"},
      {R"(radius "1a" 1)", "1a: invalid name"},
      {R"(radius "a." 1)", "a.: invalid name"},
      {R"(radius "a..b" 1)", "a..b: invalid name"},
      {R"(radius "a-" 1)", "a-: invalid name"},
      {R"(radius ".a" 1)", ".a: invalid name"},
      {R"(radius "a_b" 1)", "a_b: invalid name"},
      {R"(radius "" 1)", ": invalid name"},
      {R"(radius "a.b-c1" 1)", "ok"},
      {R"(spacing "Bad" 1)", "Bad: invalid name"},
      {R"(duration "Bad" 1)", "Bad: invalid name"},
      {R"(role "Bad" "ink")", "Bad: invalid name"},
  });
  ExpectChanges({
      {R"(  color "paper" "#ffffff")", R"(  color "Paper" "#ffffff")",
       "Paper: invalid name"},
  });
}

void TestAFontNameThatBreaksTheRuleIsInvalid() {
  ExpectNodes({
      {R"(font "Bad" bundle="org.a" file="f" size=1 weight=1)",
       "Bad: invalid name"},
  });
}

void TestAColourThatIsNotHexIsInvalid() {
  const std::string paper = R"(  color "paper" "#ffffff")";
  ExpectChanges({
      {paper, R"(  color "paper" "white")", "paper: invalid colour"},
      {paper, R"(  color "paper" "#fff")", "paper: invalid colour"},
      {paper, R"(  color "paper" "#FFFFFF80")", "ok"},
  });
}

void TestARadiusOrSpacingOutOfRangeIsOutOfRange() {
  ExpectNodes({
      {R"(radius "r" 1000)", "ok"},
      {R"(radius "r" 1001)", "r: out of range"},
      {R"(radius "r" -1)", "r: out of range"},
      {R"(radius "r" 1.5)", "r: out of range"},
      {R"(spacing "s" 1001)", "s: out of range"},
      {R"(spacing "s" 0)", "ok"},
  });
}

void TestADurationOutOfRangeIsOutOfRange() {
  ExpectNodes({
      {R"(duration "d" 10000)", "ok"},
      {R"(duration "d" 10001)", "d: out of range"},
      {R"(duration "d" 2.5)", "d: out of range"},
  });
}

void TestAFontSizeOrWeightOutOfRangeIsOutOfRange() {
  const auto font = [](const std::string &size, const std::string &weight) {
    return Font(R"(bundle="org.a" file="f" size=)" + size +
                " weight=" + weight);
  };
  ExpectNodes({
      {font("512", "1000"), "ok"},
      {font("1", "1"), "ok"},
      {font("0", "400"), "g: out of range"},
      {font("513", "400"), "g: out of range"},
      {font("14.5", "400"), "g: out of range"},
      {font("14", "0"), "g: out of range"},
      {font("14", "1001"), "g: out of range"},
      {font("14", "400.5"), "g: out of range"},
  });
}

void TestAnyTokenRoleOrVariantDefinedTwiceIsADuplicate() {
  ExpectNodes({
      {R"(radius "round" 5)", "round: duplicate"},
      {R"(spacing "space" 5)", "space: duplicate"},
      {RoleLine("card.fill", "paper"), "card.fill: duplicate"},
      {R"(variant "light" { })", "light: duplicate"},
      {R"(variant "dark" { })", "dark: duplicate"},
  });
}

void TestAnExtraTokenOrRoleDefinedTwiceIsADuplicate() {
  ExpectThemes({
      {"duration", With(R"(duration "d" 5)", With(R"(duration "d" 5)")),
       "d: duplicate"},
      {"font", With(R"(font "plain" bundle="org.a" file="f" size=1 weight=1)"),
       "plain: duplicate"},
      {"role",
       With(RoleLine("extra.role", "paper"),
            With(RoleLine("extra.role", "paper"))),
       "extra.role: duplicate"},
  });
  ExpectChanges({
      {R"(  color "ink" "#000000")", R"(  color "paper" "#000000")",
       "paper: duplicate"},
  });
}

void TestATokenMayShareANameWithATokenOfAnotherKind() {
  ExpectNodes({{R"(radius "paper" 1)", "ok"}});
}

void TestMissingVariantsAreReportedLightFirst() {
  ExpectThemes({
      {"neither", {R"(radius "round" 4)"}, "light: missing variant"},
      {"light only", {R"(variant "light" {)", "}"}, "dark: missing variant"},
      {"dark only", {R"(variant "dark" {)", "}"}, "light: missing variant"},
  });
}

void TestAColourInOneVariantOnlyIsReportedByTheVariantItLacks() {
  Lines in_light = SampleLines();
  in_light.insert(in_light.begin() + 3, R"(  color "extra" "#123456")");
  Lines in_dark = SampleLines();
  in_dark.insert(in_dark.begin() + 7, R"(  color "extra" "#123456")");
  ExpectThemes({
      {"light only", in_light, "extra: missing in dark"},
      {"dark only", in_dark, "extra: missing in light"},
  });
}

void TestEveryMissingInDarkComesBeforeAnyMissingInLight() {
  const Lines light_first = {R"(variant "light" {)",
                             R"(  color "zeta" "#000000")",
                             R"(  color "beta" "#000000")",
                             "}",
                             R"(variant "dark" {)",
                             R"(  color "alpha" "#000000")",
                             "}"};
  // The dark variant comes first, and its colour that light lacks is first in
  // the file; the one that dark lacks is still reported before it.
  const Lines dark_first = {
      R"(variant "dark" {)",  R"(  color "only-dark" "#000000")",  "}",
      R"(variant "light" {)", R"(  color "only-light" "#000000")", "}"};
  ExpectThemes({
      {"names in file order", light_first, "zeta: missing in dark"},
      {"dark before light", dark_first, "only-light: missing in dark"},
  });
}

void TestARoleNamingNoTokenOfItsKindIsUnknown() {
  ExpectChanges({
      {RoleLine("card.fill", "ink"), RoleLine("card.fill", "nothing"),
       "card.fill: unknown token nothing"},
      {RoleLine("card.fill", "ink"), RoleLine("card.fill", "round"),
       "card.fill: unknown token round"},
      {RoleLine("card.radius", "round"), RoleLine("card.radius", "ink"),
       "card.radius: unknown token ink"},
      {RoleLine("card.gap", "space"), RoleLine("card.gap", "round"),
       "card.gap: unknown token round"},
      {RoleLine("font.body", "plain"), RoleLine("font.body", "space"),
       "font.body: unknown token space"},
  });
}

void TestARoleMayNameATokenDefinedLater() {
  // The radius token is defined after the roles that name it.
  Lines lines = Without(R"(radius "round" 4)");
  lines.emplace_back(R"(radius "round" 4)");
  ExpectThemes({{"forward", lines, "ok"}});
}

void TestARoleTheSceneLacksIsReportedInRoleOrder() {
  const auto lacking = [](const Lines &dropped) {
    Lines lines = SampleLines();
    for (const std::string &line : dropped) {
      lines = Without(line, lines);
    }
    return lines;
  };
  ExpectThemes({
      {"one", lacking({RoleLine("card.gap", "space")}),
       "card.gap: missing role"},
      {"two",
       lacking(
           {RoleLine("font.title", "plain"), RoleLine("card.border", "ink")}),
       "card.border: missing role"},
      {"colour before font",
       lacking({RoleLine("desktop.background", "ink"),
                RoleLine("font.title", "plain")}),
       "desktop.background: missing role"},
      {"radius before spacing",
       lacking(
           {RoleLine("card.radius", "round"), RoleLine("card.gap", "space")}),
       "card.radius: missing role"},
  });
}

void TestARoleTheSceneDoesNotUseIsOnlyCheckedForItsNameAndDuplicates() {
  ExpectThemes({
      {"unknown token", With(RoleLine("tooltip.fill", "nothing")), "ok"},
      {"invalid name", With(RoleLine("Tooltip", "ink")),
       "Tooltip: invalid name"},
      {"duplicate",
       With(RoleLine("tooltip.fill", "ink"),
            With(RoleLine("tooltip.fill", "ink"))),
       "tooltip.fill: duplicate"},
  });
}

void TestNodeErrorsComeBeforeTheWholeFileChecks() {
  // The theme lacks a role, and ends with a node that is malformed. The
  // sample's last node is gone, and the new one takes its place.
  ExpectThemes({{"node before whole file",
                 With("shadow", Without(RoleLine("card.gap", "space"))),
                 "node 26: malformed node"}});
}

void TestTheWholeFileChecksRunInTheirOrder() {
  // A colour missing in a variant comes before an unknown token.
  Lines missing_before_unknown =
      Replaced(RoleLine("card.fill", "ink"), RoleLine("card.fill", "x"));
  missing_before_unknown.insert(missing_before_unknown.begin() + 3,
                                R"(  color "extra" "#123456")");
  // An unknown token comes before a missing role.
  const Lines unknown_before_missing = Without(
      RoleLine("card.gap", "space"),
      Replaced(RoleLine("card.fill", "ink"), RoleLine("card.fill", "x")));
  ExpectThemes({
      {"variant before colours",
       {R"(variant "light" {)", R"(  color "a" "#000000")", "}"},
       "dark: missing variant"},
      {"colours before tokens", missing_before_unknown,
       "extra: missing in dark"},
      {"tokens before roles", unknown_before_missing,
       "card.fill: unknown token x"},
  });
}

void TestUnknownTokensAreReportedInFileOrder() {
  // card.fill comes before card.border in the scene's order, but the file
  // names card.border first.
  Lines lines = Without(
      RoleLine("card.border", "ink"),
      Replaced(RoleLine("card.fill", "ink"), RoleLine("card.fill", "x")));
  lines.insert(lines.begin(), RoleLine("card.border", "y"));
  ExpectThemes({{"file order", lines, "card.border: unknown token y"}});
}

void TestInvalidKdlIsTheParsersMessage() {
  const std::string text = "variant \"light\" {\n";
  const auto parsed = solibre::kdl::Parse(text);
  const auto theme = LoadTheme(text);
  CHECK(!parsed);
  CHECK(!theme);
  if (parsed || theme) {
    return;
  }
  CHECK(theme.error().text == parsed.error().Message());
}

// The sample theme with card.fill on the paper colour and card.radius on a
// radius of its own, loaded.
Theme LoadedWithOwnTokens() {
  Lines lines =
      Replaced(RoleLine("card.fill", "ink"), RoleLine("card.fill", "paper"));
  lines = Replaced(RoleLine("card.radius", "round"),
                   RoleLine("card.radius", "wide"), lines);
  lines.emplace_back(R"(radius "wide" 12)");
  auto theme = LoadTheme(Join(lines));
  CHECK(theme.has_value());
  return theme.value_or(Theme{});
}

void TestResolveGivesEachColourRoleTheTokenForTheVariant() {
  const Theme theme = LoadedWithOwnTokens();
  const auto light = Resolve(theme, Variant::kLight);
  const auto dark = Resolve(theme, Variant::kDark);
  CHECK(light.At(ColourRole::kCardFill) == (Colour{255, 255, 255, 255}));
  CHECK(dark.At(ColourRole::kCardFill) == (Colour{16, 16, 16, 255}));
  CHECK(light.At(ColourRole::kTextBody) == (Colour{0, 0, 0, 255}));
  CHECK(dark.At(ColourRole::kTextBody) == (Colour{240, 240, 240, 255}));
}

void TestResolveGivesEachRadiusAndSpacingRoleItsToken() {
  const auto light = Resolve(LoadedWithOwnTokens(), Variant::kLight);
  CHECK(light.At(RadiusRole::kCardRadius) == 12);
  CHECK(light.At(RadiusRole::kFieldRadius) == 4);
  CHECK(light.At(SpacingRole::kCardGap) == 8);
  CHECK(light.At(SpacingRole::kCardPadding) == 8);
}

void TestResolveGivesEachFontRoleItsToken() {
  const auto light = Resolve(LoadedWithOwnTokens(), Variant::kLight);
  CHECK(light.At(FontRole::kBody).name == "plain");
  CHECK(light.At(FontRole::kTitle).ref.bundle == "org.example.fonts");
  CHECK(light.At(FontRole::kTitle).ref.file == "A.ttf");
  CHECK(light.At(FontRole::kTitle).size == 14);
  CHECK(light.At(FontRole::kTitle).weight == 400);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheSampleThemePasses();
  TestAnUnknownNodeOrWrongArgumentsAreMalformed();
  TestAVariantThatIsNotShapedRightIsMalformed();
  TestATypeAnnotationIsMalformed();
  TestAColourNodeIsCheckedAmongItsSiblings();
  TestAFontBundleThatBreaksTheBundleIdRuleIsMalformed();
  TestAFontFileThatBreaksItsRuleIsMalformed();
  TestAFontWithTheWrongPropertiesIsMalformed();
  TestANameThatBreaksTheRuleIsInvalid();
  TestAFontNameThatBreaksTheRuleIsInvalid();
  TestAColourThatIsNotHexIsInvalid();
  TestARadiusOrSpacingOutOfRangeIsOutOfRange();
  TestADurationOutOfRangeIsOutOfRange();
  TestAFontSizeOrWeightOutOfRangeIsOutOfRange();
  TestAnyTokenRoleOrVariantDefinedTwiceIsADuplicate();
  TestAnExtraTokenOrRoleDefinedTwiceIsADuplicate();
  TestATokenMayShareANameWithATokenOfAnotherKind();
  TestMissingVariantsAreReportedLightFirst();
  TestAColourInOneVariantOnlyIsReportedByTheVariantItLacks();
  TestEveryMissingInDarkComesBeforeAnyMissingInLight();
  TestARoleNamingNoTokenOfItsKindIsUnknown();
  TestARoleMayNameATokenDefinedLater();
  TestARoleTheSceneLacksIsReportedInRoleOrder();
  TestARoleTheSceneDoesNotUseIsOnlyCheckedForItsNameAndDuplicates();
  TestNodeErrorsComeBeforeTheWholeFileChecks();
  TestTheWholeFileChecksRunInTheirOrder();
  TestUnknownTokensAreReportedInFileOrder();
  TestInvalidKdlIsTheParsersMessage();
  TestResolveGivesEachColourRoleTheTokenForTheVariant();
  TestResolveGivesEachRadiusAndSpacingRoleItsToken();
  TestResolveGivesEachFontRoleItsToken();
  return check_status();
}
