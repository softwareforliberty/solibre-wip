// Covers: desktop R5, text-editor R13, system-settings R7, spreadsheet R31
//
// An app's manifest: each property's rule and each problem's words.
#include "core/document_format.h"
#include "core/manifest.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// The sizes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::DocumentFormat;
using solibre::display::DocumentFormats;
using solibre::display::IsBundleId;
using solibre::display::ParseManifest;
using solibre::testing::Expect;

using Properties = std::vector<std::pair<std::string, std::string>>;

// `value` as KDL text, in quotes.
std::string Quoted(std::string_view value) {
  std::string text(1, '"');
  text += value;
  text += '"';
  return text;
}

// An `app` node with these properties, each a string.
std::string Node(const Properties &properties) {
  std::string text = "app";
  for (const auto &[name, value] : properties) {
    text += ' ';
    text += name;
    text += '=';
    text += Quoted(value);
  }
  text += '\n';
  return text;
}

// The properties of a good manifest, with the one called `name` (if any) set
// to `value`.
Properties With(const std::string &name, const std::string &value) {
  Properties properties{{"id", "a.b"}, {"name", "N"}, {"entry", "e"}};
  for (auto &property : properties) {
    if (property.first == name) {
      property.second = value;
    }
  }
  return properties;
}

Properties Without(const std::string &name) {
  Properties properties = With("", "");
  std::erase_if(properties, [&name](const auto &property) {
    return property.first == name;
  });
  return properties;
}

std::string Problem(const std::string &text) {
  const auto parsed = ParseManifest(text);
  Expect(!parsed.has_value());
  return parsed ? std::string() : parsed.error();
}

void TestAManifestHoldsOneAppNodeWithItsProperties() {
  const auto manifest = ParseManifest(Node({{"id", "org.solibre.files"},
                                            {"name", "Files"},
                                            {"entry", "files"},
                                            {"icon", "i"}}));
  Expect(manifest.has_value() && manifest->id == "org.solibre.files" &&
         manifest->name == "Files" && manifest->entry == "files" &&
         manifest->icon == "i");
}

void TestTheIconIsOptional() {
  const auto manifest = ParseManifest(Node(With("", "")));
  Expect(manifest.has_value() && manifest->icon.empty());
}

// The set `opens` lists, or the problem.
DocumentFormats OpensOf(const std::string &value) {
  Properties properties = With("", "");
  properties.emplace_back("opens", value);
  const auto manifest = ParseManifest(Node(properties));
  Expect(manifest.has_value());
  return manifest ? manifest->opens : DocumentFormats{};
}

void TestOpensIsOptionalAndHoldsNoFormatWhenAbsent() {
  const auto none = ParseManifest(Node(With("", "")));
  Expect(none.has_value() && none->opens.Empty());
}

void TestOpensListsOneOrMoreOfTextAndCsv() {
  const DocumentFormats text = OpensOf("text");
  Expect(text.Has(DocumentFormat::kText) && !text.Has(DocumentFormat::kCsv));
  const DocumentFormats csv = OpensOf("csv");
  Expect(!csv.Has(DocumentFormat::kText) && csv.Has(DocumentFormat::kCsv));
  const DocumentFormats both = OpensOf("text csv");
  Expect(both.Has(DocumentFormat::kText) && both.Has(DocumentFormat::kCsv));
  Expect(OpensOf("csv text") == both);
}

void TestAnOpensThatIsNotAListOfTextAndCsvIsInvalid() {
  for (const std::string bad :
       {"", "Text", "image", "text ", " text", "text  csv", "text,csv",
        "text csv ", "csv\ttext", "text text", "csv csv", "text csv text",
        "textcsv", "csv image", "CSV"}) {
    Properties other = With("", "");
    other.emplace_back("opens", bad);
    Expect(Problem(Node(other)) == "invalid opens");
  }
}

