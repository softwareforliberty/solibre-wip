// Covers: display-core R17, R18; scene-workers R59, R28; toolkit-demo R19,
// R60
//
// The theme file: every row of the spec's problem table with its `<where>`,
// the order of the whole-file checks and of the names within one, and
// resolving a variant into the roles.
#include "drawing/theme.h"

#include <kdl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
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
      {"one", Lacking({RoleLine("card.gap", "space")}),
       "card.gap: missing role"},
      {"two",
       Lacking(
           {RoleLine("font.title", "plain"), RoleLine("card.border", "ink")}),
       "card.border: missing role"},
      {"colour before font",
       Lacking({RoleLine("desktop.background", "ink"),
                RoleLine("font.title", "plain")}),
       "desktop.background: missing role"},
      {"radius before spacing",
       Lacking(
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
  ExpectThemes(
      {{"node before whole file",
        With("shadow", Without(RoleLine("card.gap", "space"))),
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

// The relative luminance of a colour, as WCAG 2 defines it.
double Luminance(const Colour &colour) {
  const auto linear = [](std::uint8_t channel) {
    const double value = channel / 255.0;
    return value <= 0.03928 ? value / 12.92
                            : std::pow((value + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * linear(colour.red) + 0.7152 * linear(colour.green) +
         0.0722 * linear(colour.blue);
}

// The contrast ratio of two colours, as WCAG 2 defines it.
double ContrastOf(const Colour &a, const Colour &b) {
  const double lighter = std::max(Luminance(a), Luminance(b));
  const double darker = std::min(Luminance(a), Luminance(b));
  return (lighter + 0.05) / (darker + 0.05);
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
  Expect(light_ink == (Colour{0x8a, 0x93, 0xa3, 255}));
  Expect(dark_ink == (Colour{0x6b, 0x73, 0x86, 255}));
  Expect(std::abs(ContrastOf(light_ink, light.At(ColourRole::kCardFill)) -
                  3.1) < 0.05);
  Expect(std::abs(ContrastOf(dark_ink, dark.At(ColourRole::kCardFill)) - 3.3) <
         0.05);
  Expect(light.At(ColourRole::kButtonFillDisabled) ==
         (Colour{0xcf, 0xd5, 0xe0, 255}));
  Expect(dark.At(ColourRole::kSwitchTrackDisabled) ==
         (Colour{0x2c, 0x33, 0x40, 255}));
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
      {R"(fallback)", kMalformed},
      {R"(fallback "x")", kMalformed},
      {R"(fallback bundle="org.a")", kMalformed},
      {R"(fallback file="a.ttf")", kMalformed},
      {R"(fallback bundle="org.a" file="a.ttf" size=1)", kMalformed},
      {R"(fallback bundle="org.a" file="a.ttf" { })", kMalformed},
      {R"(fallback bundle="org" file="a.ttf")", kMalformed},
      {R"(fallback bundle="org.a" file="a/b.ttf")", kMalformed},
      {R"(fallback bundle="org.a" file=3)", kMalformed},
      {R"((t)fallback bundle="org.a" file="a.ttf")", kMalformed},
      {R"(fallback bundle="org.a" file="a.ttf")", "ok"},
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
      {"a new colour", Lacking({RoleLine("field.caret", "ink")}),
       "field.caret: missing role"},
      {"the spacing", Lacking({RoleLine("scroll.bar.width", "space")}),
       "scroll.bar.width: missing role"},
      {"a duration", Lacking({RoleLine("motion.fade", "quick")}),
       "motion.fade: missing role"},
      {"the scene's font first",
       Lacking(
           {RoleLine("focus.ring", "ink"), RoleLine("font.title", "plain")}),
       "font.title: missing role"},
      {"the scene's spacing before a new colour",
       Lacking(
           {RoleLine("progress.bar", "ink"), RoleLine("card.gap", "space")}),
       "card.gap: missing role"},
      {"new colours before the spacing",
       Lacking({RoleLine("scroll.bar.width", "space"),
                RoleLine("list.row.fill", "ink")}),
       "list.row.fill: missing role"},
      {"the spacing before the durations",
       Lacking({RoleLine("motion.state", "quick"),
                RoleLine("scroll.bar.width", "space")}),
       "scroll.bar.width: missing role"},
      {"durations in the table's order",
       Lacking({RoleLine("motion.progress", "quick"),
                RoleLine("motion.scroll", "quick")}),
       "motion.scroll: missing role"},
  });
}

// Covers: toolkit-demo R60
void TestADurationRoleNamesADurationToken() {
  ExpectThemes({
      {"a colour",
       Replaced(RoleLine("motion.fade", "quick"),
                RoleLine("motion.fade", "ink")),
       "motion.fade: unknown token ink"},
      {"a spacing",
       Replaced(RoleLine("motion.fade", "quick"),
                RoleLine("motion.fade", "space")),
       "motion.fade: unknown token space"},
      {"a duration for the spacing role",
       Replaced(RoleLine("scroll.bar.width", "space"),
                RoleLine("scroll.bar.width", "quick")),
       "scroll.bar.width: unknown token quick"},
      {"an unknown token",
       Replaced(RoleLine("motion.state", "quick"),
                RoleLine("motion.state", "slow")),
       "motion.state: unknown token slow"},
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
      {"after the scene's colours",
       Lacking({RoleLine("menubar.fill", "ink"),
                RoleLine("desktop.background", "ink")}),
       "desktop.background: missing role"},
      {"after toolkit-demo's colours",
       Lacking(
           {RoleLine("menubar.fill", "ink"), RoleLine("progress.bar", "ink")}),
       "progress.bar: missing role"},
      {"in the table's order",
       Lacking(
           {RoleLine("dock.active", "ink"), RoleLine("menu.separator", "ink")}),
       "menu.separator: missing role"},
      {"the fonts with the fonts",
       Lacking({RoleLine("font.menu.app", "plain"),
                RoleLine("font.body", "plain")}),
       "font.body: missing role"},
      {"the menu font before the new colours",
       Lacking(
           {RoleLine("menubar.fill", "ink"), RoleLine("font.menu", "plain")}),
       "font.menu: missing role"},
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
  Expect(light.At(ColourRole::kDockActive) == (Colour{0x2f, 0xa8, 0x4f, 255}));
  Expect(dark.At(ColourRole::kDockActive) == (Colour{0x3c, 0xc4, 0x63, 255}));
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
  const std::array<std::pair<ColourRole, ColourRole>, 10> same = {{
      {ColourRole::kSwitchTrack, ColourRole::kCardBorder},
      {ColourRole::kSwitchTrackHover, ColourRole::kWindowBorder},
      {ColourRole::kSwitchTrackPressed, ColourRole::kTextSecondary},
      {ColourRole::kSwitchTrackOn, ColourRole::kButtonFill},
      {ColourRole::kSwitchTrackOnHover, ColourRole::kButtonFillHover},
      {ColourRole::kSwitchTrackOnPressed, ColourRole::kButtonFillPressed},
      {ColourRole::kSwitchTrackDisabled, ColourRole::kButtonFillDisabled},
      {ColourRole::kSwitchTrackOnDisabled, ColourRole::kButtonFillDisabled},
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
         (Colour{0xd2, 0x3f, 0x31, 255}));
  Expect(dark.At(ColourRole::kButtonDestructiveFill) ==
         (Colour{0xe5, 0x53, 0x4b, 255}));
  Expect(light.At(ColourRole::kLinkText) == (Colour{0x1f, 0x5b, 0xd6, 255}));
  Expect(dark.At(ColourRole::kLinkText) == (Colour{0x6f, 0xa0, 0xf5, 255}));
  Expect(light.At(ColourRole::kLinkVisited) == (Colour{0x7a, 0x3f, 0xc4, 255}));
  Expect(dark.At(ColourRole::kLinkVisited) == (Colour{0xb4, 0x8c, 0xf0, 255}));
  // The hover is the fill 10% lighter, the pressed 10% darker: a mix with
  // white or with black.
  Expect(light.At(ColourRole::kButtonDestructiveFillHover) ==
         (Colour{0xd6, 0x52, 0x46, 255}));
  Expect(light.At(ColourRole::kButtonDestructiveFillPressed) ==
         (Colour{0xbd, 0x39, 0x2c, 255}));
  Expect(dark.At(ColourRole::kButtonDestructiveFillHover) ==
         (Colour{0xe8, 0x64, 0x5d, 255}));
  Expect(dark.At(ColourRole::kButtonDestructiveFillPressed) ==
         (Colour{0xce, 0x4b, 0x43, 255}));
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
  Expect(light.At(ColourRole::kFocusRing) == (Colour{0xc8, 0x5a, 0x00, 255}));
  Expect(dark.At(ColourRole::kFocusRing) == (Colour{0xf5, 0xa0, 0x4a, 255}));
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
