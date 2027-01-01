// Covers: display-core R17, R18; scene-workers R59, R28; toolkit-demo R19,
// R60
//
// The theme file: every row of the spec's problem table with its `<where>`,
// the order of the whole-file checks and of the names within one, and
// resolving a variant into the roles.
#include "drawing/theme.h"

#include <kdl.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "drawing/colour.h"
#include "drawing/roles.h"
#include "fixtures.h"

// The numbers are the spec's ranges and the sample theme's values.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Colour;
using solibre::display::ColourRole;
using solibre::display::DurationRole;
using solibre::display::FontFiles;
using solibre::display::FontRef;
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::display::FontRole;
using solibre::display::kColourRoleNames;
using solibre::display::kDurationRoleNames;
using solibre::display::kFontRoleNames;
using solibre::display::kRadiusRoleNames;
using solibre::display::kSpacingRoleNames;
using solibre::display::LoadTheme;
// jscpd:ignore-end
using solibre::display::RadiusRole;
using solibre::display::Resolve;
using solibre::display::SpacingRole;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::testing::ContrastOf;
using solibre::testing::Expect;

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
      R"(duration "quick" 120)",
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
  map_roles(kDurationRoleNames, "quick");
  return lines;
}

std::string RoleLine(std::string_view role, std::string_view token) {
  return "role \"" + std::string(role) + "\" \"" + std::string(token) + "\"";
}

// How many top-level nodes the sample has.
std::size_t SampleNodeCount() {
  std::size_t nodes = 0;
  for (const std::string &line : SampleLines()) {
    nodes += line.starts_with(' ') || line == "}" ? 0 : 1;
  }
  return nodes;
}

// The `where` of the first problem in a node added after the sample's.
std::string NextNode() {
  return "node " + std::to_string(SampleNodeCount() + 1);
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
      {.node = R"(shadow "x" 1)", .says = kMalformed},
      {.node = R"(radius "r")", .says = kMalformed},
      {.node = R"(radius "r" 1 2)", .says = kMalformed},
      {.node = R"(radius "r" "x")", .says = kMalformed},
      {.node = R"(radius "r" 1 extra=1)", .says = kMalformed},
      {.node = R"(radius "r" 1 { })", .says = kMalformed},
      {.node = R"(spacing "s")", .says = kMalformed},
      {.node = R"(duration "d" "x")", .says = kMalformed},
      {.node = R"(role "x")", .says = kMalformed},
      {.node = R"(role "x" 1)", .says = kMalformed},
      {.node = R"(role "x" "y" { })", .says = kMalformed},
      {.node = R"(role "x" "y" k=1)", .says = kMalformed},
  });
}

void TestAVariantThatIsNotShapedRightIsMalformed() {
  ExpectNodes({
      {.node = R"(variant "other" { })", .says = kMalformed},
      {.node = R"(variant "light")", .says = kMalformed},
      {.node = R"(variant { })", .says = kMalformed},
      {.node = R"(variant "light" k=1 { })", .says = kMalformed},
  });
}

void TestATypeAnnotationIsMalformed() {
  ExpectNodes({
      {.node = R"((t)radius "r" 1)", .says = kMalformed},
      {.node = R"(radius "r" (t)1)", .says = kMalformed},
      {.node = R"x(radius (t)"r" 1)x", .says = kMalformed},
      {.node = Font(R"(bundle="org.a" file="f" size=(t)1 weight=1)"),
       .says = kMalformed},
  });
}

void TestAColourNodeIsCheckedAmongItsSiblings() {
  const std::string paper = R"(  color "paper" "#ffffff")";
  const std::string ink = R"(  color "ink" "#000000")";
  ExpectChanges({
      {.from = paper,
       .to = R"(  color "paper" "#ffffff" "extra")",
       .says = "node 1: malformed node"},
      {.from = ink,
       .to = R"(  tint "ink" "#000000")",
       .says = "node 2: malformed node"},
      {.from = ink,
       .to = R"(  color "ink" "#000000" { })",
       .says = "node 2: malformed node"},
      {.from = ink,
       .to = R"(  color "ink" 1)",
       .says = "node 2: malformed node"},
      {.from = ink,
       .to = R"(  color "ink" "#000000" k=1)",
       .says = "node 2: malformed node"},
      {.from = ink,
       .to = R"(  (t)color "ink" "#000000")",
       .says = "node 2: malformed node"},
  });
}

void TestAFontBundleThatBreaksTheBundleIdRuleIsMalformed() {
  const auto font = [](const std::string &bundle) {
    return Font("bundle=\"" + bundle + R"(" file="f" size=1 weight=1)");
  };
  ExpectNodes({
      {.node = font("org.a"), .says = "ok"},
      {.node = font("o-1.a-b.c9"), .says = "ok"},
      {.node = font("org"), .says = kMalformed},
      {.node = font("Org.a"), .says = kMalformed},
      {.node = font("org.a-"), .says = kMalformed},
      {.node = font("org.-a"), .says = kMalformed},
      {.node = font("org..a"), .says = kMalformed},
      {.node = font("org.a--b"), .says = kMalformed},
      {.node = font("org.a b"), .says = kMalformed},
      {.node = font(""), .says = kMalformed},
  });
}

void TestAFontFileThatBreaksItsRuleIsMalformed() {
  const auto font = [](const std::string &file) {
    return Font(R"(bundle="org.a" file=")" + file + R"(" size=1 weight=1)");
  };
  ExpectNodes({
      {.node = font("..a"), .says = "ok"},
      {.node = font("a.ttf"), .says = "ok"},
      {.node = font("a/b"), .says = kMalformed},
      {.node = font("/a"), .says = kMalformed},
      {.node = font("."), .says = kMalformed},
      {.node = font(".."), .says = kMalformed},
  });
}

void TestAFontWithTheWrongPropertiesIsMalformed() {
  ExpectNodes({
      {.node = Font(R"(bundle="org.a" file="f" size=1)"), .says = kMalformed},
      {.node = Font(R"(bundle="org.a" file="f" size=1 weight=1 extra=1)"),
       .says = kMalformed},
      {.node = Font(R"(bundle="org.a" file="f" size=1 slant=1)"),
       .says = kMalformed},
      {.node = Font(R"(bundle=1 file="f" size=1 weight=1)"),
       .says = kMalformed},
      {.node = Font(R"(bundle="org.a" file=1 size=1 weight=1)"),
       .says = kMalformed},
      {.node = Font(R"(bundle="org.a" file="f" size="1" weight=1)"),
       .says = kMalformed},
      {.node = Font(R"(bundle="org.a" file="f" size=1 weight="1")"),
       .says = kMalformed},
      {.node = R"(font bundle="org.a" file="f" size=1 weight=1 x=1)",
       .says = kMalformed},
      {.node = Font(R"(bundle="org.a" file="f" size=1 weight=1 { })"),
       .says = kMalformed},
  });
}