void TestRightsIsOptionalAndThemeIsTheOneValue() {
  const auto none = ParseManifest(Node(With("", "")));
  Expect(none.has_value() && !none->theme_right);
  Properties theme = With("", "");
  theme.emplace_back("rights", "theme");
  const auto claims = ParseManifest(Node(theme));
  Expect(claims.has_value() && claims->theme_right);
  for (const std::string bad : {"", "Theme", "all", "theme "}) {
    Properties other = With("", "");
    other.emplace_back("rights", bad);
    Expect(Problem(Node(other)) == "invalid rights");
  }
  Expect(Problem(R"(app id="a.b" name="N" entry="e" rights=7)") ==
         "invalid rights");
}

void TestEachRequiredPropertyIsNamedWhenMissing() {
  Expect(Problem(Node(Without("id"))) == "missing id");
  Expect(Problem(Node(Without("name"))) == "missing name");
  Expect(Problem(Node(Without("entry"))) == "missing entry");
}

void TestTheIdIsABundleId() {
  Expect(IsBundleId("org.solibre.files") && IsBundleId("a.b-c.d1"));
  Expect(!IsBundleId("files") && !IsBundleId("a..b") && !IsBundleId("a.-b"));
  Expect(!IsBundleId("a.b-") && !IsBundleId("a.b--c") && !IsBundleId("A.b"));
  Expect(!IsBundleId("") && !IsBundleId(".a.b") && !IsBundleId("a.b."));
  Expect(Problem(Node(With("id", "a"))) == "invalid id");
  // An id that isn't a string is invalid, not missing.
  Expect(Problem(R"(app id=7 name="N" entry="e")") == "invalid id");
}

void TestTheNameIsOneToSixtyFourBytesOfDisplayText() {
  Expect(Problem(Node(With("name", ""))) == "invalid name");
  Expect(Problem(Node(With("name", std::string(65, 'n')))) == "invalid name");
  Expect(Problem(Node(With("name", R"(a\u{202e}b)"))) == "invalid name");
  Expect(Problem(Node(With("name", R"(a\nb)"))) == "invalid name");
  Expect(ParseManifest(Node(With("name", std::string(64, 'n')))).has_value());
}

void TestTheEntryAndIconAreOneFileName() {
  const std::vector<std::string> bad_names{"", ".", "..", "a/b",
                                           std::string(256, 'e')};
  for (const std::string &bad : bad_names) {
    Expect(Problem(Node(With("entry", bad))) == "invalid entry");
    Properties with_icon = With("", "");
    with_icon.emplace_back("icon", bad);
    Expect(Problem(Node(with_icon)) == "invalid icon");
  }
  Properties longest = With("entry", std::string(255, 'e'));
  longest.emplace_back("icon", std::string(255, 'i'));
  Expect(ParseManifest(Node(longest)).has_value());
}

void TestAnUnknownPropertyIsNamed() {
  Properties properties = With("", "");
  properties.emplace_back("x", "1");
  Expect(Problem(Node(properties)) == "unknown property x");
}

void TestOnlyOneBareAppNodeIsAManifest() {
  const std::string good = Node(With("", ""));
  Expect(Problem("") == "malformed node");
  Expect(Problem("// nothing\n") == "malformed node");
  Expect(Problem("other" + good.substr(3)) == "malformed node");
  Expect(Problem(good + good) == "malformed node");
  Expect(Problem(R"(app "a" id="a.b" name="N" entry="e")") == "malformed node");
  Expect(Problem(R"(app id="a.b" name="N" entry="e" { })") == "malformed node");
  Expect(Problem("(t)" + good) == "malformed node");
}

void TestTheParsersMessageIsGivenForBrokenKdl() {
  Expect(Problem("app id=").find(':') != std::string::npos);
}

void TestAManifestIsAtMost4KiB() {
  std::string at_limit = Node(With("", ""));
  at_limit.resize(4096, ' ');
  Expect(ParseManifest(at_limit).has_value());
  at_limit += ' ';
  Expect(Problem(at_limit) == "too large");
}

// The About values with a name and one value for each, as the rules allow.
Properties WithAbout() {
  Properties properties = With("", "");
  for (const char *key : {"version", "build", "developer", "summary",
                          "copyright", "license", "credits"}) {
    properties.emplace_back(key, std::string("v-") + key);
  }
  for (const char *key : {"website", "support", "issues"}) {
    properties.emplace_back(key, std::string("https://x.example/") + key);
  }
  return properties;
}

