// Covers: toolkit-parts R33
//
// What the About window says: its title, name and lines from the manifest's
// values and the app's options, the version's three forms, the links, a
// value neither gives left out, and the options' ranges.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include "core/about_lines.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include <solibre/toolkit/types.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
// jscpd:ignore-end

// The numbers are lengths and heights in units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
using solibre::testing::Expect;
using solibre::toolkit::AboutOptions;
using solibre::toolkit::AboutValues;
using solibre::toolkit::detail::AboutLine;
using solibre::toolkit::detail::AboutLines;
using solibre::toolkit::detail::AboutOptionsAreValid;
using solibre::toolkit::detail::kLeastAboutHeight;
using solibre::toolkit::detail::MakeAboutLines;
// jscpd:ignore-end

AboutValues Demo() {
  AboutValues values;
  values.name = "Demo";
  values.id = "org.solibre.demo";
  values.icon = "demo";
  return values;
}

// The text of each line, links as their text and URL.
std::vector<std::string> Texts(const AboutLines &lines) {
  std::vector<std::string> texts;
  texts.reserve(lines.lines.size());
  for (const AboutLine &line : lines.lines) {
    texts.push_back(line.url ? line.text + " " + *line.url : line.text);
  }
  return texts;
}

void TestTheTitleNameAndIconComeFromTheValues() {
  const AboutLines lines = MakeAboutLines(Demo(), {});

  Expect(lines.title == "About Demo" && lines.name == "Demo");
  Expect(lines.icon == "demo");
  Expect(Texts(lines) == std::vector<std::string>{"org.solibre.demo"});
}

void TestEveryValueHasItsLineInTheSpecsOrder() {
  AboutValues values = Demo();
  values.version = "1.2";
  values.build = "45";
  values.developer = "The Solibre project";
  values.summary = "Shows the toolkit.";
  values.copyright = "2026 Solibre";
  values.website = "https://solibre.example/";
  values.support = "https://solibre.example/support";
  values.issues = "https://solibre.example/issues";
  values.license = "GPL-3.0";
  values.credits = "The Solibre project";

  const AboutLines lines = MakeAboutLines(values, {});

  Expect(Texts(lines) ==
         (std::vector<std::string>{
             "Version 1.2 (45)", "The Solibre project", "Shows the toolkit.",
             "org.solibre.demo", "2026 Solibre",
             "Website: https://solibre.example/",
             "Support: https://solibre.example/support",
             "Report an issue: https://solibre.example/issues",
             "License: GPL-3.0", "Credits: The Solibre project"}));
  Expect(lines.lines.at(5).text == "Website:" && lines.lines.at(5).url);
  Expect(!lines.lines.at(0).url && !lines.lines.at(9).url);
  // A link's line of 40 characters or fewer stays on one line, a longer one
  // has its URL under its text.
  Expect(!lines.lines.at(5).stacked && !lines.lines.at(6).stacked);
  Expect(lines.lines.at(7).stacked);
}

void TestTheVersionShowsAsAppKitShowsIt() {
  AboutValues version = Demo();
  version.version = "1.2";
  AboutValues build = Demo();
  build.build = "45";

  Expect(Texts(MakeAboutLines(version, {})).front() == "Version 1.2");
  Expect(Texts(MakeAboutLines(build, {})).front() == "Version 45");
  Expect(Texts(MakeAboutLines(Demo(), {})).front() == "org.solibre.demo");
}

void TestAnOptionReplacesTheManifestsValueAndFillsAGap() {
  AboutValues values = Demo();
  values.version = "1.2";
  AboutOptions options;
  options.name = "Demo Pro";
  options.icon = "pro";
  options.version = "2.0";
  options.license = "MIT";

  const AboutLines lines = MakeAboutLines(values, options);

  Expect(lines.title == "About Demo Pro" && lines.name == "Demo Pro");
  Expect(lines.icon == "pro");
  Expect(Texts(lines) ==
         (std::vector<std::string>{"Version 2.0", "org.solibre.demo",
                                   "License: MIT"}));
}

void TestAnAppWithNoNameIsTitledAbout() {
  const AboutLines lines = MakeAboutLines({}, {});

  Expect(lines.title == "About" && lines.name.empty() && lines.lines.empty());
  Expect(lines.icon.empty());
}

void TestTheHeightIsAtLeastTheLeastAndGrowsWithTheContent() {
  AboutValues longer = Demo();
  longer.credits = std::string(500, 'a');

  Expect(MakeAboutLines({}, {}).height == kLeastAboutHeight);
  Expect(MakeAboutLines(Demo(), {}).height == kLeastAboutHeight);
  Expect(MakeAboutLines(longer, {}).height > kLeastAboutHeight + 200);
}