void TestANameThatBreaksTheRuleIsInvalid() {
  ExpectNodes({
      {.node = R"(radius "Bad" 1)", .says = "Bad: invalid name"},
      {.node = R"(radius "1a" 1)", .says = "1a: invalid name"},
      {.node = R"(radius "a." 1)", .says = "a.: invalid name"},
      {.node = R"(radius "a..b" 1)", .says = "a..b: invalid name"},
      {.node = R"(radius "a-" 1)", .says = "a-: invalid name"},
      {.node = R"(radius ".a" 1)", .says = ".a: invalid name"},
      {.node = R"(radius "a_b" 1)", .says = "a_b: invalid name"},
      {.node = R"(radius "" 1)", .says = ": invalid name"},
      {.node = R"(radius "a.b-c1" 1)", .says = "ok"},
      {.node = R"(spacing "Bad" 1)", .says = "Bad: invalid name"},
      {.node = R"(duration "Bad" 1)", .says = "Bad: invalid name"},
      {.node = R"(role "Bad" "ink")", .says = "Bad: invalid name"},
  });
  ExpectChanges({
      {.from = R"(  color "paper" "#ffffff")",
       .to = R"(  color "Paper" "#ffffff")",
       .says = "Paper: invalid name"},
  });
}

void TestAFontNameThatBreaksTheRuleIsInvalid() {
  ExpectNodes({
      {.node = R"(font "Bad" bundle="org.a" file="f" size=1 weight=1)",
       .says = "Bad: invalid name"},
  });
}