// Covers: toolkit-parts R31
void TestTheAboutValuesAreReadAndEachIsOptional() {
  const auto none = ParseManifest(Node(With("", "")));
  Expect(none.has_value() && none->about.version.empty() &&
         none->about.credits.empty() && none->about.website.empty());
  const auto all = ParseManifest(Node(WithAbout()));
  Expect(all.has_value());
  if (!all) {
    return;
  }
  Expect(all->about.version == "v-version" && all->about.build == "v-build" &&
         all->about.developer == "v-developer" &&
         all->about.summary == "v-summary" &&
         all->about.copyright == "v-copyright" &&
         all->about.license == "v-license" &&
         all->about.credits == "v-credits" &&
         all->about.website == "https://x.example/website" &&
         all->about.support == "https://x.example/support" &&
         all->about.issues == "https://x.example/issues");
}

// The manifest `WithAbout` with `key` set to `value`.
std::string AboutWith(const std::string &key, const std::string &value) {
  Properties properties = With("", "");
  properties.emplace_back(key, value);
  return Node(properties);
}

// Covers: toolkit-parts R31: each value's most, and none is empty.
void TestAnAboutValueOverItsMostOrEmptyIsInvalid() {
  const std::array<std::pair<const char *, std::size_t>, 7> most{
      {{"version", 32},
       {"build", 32},
       {"developer", 64},
       {"summary", 255},
       {"copyright", 128},
       {"license", 64},
       {"credits", 512}}};
  for (const auto &[key, size] : most) {
    Expect(ParseManifest(AboutWith(key, std::string(size, 'a'))).has_value());
    Expect(Problem(AboutWith(key, std::string(size + 1, 'a'))) ==
           std::string("invalid ") + key);
    Expect(Problem(AboutWith(key, "")) == std::string("invalid ") + key);
  }
}

// Covers: toolkit-parts R31: a web address starts `https://`.
void TestAWebAddressStartsWithHttpsAndHoldsMore() {
  for (const char *key : {"website", "support", "issues"}) {
    const std::string name = key;
    Expect(ParseManifest(AboutWith(name, "https://a")).has_value());
    Expect(Problem(AboutWith(name, "http://a.example")) == "invalid " + name);
    Expect(Problem(AboutWith(name, "https://")) == "invalid " + name);
    Expect(Problem(AboutWith(name, "")) == "invalid " + name);
    Expect(ParseManifest(AboutWith(name, "https://" + std::string(247, 'a')))
               .has_value());
    Expect(Problem(AboutWith(name, "https://" + std::string(248, 'a'))) ==
           "invalid " + name);
  }
}

// Covers: toolkit-parts R31: an About value is display text.
void TestAnAboutValueWithAControlCharacterIsInvalid() {
  Expect(Problem(AboutWith("version", "1\\u{7}")) == "invalid version");
}
}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheAboutValuesAreReadAndEachIsOptional();
  TestAnAboutValueOverItsMostOrEmptyIsInvalid();
  TestAWebAddressStartsWithHttpsAndHoldsMore();
  TestAnAboutValueWithAControlCharacterIsInvalid();
  TestAManifestHoldsOneAppNodeWithItsProperties();
  TestTheIconIsOptional();
  TestOpensIsOptionalAndHoldsNoFormatWhenAbsent();
  TestOpensListsOneOrMoreOfTextAndCsv();
  TestAnOpensThatIsNotAListOfTextAndCsvIsInvalid();
  TestRightsIsOptionalAndThemeIsTheOneValue();
  TestEachRequiredPropertyIsNamedWhenMissing();
  TestTheIdIsABundleId();
  TestTheNameIsOneToSixtyFourBytesOfDisplayText();
  TestTheEntryAndIconAreOneFileName();
  TestAnUnknownPropertyIsNamed();
  TestOnlyOneBareAppNodeIsAManifest();
  TestTheParsersMessageIsGivenForBrokenKdl();
  TestAManifestIsAtMost4KiB();
  return check_status();
}