void TestTheOptionsAreRangedAsTheManifestsValuesAre() {
  AboutOptions options;
  Expect(AboutOptionsAreValid(options));
  options.name = std::string(64, 'a');
  options.version = std::string(32, 'a');
  options.credits = std::string(512, 'a');
  options.website = "https://a.example";
  Expect(AboutOptionsAreValid(options));

  const auto invalid = [](auto set) {
    AboutOptions each;
    set(each);
    return !AboutOptionsAreValid(each);
  };
  Expect(invalid([](AboutOptions &o) { o.name = ""; }));
  Expect(invalid([](AboutOptions &o) { o.name = std::string(65, 'a'); }));
  Expect(invalid([](AboutOptions &o) { o.version = std::string(33, 'a'); }));
  Expect(invalid([](AboutOptions &o) { o.credits = std::string(513, 'a'); }));
  Expect(invalid([](AboutOptions &o) { o.summary = "\xff"; }));
  Expect(invalid([](AboutOptions &o) { o.website = "http://a.example"; }));
  Expect(invalid([](AboutOptions &o) { o.issues = "https://"; }));
  Expect(invalid(
      [](AboutOptions &o) { o.support = "https://" + std::string(248, 'a'); }));
}

void TestALinkIsValidAtEachEndOfItsLengthRange() {
  AboutOptions shortest;
  shortest.website = "https://a";
  AboutOptions longest;
  longest.website = "https://" + std::string(247, 'a');

  Expect(AboutOptionsAreValid(shortest));
  Expect(AboutOptionsAreValid(longest));
}

// Values with a name and the id, and two lines of 30 characters, which a line
// holds: 186 units, and 64 for the two lines.
AboutValues WithTwoFullLines() {
  AboutValues values = Demo();
  values.summary = std::string(30, 'a');
  values.copyright = std::string(30, 'a');
  return values;
}

void TestALineOfTextTakesAHeightPerStartedThirtyCharacters() {
  constexpr int kBase = 250;
  // "Credits: " takes nine of the characters.
  const auto height = [](std::size_t credits) {
    AboutValues values = WithTwoFullLines();
    values.credits = std::string(credits, 'a');
    return MakeAboutLines(values, {}).height;
  };

  Expect(height(21) == kBase + 32);
  Expect(height(22) == kBase + 52);
  Expect(height(51) == kBase + 52);
  Expect(height(52) == kBase + 72);
}

void TestALinksTextAndUrlWrapTogetherUnlessTheyAreStacked() {
  constexpr int kBase = 250;
  const auto height = [](const std::string &url) {
    AboutValues values = WithTwoFullLines();
    values.website = url;
    return MakeAboutLines(values, {}).height;
  };

  // "Website:", a space and the URL: 21 characters, 30 and 31.
  Expect(height("https://" + std::string(4, 'a')) == kBase + 32);
  Expect(height("https://" + std::string(13, 'a')) == kBase + 32);
  Expect(height("https://" + std::string(14, 'a')) == kBase + 52);
  // 40 characters is the most on one line, and 41 stacks the URL, which takes
  // a line of its own.
  Expect(height("https://" + std::string(23, 'a')) == kBase + 52);
  Expect(height("https://" + std::string(24, 'a')) == kBase + 52);
}

void TestALinkStacksOnceItsLineIsOverFortyCharacters() {
  AboutValues values = Demo();
  values.website = "https://" + std::string(23, 'a');
  values.support = "https://" + std::string(24, 'a');

  const AboutLines lines = MakeAboutLines(values, {});

  Expect(!lines.lines.at(1).stacked);
  Expect(lines.lines.at(2).stacked);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheTitleNameAndIconComeFromTheValues();
  TestEveryValueHasItsLineInTheSpecsOrder();
  TestTheVersionShowsAsAppKitShowsIt();
  TestAnOptionReplacesTheManifestsValueAndFillsAGap();
  TestAnAppWithNoNameIsTitledAbout();
  TestTheHeightIsAtLeastTheLeastAndGrowsWithTheContent();
  TestTheOptionsAreRangedAsTheManifestsValuesAre();
  TestALinkIsValidAtEachEndOfItsLengthRange();
  TestALineOfTextTakesAHeightPerStartedThirtyCharacters();
  TestALinksTextAndUrlWrapTogetherUnlessTheyAreStacked();
  TestALinkStacksOnceItsLineIsOverFortyCharacters();
  return check_status();
}