void TestAColourThatIsNotHexIsInvalid() {
  const std::string paper = R"(  color "paper" "#ffffff")";
  ExpectChanges({
      {.from = paper,
       .to = R"(  color "paper" "white")",
       .says = "paper: invalid colour"},
      {.from = paper,
       .to = R"(  color "paper" "#fff")",
       .says = "paper: invalid colour"},
      {.from = paper, .to = R"(  color "paper" "#FFFFFF80")", .says = "ok"},
  });
}

void TestARadiusOrSpacingOutOfRangeIsOutOfRange() {
  ExpectNodes({
      {.node = R"(radius "r" 1000)", .says = "ok"},
      {.node = R"(radius "r" 1001)", .says = "r: out of range"},
      {.node = R"(radius "r" -1)", .says = "r: out of range"},
      {.node = R"(radius "r" 1.5)", .says = "r: out of range"},
      {.node = R"(spacing "s" 1001)", .says = "s: out of range"},
      {.node = R"(spacing "s" 0)", .says = "ok"},
  });
}

void TestADurationOutOfRangeIsOutOfRange() {
  ExpectNodes({
      {.node = R"(duration "d" 10000)", .says = "ok"},
      {.node = R"(duration "d" 10001)", .says = "d: out of range"},
      {.node = R"(duration "d" 2.5)", .says = "d: out of range"},
  });
}

void TestAFontSizeOrWeightOutOfRangeIsOutOfRange() {
  const auto font = [](const std::string &size, const std::string &weight) {
    return Font(R"(bundle="org.a" file="f" size=)" + size +
                " weight=" + weight);
  };
  ExpectNodes({
      {.node = font("512", "1000"), .says = "ok"},
      {.node = font("1", "1"), .says = "ok"},
      {.node = font("0", "400"), .says = "g: out of range"},
      {.node = font("513", "400"), .says = "g: out of range"},
      {.node = font("14.5", "400"), .says = "g: out of range"},
      {.node = font("14", "0"), .says = "g: out of range"},
      {.node = font("14", "1001"), .says = "g: out of range"},
      {.node = font("14", "400.5"), .says = "g: out of range"},
  });
}

void TestAnyTokenRoleOrVariantDefinedTwiceIsADuplicate() {
  ExpectNodes({
      {.node = R"(radius "round" 5)", .says = "round: duplicate"},
      {.node = R"(spacing "space" 5)", .says = "space: duplicate"},
      {.node = RoleLine("card.fill", "paper"), .says = "card.fill: duplicate"},
      {.node = R"(variant "light" { })", .says = "light: duplicate"},
      {.node = R"(variant "dark" { })", .says = "dark: duplicate"},
  });
}

void TestAnExtraTokenOrRoleDefinedTwiceIsADuplicate() {
  ExpectThemes({
      {.name = "duration",
       .lines = With(R"(duration "d" 5)", With(R"(duration "d" 5)")),
       .says = "d: duplicate"},
      {.name = "font",
       .lines = With(R"(font "plain" bundle="org.a" file="f" size=1 weight=1)"),
       .says = "plain: duplicate"},
      {.name = "role",
       .lines = With(RoleLine("extra.role", "paper"),
                     With(RoleLine("extra.role", "paper"))),
       .says = "extra.role: duplicate"},
  });
  ExpectChanges({
      {.from = R"(  color "ink" "#000000")",
       .to = R"(  color "paper" "#000000")",
       .says = "paper: duplicate"},
  });
}

void TestATokenMayShareANameWithATokenOfAnotherKind() {
  ExpectNodes({{.node = R"(radius "paper" 1)", .says = "ok"}});
}

void TestMissingVariantsAreReportedLightFirst() {
  ExpectThemes({
      {.name = "neither",
       .lines = {R"(radius "round" 4)"},
       .says = "light: missing variant"},
      {.name = "light only",
       .lines = {R"(variant "light" {)", "}"},
       .says = "dark: missing variant"},
      {.name = "dark only",
       .lines = {R"(variant "dark" {)", "}"},
       .says = "light: missing variant"},
  });
}

void TestAColourInOneVariantOnlyIsReportedByTheVariantItLacks() {
  Lines in_light = SampleLines();
  in_light.insert(in_light.begin() + 3, R"(  color "extra" "#123456")");
  Lines in_dark = SampleLines();
  in_dark.insert(in_dark.begin() + 7, R"(  color "extra" "#123456")");
  ExpectThemes({
      {.name = "light only",
       .lines = in_light,
       .says = "extra: missing in dark"},
      {.name = "dark only",
       .lines = in_dark,
       .says = "extra: missing in light"},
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
      {.name = "names in file order",
       .lines = light_first,
       .says = "zeta: missing in dark"},
      {.name = "dark before light",
       .lines = dark_first,
       .says = "only-light: missing in dark"},
  });
}

void TestARoleNamingNoTokenOfItsKindIsUnknown() {
  ExpectChanges({
      {.from = RoleLine("card.fill", "ink"),
       .to = RoleLine("card.fill", "nothing"),
       .says = "card.fill: unknown token nothing"},
      {.from = RoleLine("card.fill", "ink"),
       .to = RoleLine("card.fill", "round"),
       .says = "card.fill: unknown token round"},
      {.from = RoleLine("card.radius", "round"),
       .to = RoleLine("card.radius", "ink"),
       .says = "card.radius: unknown token ink"},
      {.from = RoleLine("card.gap", "space"),
       .to = RoleLine("card.gap", "round"),
       .says = "card.gap: unknown token round"},
      {.from = RoleLine("font.body", "plain"),
       .to = RoleLine("font.body", "space"),
       .says = "font.body: unknown token space"},
  });
}

void TestARoleMayNameATokenDefinedLater() {
  // The radius token is defined after the roles that name it.
  Lines lines = Without(R"(radius "round" 4)");
  lines.emplace_back(R"(radius "round" 4)");
  ExpectThemes({{.name = "forward", .lines = lines, .says = "ok"}});
}

// The sample theme without each of the `dropped` lines.
Lines Lacking(const Lines &dropped) {
  Lines lines = SampleLines();
  for (const std::string &line : dropped) {
    lines = Without(line, lines);
  }
  return lines;
}

void TestARoleTheSceneLacksIsReportedInRoleOrder() {
  ExpectThemes({
      {.name = "one",
       .lines = Lacking({RoleLine("card.gap", "space")}),
       .says = "card.gap: missing role"},
      {.name = "two",
       .lines = Lacking(
           {RoleLine("font.title", "plain"), RoleLine("card.border", "ink")}),
       .says = "card.border: missing role"},
      {.name = "colour before font",
       .lines = Lacking({RoleLine("desktop.background", "ink"),
                         RoleLine("font.title", "plain")}),
       .says = "desktop.background: missing role"},
      {.name = "radius before spacing",
       .lines = Lacking(
           {RoleLine("card.radius", "round"), RoleLine("card.gap", "space")}),
       .says = "card.radius: missing role"},
  });
}

void TestARoleTheSceneDoesNotUseIsOnlyCheckedForItsNameAndDuplicates() {
  ExpectThemes({
      {.name = "unknown token",
       .lines = With(RoleLine("tooltip.fill", "nothing")),
       .says = "ok"},
      {.name = "invalid name",
       .lines = With(RoleLine("Tooltip", "ink")),
       .says = "Tooltip: invalid name"},
      {.name = "duplicate",
       .lines = With(RoleLine("tooltip.fill", "ink"),
                     With(RoleLine("tooltip.fill", "ink"))),
       .says = "tooltip.fill: duplicate"},
  });
}

void TestNodeErrorsComeBeforeTheWholeFileChecks() {
  // The theme lacks a role, and ends with a node that is malformed. The
  // sample's last node is gone, and the new one takes its place.
  ExpectThemes(
      {{.name = "node before whole file",
        .lines = With("shadow", Without(RoleLine("card.gap", "space"))),
        .says =
            "node " + std::to_string(SampleNodeCount()) + ": malformed node"}});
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
      {.name = "variant before colours",
       .lines = {R"(variant "light" {)", R"(  color "a" "#000000")", "}"},
       .says = "dark: missing variant"},
      {.name = "colours before tokens",
       .lines = missing_before_unknown,
       .says = "extra: missing in dark"},
      {.name = "tokens before roles",
       .lines = unknown_before_missing,
       .says = "card.fill: unknown token x"},
  });
}

void TestUnknownTokensAreReportedInFileOrder() {
  // card.fill comes before card.border in the scene's order, but the file
  // names card.border first.
  Lines lines = Without(
      RoleLine("card.border", "ink"),
      Replaced(RoleLine("card.fill", "ink"), RoleLine("card.fill", "x")));
  lines.insert(lines.begin(), RoleLine("card.border", "y"));
  ExpectThemes({{.name = "file order",
                 .lines = lines,
                 .says = "card.border: unknown token y"}});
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
  const auto theme = LoadTheme(Join(lines));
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

// Covers: toolkit-polish R11: the shared disabled color reads against the
// panel at 3.1 : 1 in the light variant and 3.3 : 1 in the dark, and the
// fills that stay light keep the `disabled` token.
void TestTheSharedDisabledColourReadsAgainstThePanelInBothVariants() {
  const Theme theme = solibre::display::testing::ShippedTheme();
  const auto light = Resolve(theme, Variant::kLight);
  const auto dark = Resolve(theme, Variant::kDark);
  const Colour light_ink = light.At(ColourRole::kTextBodyDisabled);
  const Colour dark_ink = dark.At(ColourRole::kTextBodyDisabled);
  Expect(light_ink ==
         (Colour{.red = 0x8a, .green = 0x93, .blue = 0xa3, .alpha = 255}));
  Expect(dark_ink ==
         (Colour{.red = 0x6b, .green = 0x73, .blue = 0x86, .alpha = 255}));
  Expect(std::abs(ContrastOf(light_ink, light.At(ColourRole::kCardFill)) -
                  3.1) < 0.05);
  Expect(std::abs(ContrastOf(dark_ink, dark.At(ColourRole::kCardFill)) - 3.3) <
         0.05);
  Expect(light.At(ColourRole::kButtonFillDisabled) ==
         (Colour{.red = 0xcf, .green = 0xd5, .blue = 0xe0, .alpha = 255}));
  Expect(dark.At(ColourRole::kButtonFillDisabled) ==
         (Colour{.red = 0x3a, .green = 0x41, .blue = 0x50, .alpha = 255}));
}

// The sample followed by spaces, which KDL ignores, up to `size` bytes.
std::string PaddedTo(std::size_t size) {
  std::string text = Join(SampleLines());
  text.resize(size, ' ');
  return text;
}

void TestAFileOver64KiBIsTooLargeWhateverItHolds() {
  constexpr std::size_t kLimit = 65536;
  const std::string at_limit = PaddedTo(kLimit);
  CHECK(at_limit.size() == kLimit);
  CHECK(LoadTheme(at_limit).has_value());
  const auto over = LoadTheme(at_limit + " ");
  CHECK(!over.has_value());
  if (!over.has_value()) {
    CHECK(over.error().text == "too large");
  }
  // It is refused before it is parsed, so invalid KDL says the same.
  const auto garbage = LoadTheme(std::string(kLimit + 1, '{'));
  CHECK(!garbage.has_value());
  if (!garbage.has_value()) {
    CHECK(garbage.error().text == "too large");
  }
}

std::string FontFile(const std::string &token, const std::string &file,
                     const std::string &bundle = "org.a") {
  return "font \"" + token + R"(" bundle=")" + bundle + R"(" file=")" + file +
         R"(" size=1 weight=1)";
}

void TestTheNinthDistinctFontFileIsTooMany() {
  // The sample names A.ttf; seven more make eight distinct files.
  Lines eight = SampleLines();
  for (int i = 1; i <= 7; ++i) {
    eight.push_back(FontFile("f" + std::to_string(i), "f" + std::to_string(i)));
  }
  ExpectSays("eight files", eight, "ok");
  ExpectSays("the ninth", With(FontFile("ninth", "f8"), eight),
             "ninth: too many fonts");
  // A token on a file already named is no new file, whatever the count.
  ExpectSays("a ninth token on a known file",
             With(FontFile("again", "f3"), eight), "ok");
  ExpectSays("a ninth token on the sample's file",
             With(FontFile("sample-file", "A.ttf", "org.example.fonts"), eight),
             "ok");
  // The count is of distinct files, so many tokens on one file are fine.
  Lines many = SampleLines();
  for (int i = 1; i <= 12; ++i) {
    many.push_back(FontFile("t" + std::to_string(i), "A.ttf"));
  }
  ExpectSays("twelve tokens, one file", many, "ok");
}

// The files as `bundle/file`, in order.
std::vector<std::string> Named(const Theme &theme) {
  std::vector<std::string> names;
  for (const FontRef &ref : FontFiles(theme)) {
    names.emplace_back(ref.bundle + "/" + ref.file);
  }
  return names;
}

void TestTheFilesAreGivenInTheOrderTheirTokensFirstNameThem() {
  Lines lines = SampleLines();
  lines.push_back(FontFile("beta", "b.ttf"));
  lines.push_back(FontFile("alpha", "a.ttf"));
  lines.push_back(FontFile("gamma", "b.ttf"));
  lines.push_back(FontFile("delta", "A.ttf", "org.example.fonts"));
  const auto theme = LoadTheme(Join(lines));
  CHECK(theme.has_value());
  if (theme.has_value()) {
    // File order, not the sorted order of the token names (alpha, beta, ...),
    // with a file named twice once.
    const std::vector<std::string> wanted = {"org.example.fonts/A.ttf",
                                             "org.a/b.ttf", "org.a/a.ttf"};
    CHECK(Named(*theme) == wanted);
  }
}

void TestTheSameFileInTwoBundlesIsTwoFiles() {
  const Lines lines = With(FontFile("other", "A.ttf", "org.b"));
  const auto theme = LoadTheme(Join(lines));
  CHECK(theme.has_value());
  if (theme.has_value()) {
    CHECK(FontFiles(*theme).size() == 2);
  }
}

void TestResolveGivesEachFontRoleItsTokensIdAmongTheSortedNames() {
  // The tokens sorted by name are alpha, plain, zeta: ids 0, 1 and 2, whatever
  // order the file names them in.
  Lines lines = Replaced(RoleLine("font.title", "plain"),
                         RoleLine("font.title", "alpha"));
  lines = Replaced(RoleLine("font.body", "plain"),
                   RoleLine("font.body", "zeta"), lines);
  lines.push_back(FontFile("zeta", "z.ttf"));
  lines.push_back(FontFile("alpha", "a.ttf"));
  const auto theme = LoadTheme(Join(lines));
  CHECK(theme.has_value());
  if (theme.has_value()) {
    const auto light = Resolve(*theme, Variant::kLight);
    CHECK(light.IdOf(FontRole::kTitle) == 0);
    CHECK(light.IdOf(FontRole::kWindowTitle) == 1);
    CHECK(light.IdOf(FontRole::kBody) == 2);
    CHECK(light.At(FontRole::kBody).name == "zeta");
  }
}

// What loading says of a node added after `before` others past the sample's.
std::string MalformedAfter(std::size_t before) {
  return "node " + std::to_string(SampleNodeCount() + before + 1) +
         ": malformed node";
}

std::string Fallback(const std::string &file,
                     const std::string &bundle = "org.fallbacks") {
  return R"(fallback bundle=")" + bundle + R"(" file=")" + file + R"(")";
}

// Covers: toolkit-demo R60, R19
void TestUpToSevenFallbacksAreReadInOrderAndListedAfterTheTokensFiles() {
  Lines lines = SampleLines();
  for (int i = 1; i <= 7; ++i) {
    lines.push_back(Fallback("f" + std::to_string(i) + ".ttf"));
  }
  const auto theme = LoadTheme(Join(lines));
  CHECK(theme.has_value());
  if (theme.has_value()) {
    CHECK(theme->fallbacks.size() == 7);
    CHECK(theme->fallbacks.front().file == "f1.ttf");
    CHECK(theme->fallbacks.back().file == "f7.ttf");
    const std::vector<std::string> wanted = {
        "org.example.fonts/A.ttf", "org.fallbacks/f1.ttf",
        "org.fallbacks/f2.ttf",    "org.fallbacks/f3.ttf",
        "org.fallbacks/f4.ttf",    "org.fallbacks/f5.ttf",
        "org.fallbacks/f6.ttf",    "org.fallbacks/f7.ttf"};
    CHECK(Named(*theme) == wanted);
  }
}

// Covers: toolkit-demo R60
void TestAnEighthOrARepeatedFallbackIsMalformed() {
  Lines seven = SampleLines();
  for (int i = 1; i <= 7; ++i) {
    seven.push_back(Fallback("f" + std::to_string(i) + ".ttf"));
  }
  ExpectSays("seven", seven, "ok");
  ExpectSays("an eighth", With(Fallback("f8.ttf"), seven), MalformedAfter(7));
  const Lines two = With(Fallback("f1.ttf"));
  ExpectSays("a repeat", With(Fallback("f1.ttf"), two), MalformedAfter(1));
  ExpectSays("the same file in another bundle",
             With(Fallback("f1.ttf", "org.other"), two), "ok");
}

// Covers: toolkit-demo R60
void TestAFallbackNodeNeedsExactlyItsBundleAndFile() {
  ExpectNodes({
      {.node = R"(fallback)", .says = kMalformed},
      {.node = R"(fallback "x")", .says = kMalformed},
      {.node = R"(fallback bundle="org.a")", .says = kMalformed},
      {.node = R"(fallback file="a.ttf")", .says = kMalformed},
      {.node = R"(fallback bundle="org.a" file="a.ttf" size=1)",
       .says = kMalformed},
      {.node = R"(fallback bundle="org.a" file="a.ttf" { })",
       .says = kMalformed},
      {.node = R"(fallback bundle="org" file="a.ttf")", .says = kMalformed},
      {.node = R"(fallback bundle="org.a" file="a/b.ttf")", .says = kMalformed},
      {.node = R"(fallback bundle="org.a" file=3)", .says = kMalformed},
      {.node = R"((t)fallback bundle="org.a" file="a.ttf")",
       .says = kMalformed},
      {.node = R"(fallback bundle="org.a" file="a.ttf")", .says = "ok"},
  });
}

// Covers: toolkit-demo R60, scene-workers R59
void TestFallbackFilesCountTowardsTheEightDistinctFiles() {
  // The sample's A.ttf and seven fonts' files make eight.
  Lines eight = SampleLines();
  for (int i = 1; i <= 7; ++i) {
    eight.push_back(FontFile("f" + std::to_string(i), "f" + std::to_string(i)));
  }
  ExpectSays("a fallback on a ninth file", With(Fallback("z.ttf"), eight),
             MalformedAfter(7));
  ExpectSays("a fallback on a file a token names",
             With(Fallback("f3", "org.a"), eight), "ok");
  // A font token on a new file after the fallbacks have taken the room.
  Lines fallbacks = SampleLines();
  for (int i = 1; i <= 7; ++i) {
    fallbacks.push_back(Fallback("g" + std::to_string(i)));
  }
  ExpectSays("a token past the fallbacks",
             With(FontFile("late", "late.ttf"), fallbacks),
             "late: too many fonts");
}

// Covers: toolkit-demo R60
void TestTheThemeAdditionsAreRequiredAfterTheScenesRoles() {
  ExpectThemes({
      {.name = "a new colour",
       .lines = Lacking({RoleLine("field.caret", "ink")}),
       .says = "field.caret: missing role"},
      {.name = "the spacing",
       .lines = Lacking({RoleLine("scroll.bar.width", "space")}),
       .says = "scroll.bar.width: missing role"},
      {.name = "a duration",
       .lines = Lacking({RoleLine("motion.fade", "quick")}),
       .says = "motion.fade: missing role"},
      {.name = "the scene's font first",
       .lines = Lacking(
           {RoleLine("focus.ring", "ink"), RoleLine("font.title", "plain")}),
       .says = "font.title: missing role"},
      {.name = "the scene's spacing before a new colour",
       .lines = Lacking(
           {RoleLine("progress.bar", "ink"), RoleLine("card.gap", "space")}),
       .says = "card.gap: missing role"},
      {.name = "new colours before the spacing",
       .lines = Lacking({RoleLine("scroll.bar.width", "space"),
                         RoleLine("list.row.fill", "ink")}),
       .says = "list.row.fill: missing role"},
      {.name = "the spacing before the durations",
       .lines = Lacking({RoleLine("motion.state", "quick"),
                         RoleLine("scroll.bar.width", "space")}),
       .says = "scroll.bar.width: missing role"},
      {.name = "durations in the table's order",
       .lines = Lacking({RoleLine("motion.progress", "quick"),
                         RoleLine("motion.scroll", "quick")}),
       .says = "motion.scroll: missing role"},
  });
}

// Covers: toolkit-demo R60
void TestADurationRoleNamesADurationToken() {
  ExpectThemes({
      {.name = "a colour",
       .lines = Replaced(RoleLine("motion.fade", "quick"),
                         RoleLine("motion.fade", "ink")),
       .says = "motion.fade: unknown token ink"},
      {.name = "a spacing",
       .lines = Replaced(RoleLine("motion.fade", "quick"),
                         RoleLine("motion.fade", "space")),
       .says = "motion.fade: unknown token space"},
      {.name = "a duration for the spacing role",
       .lines = Replaced(RoleLine("scroll.bar.width", "space"),
                         RoleLine("scroll.bar.width", "quick")),
       .says = "scroll.bar.width: unknown token quick"},
      {.name = "an unknown token",
       .lines = Replaced(RoleLine("motion.state", "quick"),
                         RoleLine("motion.state", "slow")),
       .says = "motion.state: unknown token slow"},
  });
}

// Covers: toolkit-demo R60
void TestResolveGivesTheScrollBarWidthAndEachDuration() {
  Lines lines = Replaced(RoleLine("motion.fade", "quick"),
                         RoleLine("motion.fade", "slow"));
  lines.emplace_back(R"(duration "slow" 900)");
  lines = Replaced(RoleLine("scroll.bar.width", "space"),
                   RoleLine("scroll.bar.width", "wide"), lines);
  lines.emplace_back(R"(spacing "wide" 12)");
  const auto theme = LoadTheme(Join(lines));
  CHECK(theme.has_value());
  if (theme.has_value()) {
    const auto resolved = Resolve(*theme, Variant::kLight);
    CHECK(resolved.At(SpacingRole::kScrollBarWidth) == 12);
    CHECK(resolved.At(DurationRole::kMotionState) == 120);
    CHECK(resolved.At(DurationRole::kMotionFade) == 900);
  }
}

// The roles the desktop adds, in the spec's order: colours, then fonts.
const std::vector<std::string_view> kDesktopColours = {
    "menubar.fill",
    "menubar.border",
    "menubar.text",
    "menubar.title.fill.open",
    "menu.fill",
    "menu.border",
    "menu.text",
    "menu.shortcut",
    "menu.text.hover",
    "menu.text.disabled",
    "menu.shortcut.hover",
    "menu.shortcut.disabled",
    "menu.item.fill.hover",
    "menu.separator",
    "dock.fill",
    "dock.border",
    "dock.running",
    "dock.active",
    "dock.tile.hover",
    "dock.tile.pressed",
    "sidebar.fill",
    "sidebar.item.fill.selected",
    "list.row.fill.selected",
    "list.row.text.selected"};
const std::vector<std::string_view> kDesktopFonts = {"font.menu",
                                                     "font.menu.app"};

// Covers: desktop R59
void TestEachOfTheDesktopsRolesIsRequired() {
  for (const std::string_view role : kDesktopColours) {
    ExpectSays(role, Lacking({RoleLine(role, "ink")}),
               std::string(role) + ": missing role");
  }
  for (const std::string_view role : kDesktopFonts) {
    ExpectSays(role, Lacking({RoleLine(role, "plain")}),
               std::string(role) + ": missing role");
  }
}

// Covers: desktop R59
void TestTheDesktopsRolesAreReportedAfterTheOthersInTheirOrder() {
  ExpectThemes({
      {.name = "after the scene's colours",
       .lines = Lacking({RoleLine("menubar.fill", "ink"),
                         RoleLine("desktop.background", "ink")}),
       .says = "desktop.background: missing role"},
      {.name = "after toolkit-demo's colours",
       .lines = Lacking(
           {RoleLine("menubar.fill", "ink"), RoleLine("progress.bar", "ink")}),
       .says = "progress.bar: missing role"},
      {.name = "in the table's order",
       .lines = Lacking(
           {RoleLine("dock.active", "ink"), RoleLine("menu.separator", "ink")}),
       .says = "menu.separator: missing role"},
      {.name = "the fonts with the fonts",
       .lines = Lacking({RoleLine("font.menu.app", "plain"),
                         RoleLine("font.body", "plain")}),
       .says = "font.body: missing role"},
      {.name = "the menu font before the new colours",
       .lines = Lacking(
           {RoleLine("menubar.fill", "ink"), RoleLine("font.menu", "plain")}),
       .says = "font.menu: missing role"},
  });
}

// Covers: desktop R59, R37
void TestTheShippedThemeHasTheDesktopsRoles() {
  // jscpd:ignore-start (each test loads the shipped theme)
  const auto theme = LoadTheme(solibre::display::testing::ShippedThemeText());
  Expect(theme.has_value());
  if (!theme.has_value()) {
    return;
  }
  const auto light = Resolve(*theme, Variant::kLight);
  const auto dark = Resolve(*theme, Variant::kDark);
  // jscpd:ignore-end
  // The `active` token, a green, light and dark.
  Expect(light.At(ColourRole::kDockActive) ==
         (Colour{.red = 0x2f, .green = 0xa8, .blue = 0x4f, .alpha = 255}));
  Expect(dark.At(ColourRole::kDockActive) ==
         (Colour{.red = 0x3c, .green = 0xc4, .blue = 0x63, .alpha = 255}));
  // `dock.running` is the accent.
  Expect(light.At(ColourRole::kDockRunning) ==
         light.At(ColourRole::kButtonFill));
  // The menu fonts: Inter 13, weight 400 and 700.
  Expect(light.At(FontRole::kMenu).size == 13);
  Expect(light.At(FontRole::kMenu).weight == 400);
  Expect(light.At(FontRole::kMenuApp).size == 13);
  Expect(light.At(FontRole::kMenuApp).weight == 700);
  Expect(light.At(FontRole::kMenu).ref.bundle == "me.rsms.inter");
  // The shortcut's hover and disabled texts follow the item's.
  Expect(light.At(ColourRole::kMenuShortcutHover) ==
         light.At(ColourRole::kMenuTextHover));
  Expect(light.At(ColourRole::kMenuShortcutDisabled) ==
         light.At(ColourRole::kMenuTextDisabled));
}

// Covers: toolkit-demo R60, text-editor R30
void TestTheShippedThemeHasTheAdditions() {
  const auto theme = LoadTheme(solibre::display::testing::ShippedThemeText());
  Expect(theme.has_value());
  if (!theme.has_value()) {
    return;
  }
  Expect(theme->spacings.at("bar") == 12);
  Expect(theme->durations.at("quick") == 120);
  Expect(theme->durations.at("scroll") == 160);
  Expect(theme->durations.at("fade") == 200);
  Expect(theme->durations.at("progress") == 1200);
  const auto light = Resolve(*theme, Variant::kLight);
  Expect(light.At(SpacingRole::kScrollBarWidth) == 12);
  Expect(light.At(DurationRole::kMotionScroll) == 160);
  Expect(light.At(DurationRole::kMotionProgress) == 1200);
  // Noto Sans, then Arabic, Hebrew, Devanagari and Thai, then the emoji font.
  const std::vector<std::string> wanted = {
      "io.github.notofonts.noto-sans/NotoSans[wdth,wght].ttf",
      "io.github.notofonts.noto-sans/NotoSansArabic[wdth,wght].ttf",
      "io.github.notofonts.noto-sans/NotoSansHebrew[wdth,wght].ttf",
      "io.github.notofonts.noto-sans/NotoSansDevanagari[wdth,wght].ttf",
      "io.github.notofonts.noto-sans/NotoSansThai[wdth,wght].ttf",
      "com.google.noto-color-emoji/Noto-COLRv1.ttf"};
  std::vector<std::string> fallbacks;
  for (const FontRef &ref : theme->fallbacks) {
    fallbacks.push_back(ref.bundle + "/" + ref.file);
  }
  Expect(fallbacks == wanted);
  // Two files for the tokens, Inter's and the mono font's, and the six
  // fallbacks after them: scene-workers R59's eight.
  Expect(FontFiles(*theme).size() == 8);
}

// Covers: text-editor R30
void TestEachOfTheTextEditorsRolesIsRequired() {
  for (const std::string_view role :
       {"text-area.fill", "text-area.fill.disabled"}) {
    ExpectSays(role, Lacking({RoleLine(role, "ink")}),
               std::string(role) + ": missing role");
  }
  ExpectSays("font.mono", Lacking({RoleLine("font.mono", "plain")}),
             "font.mono: missing role");
}

// Covers: text-editor R30
void TestTheShippedThemeHasTheTextEditorsRoles() {
  const auto theme = LoadTheme(solibre::display::testing::ShippedThemeText());
  Expect(theme.has_value());
  if (!theme.has_value()) {
    return;
  }
  // The `mono` token: JetBrains Mono 14, weight 400.
  Expect(theme->fonts.contains("mono"));
  const auto light = Resolve(*theme, Variant::kLight);
  const auto dark = Resolve(*theme, Variant::kDark);
  const auto &mono = light.At(FontRole::kMono);
  Expect(mono.name == "mono");
  Expect(mono.ref.bundle == "com.jetbrains.mono");
  Expect(mono.ref.file == "JetBrainsMono[wght].ttf");
  Expect(mono.size == 14);
  Expect(mono.weight == 400);
  // A text area is filled as a field is, and disabled the same.
  for (const auto *variant : {&light, &dark}) {
    Expect(variant->At(ColourRole::kTextAreaFill) ==
           variant->At(ColourRole::kFieldFill));
    Expect(variant->At(ColourRole::kTextAreaFillDisabled) ==
           variant->At(ColourRole::kFieldFillDisabled));
  }
}

// Covers: system-settings R20
void TestEachOfTheSwitchRolesIsRequired() {
  for (const std::string_view role :
       {"switch.track", "switch.track.hover", "switch.track.pressed",
        "switch.track.on", "switch.track.on.hover", "switch.track.on.pressed",
        "switch.track.disabled", "switch.track.on.disabled", "switch.knob",
        "switch.knob.disabled"}) {
    ExpectSays(role, Lacking({RoleLine(role, "ink")}),
               std::string(role) + ": missing role");
  }
}

// Covers: system-settings R20: each switch role is the existing token named
// after it, so each is the colour of a role that already names that token.
void TestTheShippedThemeMapsTheSwitchRolesToTheirTokens() {
  // jscpd:ignore-start (each test loads the shipped theme)
  const auto theme = LoadTheme(solibre::display::testing::ShippedThemeText());
  Expect(theme.has_value());
  if (!theme.has_value()) {
    return;
  }
  const auto light = Resolve(*theme, Variant::kLight);
  const auto dark = Resolve(*theme, Variant::kDark);
  // jscpd:ignore-end
  // The two disabled tracks have tokens of their own since
  // toolkit-polish-2 R7 and R8, which test_theme_contrast.cc checks.
  const std::array<std::pair<ColourRole, ColourRole>, 8> same = {{
      {ColourRole::kSwitchTrack, ColourRole::kCardBorder},
      {ColourRole::kSwitchTrackHover, ColourRole::kWindowBorder},
      {ColourRole::kSwitchTrackPressed, ColourRole::kTextSecondary},
      {ColourRole::kSwitchTrackOn, ColourRole::kButtonFill},
      {ColourRole::kSwitchTrackOnHover, ColourRole::kButtonFillHover},
      {ColourRole::kSwitchTrackOnPressed, ColourRole::kButtonFillPressed},
      {ColourRole::kSwitchKnob, ColourRole::kButtonText},
      {ColourRole::kSwitchKnobDisabled, ColourRole::kCardFill},
  }};
  for (const auto *variant : {&light, &dark}) {
    for (const auto &[role, named] : same) {
      Expect(variant->At(role) == variant->At(named));
    }
  }
}

// Covers: spreadsheet R35
void TestEachOfTheGridRolesIsRequired() {
  for (const std::string_view role :
       {"grid.fill", "grid.fill.disabled", "grid.line", "grid.header.fill",
        "grid.header.text", "grid.header.selected", "grid.selection"}) {
    ExpectSays(role, Lacking({RoleLine(role, "ink")}),
               std::string(role) + ": missing role");
  }
}

// Covers: spreadsheet R35: each grid role is the token the design names, so
// each is the colour of a role that already names that token.
void TestTheShippedThemeMapsTheGridRolesToTheirTokens() {
  // jscpd:ignore-start (each test loads the shipped theme)
  const auto theme = LoadTheme(solibre::display::testing::ShippedThemeText());
  Expect(theme.has_value());
  if (!theme.has_value()) {
    return;
  }
  const auto light = Resolve(*theme, Variant::kLight);
  const auto dark = Resolve(*theme, Variant::kDark);
  const std::array<std::pair<ColourRole, ColourRole>, 7> same = {{
      {ColourRole::kGridFill, ColourRole::kFieldFill},
      {ColourRole::kGridLine, ColourRole::kCardBorder},
      {ColourRole::kGridHeaderFill, ColourRole::kCardFill},
      {ColourRole::kGridHeaderText, ColourRole::kTextSecondary},
      {ColourRole::kGridHeaderSelected, ColourRole::kFieldSelection},
      // The selected cell's frame is the accent, as the focus ring was before
      // the orange `focus` token (toolkit-showcase R45).
      {ColourRole::kGridSelection, ColourRole::kButtonFill},
      {ColourRole::kGridFillDisabled, ColourRole::kFieldFillDisabled},
  }};
  for (const auto *variant : {&light, &dark}) {
    for (const auto &[role, named] : same) {
      Expect(variant->At(role) == variant->At(named));
    }
  }
  // jscpd:ignore-end
}

// Covers: canvas-slider R19
void TestEachOfTheSliderRolesIsRequired() {
  for (const std::string_view role :
       {"slider.track", "slider.track.disabled", "slider.fill",
        "slider.fill.hover", "slider.fill.pressed", "slider.fill.disabled",
        "slider.knob", "slider.knob.disabled", "slider.knob.border",
        "slider.knob.border.hover", "slider.knob.border.pressed",
        "slider.knob.border.disabled"}) {
    ExpectSays(role, Lacking({RoleLine(role, "ink")}),
               std::string(role) + ": missing role");
  }
}

// Covers: canvas-slider R19: each slider role is the token the spec's table
// names, so each is the color of a role that already names that token.
void TestTheShippedThemeMapsTheSliderRolesToTheirTokens() {
  // jscpd:ignore-start (each test loads the shipped theme)
  const auto theme = LoadTheme(solibre::display::testing::ShippedThemeText());
  Expect(theme.has_value());
  if (!theme.has_value()) {
    return;
  }
  const auto light = Resolve(*theme, Variant::kLight);
  const auto dark = Resolve(*theme, Variant::kDark);
  const std::array<std::pair<ColourRole, ColourRole>, 12> same = {{
      {ColourRole::kSliderTrack, ColourRole::kSeparator},
      {ColourRole::kSliderTrackDisabled, ColourRole::kSwitchTrackDisabled},
      {ColourRole::kSliderFill, ColourRole::kSwitchTrackOn},
      {ColourRole::kSliderFillHover, ColourRole::kSwitchTrackOnHover},
      {ColourRole::kSliderFillPressed, ColourRole::kSwitchTrackOnPressed},
      {ColourRole::kSliderFillDisabled, ColourRole::kSwitchTrackOnDisabled},
      {ColourRole::kSliderKnob, ColourRole::kSwitchKnob},
      {ColourRole::kSliderKnobDisabled, ColourRole::kSwitchKnobDisabled},
      {ColourRole::kSliderKnobBorder, ColourRole::kChoiceBorder},
      {ColourRole::kSliderKnobBorderHover, ColourRole::kSwitchTrackOnHover},
      {ColourRole::kSliderKnobBorderPressed, ColourRole::kSwitchTrackOnPressed},
      {ColourRole::kSliderKnobBorderDisabled,
       ColourRole::kChoiceBorderDisabled},
  }};
  for (const auto *variant : {&light, &dark}) {
    for (const auto &[role, named] : same) {
      Expect(variant->At(role) == variant->At(named));
    }
  }
  // jscpd:ignore-end
}

// Covers: slider-follow-ups R14
void TestEachOfTheTickMarkRolesIsRequired() {
  for (const std::string_view role :
       {"slider.tick", "slider.tick.disabled", "slider.tick.medium",
        "slider.tick.medium.disabled", "slider.tick.faint",
        "slider.tick.faint.disabled"}) {
    ExpectSays(role, Lacking({RoleLine(role, "ink")}),
               std::string(role) + ": missing role");
  }
}

// Covers: slider-follow-ups R14: each tick mark role is the token the spec's
// table names, so each is the color of a role that already names that token.
void TestTheShippedThemeMapsTheTickMarkRolesToTheirTokens() {
  // jscpd:ignore-start (each test loads the shipped theme)
  const auto theme = LoadTheme(solibre::display::testing::ShippedThemeText());
  Expect(theme.has_value());
  if (!theme.has_value()) {
    return;
  }
  const auto light = Resolve(*theme, Variant::kLight);
  const auto dark = Resolve(*theme, Variant::kDark);
  const std::array<std::pair<ColourRole, ColourRole>, 6> same = {{
      {ColourRole::kSliderTick, ColourRole::kSliderKnobBorder},
      {ColourRole::kSliderTickDisabled, ColourRole::kChoiceBorderDisabled},
      {ColourRole::kSliderTickMedium, ColourRole::kSwitchTrackHover},
      {ColourRole::kSliderTickMediumDisabled, ColourRole::kSwitchTrackDisabled},
      {ColourRole::kSliderTickFaint, ColourRole::kSeparator},
      {ColourRole::kSliderTickFaintDisabled, ColourRole::kSwitchTrackDisabled},
  }};
  for (const auto *variant : {&light, &dark}) {
    for (const auto &[role, named] : same) {
      Expect(variant->At(role) == variant->At(named));
    }
  }
  // jscpd:ignore-end
}

// Covers: toolkit-parts R28, R38, R72
void TestEachOfTheSeparatorDestructiveAndLinkRolesIsRequired() {
  for (const std::string_view role :
       {"separator", "button.destructive.fill", "button.destructive.fill.hover",
        "button.destructive.fill.pressed", "button.destructive.text",
        "link.text", "link.visited"}) {
    ExpectSays(role, Lacking({RoleLine(role, "ink")}),
               std::string(role) + ": missing role");
  }
}

// Covers: toolkit-parts R28, R38, R72: the shipped theme's colors for them.
void TestTheShippedThemeHasTheSeparatorDestructiveAndLinkRoles() {
  // jscpd:ignore-start (each test loads the shipped theme)
  const auto theme = LoadTheme(solibre::display::testing::ShippedThemeText());
  Expect(theme.has_value());
  if (!theme.has_value()) {
    return;
  }
  const auto light = Resolve(*theme, Variant::kLight);
  const auto dark = Resolve(*theme, Variant::kDark);
  // jscpd:ignore-end
  for (const auto *variant : {&light, &dark}) {
    Expect(variant->At(ColourRole::kSeparator) ==
           variant->At(ColourRole::kCardBorder));
    Expect(variant->At(ColourRole::kButtonDestructiveText) ==
           variant->At(ColourRole::kButtonText));
  }
  Expect(light.At(ColourRole::kButtonDestructiveFill) ==
         (Colour{.red = 0xd2, .green = 0x3f, .blue = 0x31, .alpha = 255}));
  Expect(dark.At(ColourRole::kButtonDestructiveFill) ==
         (Colour{.red = 0xe5, .green = 0x53, .blue = 0x4b, .alpha = 255}));
  Expect(light.At(ColourRole::kLinkText) ==
         (Colour{.red = 0x1f, .green = 0x5b, .blue = 0xd6, .alpha = 255}));
  Expect(dark.At(ColourRole::kLinkText) ==
         (Colour{.red = 0x6f, .green = 0xa0, .blue = 0xf5, .alpha = 255}));
  Expect(light.At(ColourRole::kLinkVisited) ==
         (Colour{.red = 0x7a, .green = 0x3f, .blue = 0xc4, .alpha = 255}));
  Expect(dark.At(ColourRole::kLinkVisited) ==
         (Colour{.red = 0xb4, .green = 0x8c, .blue = 0xf0, .alpha = 255}));
  // The hover is the fill 10% lighter, the pressed 10% darker: a mix with
  // white or with black.
  Expect(light.At(ColourRole::kButtonDestructiveFillHover) ==
         (Colour{.red = 0xd6, .green = 0x52, .blue = 0x46, .alpha = 255}));
  Expect(light.At(ColourRole::kButtonDestructiveFillPressed) ==
         (Colour{.red = 0xbd, .green = 0x39, .blue = 0x2c, .alpha = 255}));
  Expect(dark.At(ColourRole::kButtonDestructiveFillHover) ==
         (Colour{.red = 0xe8, .green = 0x64, .blue = 0x5d, .alpha = 255}));
  Expect(dark.At(ColourRole::kButtonDestructiveFillPressed) ==
         (Colour{.red = 0xce, .green = 0x4b, .blue = 0x43, .alpha = 255}));
}

// Covers: toolkit-showcase R45, Stock widgets: every focus ring and focused
// field border resolves to the one token `focus`, orange in each variant.
void TestTheShippedThemesFocusRingAndFocusedBorderAreTheFocusToken() {
  // jscpd:ignore-start (each test loads the shipped theme)
  const auto theme = LoadTheme(solibre::display::testing::ShippedThemeText());
  Expect(theme.has_value());
  if (!theme.has_value()) {
    return;
  }
  const auto light = Resolve(*theme, Variant::kLight);
  const auto dark = Resolve(*theme, Variant::kDark);
  // jscpd:ignore-end
  Expect(light.At(ColourRole::kFocusRing) ==
         (Colour{.red = 0xc8, .green = 0x5a, .blue = 0x00, .alpha = 255}));
  Expect(dark.At(ColourRole::kFocusRing) ==
         (Colour{.red = 0xf5, .green = 0xa0, .blue = 0x4a, .alpha = 255}));
  for (const auto *variant : {&light, &dark}) {
    Expect(variant->At(ColourRole::kFieldBorderFocus) ==
           variant->At(ColourRole::kFocusRing));
    Expect(variant->At(ColourRole::kFocusRing) !=
           variant->At(ColourRole::kButtonFill));
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheShippedThemesFocusRingAndFocusedBorderAreTheFocusToken();
  TestTheShippedThemeHasTheAdditions();
  TestTheShippedThemeHasTheDesktopsRoles();
  TestEachOfTheTextEditorsRolesIsRequired();
  TestTheShippedThemeHasTheTextEditorsRoles();
  TestEachOfTheSwitchRolesIsRequired();
  TestTheShippedThemeMapsTheSwitchRolesToTheirTokens();
  TestEachOfTheGridRolesIsRequired();
  TestTheShippedThemeMapsTheGridRolesToTheirTokens();
  TestEachOfTheSeparatorDestructiveAndLinkRolesIsRequired();
  TestTheShippedThemeHasTheSeparatorDestructiveAndLinkRoles();
  TestEachOfTheSliderRolesIsRequired();
  TestTheShippedThemeMapsTheSliderRolesToTheirTokens();
  TestEachOfTheTickMarkRolesIsRequired();
  TestTheShippedThemeMapsTheTickMarkRolesToTheirTokens();
  TestEachOfTheDesktopsRolesIsRequired();
  TestTheDesktopsRolesAreReportedAfterTheOthersInTheirOrder();
  TestUpToSevenFallbacksAreReadInOrderAndListedAfterTheTokensFiles();
  TestAnEighthOrARepeatedFallbackIsMalformed();
  TestAFallbackNodeNeedsExactlyItsBundleAndFile();
  TestFallbackFilesCountTowardsTheEightDistinctFiles();
  TestTheThemeAdditionsAreRequiredAfterTheScenesRoles();
  TestADurationRoleNamesADurationToken();
  TestResolveGivesTheScrollBarWidthAndEachDuration();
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
  TestTheSharedDisabledColourReadsAgainstThePanelInBothVariants();
  TestResolveGivesEachFontRoleItsTokensIdAmongTheSortedNames();
  TestAFileOver64KiBIsTooLargeWhateverItHolds();
  TestTheNinthDistinctFontFileIsTooMany();
  TestTheFilesAreGivenInTheOrderTheirTokensFirstNameThem();
  TestTheSameFileInTwoBundlesIsTwoFiles();
  return check_status();
}
