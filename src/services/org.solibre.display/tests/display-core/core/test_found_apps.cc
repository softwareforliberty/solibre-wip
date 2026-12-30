// Covers: desktop R6, text-editor R13, system-settings R7, spreadsheet R31
//
// The finding of apps: R6's lines one case each, byte order from unsorted
// entries, precedence, duplicates, the limit of 16 and the dock order.
#include "core/document_format.h"
#include "core/found_apps.h"

#include <cstddef>
#include <expected>
#include <string>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// The counts are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::BundleEntry;
using solibre::display::BundleRoot;
using solibre::display::DocumentFormat;
using solibre::display::FindApps;
using solibre::display::Found;
using solibre::display::FoundApp;
using solibre::display::RootPaths;
using solibre::testing::Expect;

// The line or the app at `index`, or nothing, so a missing one fails its check
// where it is made.
std::string Line(const Found &found, std::size_t index) {
  return index < found.lines.size() ? found.lines[index] : std::string();
}

std::string Field(const Found &found, std::size_t index,
                  std::string FoundApp::*field) {
  return index < found.apps.Size() ? found.apps.At(index).*field
                                   : std::string();
}

const RootPaths kRoots{.edition = "/system/current/applications",
                       .machine = "/applications"};
const std::string kEdition = "display-core: /system/current/applications/";

std::string Manifest(const std::string &id, const std::string &name) {
  return "app id=\"" + id + "\" name=\"" + name + "\" entry=\"x\"\n";
}

BundleEntry Bundle(BundleRoot root, const std::string &name,
                   const std::string &id, const std::string &app_name) {
  return {.root = root,
          .name = name,
          .folder = true,
          .manifest = Manifest(id, app_name)};
}

BundleEntry Edition(const std::string &name, const std::string &id,
                    const std::string &app_name) {
  return Bundle(BundleRoot::kEdition, name, id, app_name);
}

void TestAnAppRemembersWhichFormatsItOpens() {
  const BundleEntry opener{
      .root = BundleRoot::kEdition,
      .name = "a.app",
      .folder = true,
      .manifest = std::string("app id=\"org.a.one\" name=\"One\" entry=\"x\" "
                              "opens=\"text\"\n")};
  const Found found =
      FindApps({opener, Edition("b.app", "org.a.two", "Two")}, kRoots);
  Expect(found.apps.Size() == 2);
  Expect(found.apps.At(0).opens.Has(DocumentFormat::kText) &&
         !found.apps.At(0).opens.Has(DocumentFormat::kCsv));
  Expect(found.apps.At(1).opens.Empty());
  const BundleEntry bad{
      .root = BundleRoot::kEdition,
      .name = "c.app",
      .folder = true,
      .manifest = std::string("app id=\"org.a.c\" name=\"C\" entry=\"x\" "
                              "opens=\"image\"\n")};
  const Found refused = FindApps({bad}, kRoots);
  Expect(refused.apps.Size() == 0 && refused.lines.size() == 1);
  Expect(Line(refused, 0) == kEdition + "c.app/manifest.kdl: invalid opens");
  const BundleEntry sheet{
      .root = BundleRoot::kEdition,
      .name = "d.app",
      .folder = true,
      .manifest = std::string("app id=\"org.a.d\" name=\"D\" entry=\"x\" "
                              "opens=\"csv text\"\n")};
  const Found both = FindApps({sheet}, kRoots);
  Expect(both.apps.Size() == 1);
  Expect(both.apps.At(0).opens.Has(DocumentFormat::kText) &&
         both.apps.At(0).opens.Has(DocumentFormat::kCsv));
}

// Covers: toolkit-parts R31: a found app remembers its About values.
void TestAnAppRemembersItsAboutValues() {
  const BundleEntry about{
      .root = BundleRoot::kEdition,
      .name = "a.app",
      .folder = true,
      .manifest =
          std::string("app id=\"org.a.one\" name=\"One\" entry=\"x\" "
                      "version=\"1.2\" website=\"https://one.example\"\n")};
  const Found found =
      FindApps({about, Edition("b.app", "org.a.two", "Two")}, kRoots);
  Expect(found.apps.Size() == 2);
  Expect(found.apps.At(0).about.version == "1.2" &&
         found.apps.At(0).about.website == "https://one.example" &&
         found.apps.At(0).about.build.empty());
  Expect(found.apps.At(1).about.version.empty());
  const BundleEntry bad{
      .root = BundleRoot::kEdition,
      .name = "c.app",
      .folder = true,
      .manifest = std::string("app id=\"org.a.c\" name=\"C\" "
                              "entry=\"x\" website=\"http://c\"\n")};
  const Found refused = FindApps({bad}, kRoots);
  Expect(refused.apps.Size() == 0 && refused.lines.size() == 1);
  Expect(Line(refused, 0) == kEdition + "c.app/manifest.kdl: invalid website");
}

std::string ThemeManifest(const std::string &id) {
  return "app id=\"" + id + "\" name=\"N\" entry=\"x\" rights=\"theme\"\n";
}

BundleEntry Claim(BundleRoot root, const std::string &name,
                  const std::string &id) {
  return {.root = root,
          .name = name,
          .folder = true,
          .manifest = ThemeManifest(id)};
}

void TestOnlyAClaimInTheEditionsBundleHoldsTheThemeRight() {
  const Found found =
      FindApps({Claim(BundleRoot::kEdition, "a.app", "org.a.one"),
                Claim(BundleRoot::kMachine, "b.app", "org.a.two"),
                Edition("c.app", "org.a.three", "Three")},
               kRoots);
  Expect(found.apps.Size() == 3);
  Expect(found.apps.At(0).theme_right);
  Expect(!found.apps.At(1).theme_right);
  Expect(!found.apps.At(2).theme_right);
  // The machine's claim is found and starts as usual, in silence.
  Expect(found.lines.empty());
}

void TestABuiltInIdReplacedFromTheMachineLosesTheThemeRight() {
  const Found found =
      FindApps({Claim(BundleRoot::kEdition, "a.app", "org.a.one"),
                Claim(BundleRoot::kMachine, "a.app", "org.a.one")},
               kRoots);
  Expect(found.apps.Size() == 1);
  Expect(found.apps.At(0).root == BundleRoot::kMachine);
  Expect(!found.apps.At(0).theme_right);
}

void TestAnInvalidRightsSkipsTheBundleWithItsLine() {
  const BundleEntry bad{
      .root = BundleRoot::kEdition,
      .name = "a.app",
      .folder = true,
      .manifest = std::string("app id=\"org.a.one\" name=\"N\" "
                              "entry=\"x\" rights=\"root\"\n")};
  const Found found = FindApps({bad}, kRoots);
  Expect(found.apps.Size() == 0 && found.lines.size() == 1);
  Expect(Line(found, 0) == kEdition + "a.app/manifest.kdl: invalid rights");
}

void TestEachSkippedEntryPrintsOneLineInByteOrder() {
  const BundleEntry link{.root = BundleRoot::kEdition,
                         .name = "link.app",
                         .folder = false,
                         .manifest = {}};
  const BundleEntry bad{.root = BundleRoot::kEdition,
                        .name = "bad.app",
                        .folder = true,
                        .manifest = std::string("other id=\"a.b\"")};
  const BundleEntry missing{
      .root = BundleRoot::kEdition,
      .name = "gone.app",
      .folder = true,
      .manifest = std::unexpected(std::string("No such file"))};
  const Found found = FindApps({link, missing, bad}, kRoots);
  Expect(found.apps.Size() == 0);
  Expect(found.lines.size() == 3);
  Expect(Line(found, 0) == kEdition + "bad.app/manifest.kdl: malformed node");
  Expect(Line(found, 1) == kEdition + "gone.app/manifest.kdl: No such file");
  Expect(Line(found, 2) == kEdition + "link.app: not a bundle folder");
}

void TestAnEntryThatIsNotNamedAppIsSkippedInSilence() {
  const BundleEntry notes{.root = BundleRoot::kEdition,
                          .name = "notes.txt",
                          .folder = false,
                          .manifest = {}};
  const BundleEntry folder{.root = BundleRoot::kEdition,
                           .name = "x.apps",
                           .folder = true,
                           .manifest = {}};
  const Found found = FindApps({notes, folder}, kRoots);
  Expect(found.apps.Size() == 0 && found.lines.empty());
}

void TestANameOver128BytesIsTooLong() {
  const std::string longest = std::string(124, 'a') + ".app";
  const std::string too_long = std::string(125, 'a') + ".app";
  const Found found = FindApps({Edition(longest, "org.a.one", "One"),
                                Edition(too_long, "org.a.two", "Two")},
                               kRoots);
  Expect(found.apps.Size() == 1 &&
         Field(found, 0, &FoundApp::folder) == longest);
  Expect(found.lines.size() == 1);
  Expect(Line(found, 0) == kEdition + too_long + ": name too long");
}

void TestTheMachinesBundleWinsAnIdTheEditionAlsoHas() {
  const Found found = FindApps(
      {Edition("one.app", "org.a.one", "One"),
       Bundle(BundleRoot::kMachine, "one.app", "org.a.one", "One Machine")},
      kRoots);
  Expect(found.apps.Size() == 1);
  Expect(Field(found, 0, &FoundApp::name) == "One Machine");
  Expect(Field(found, 0, &FoundApp::path) == "/applications/one.app");
  Expect(found.lines.size() == 1);
  Expect(Line(found, 0) == kEdition + "one.app/manifest.kdl: duplicate app id");
}

void TestWithinOneFolderTheFirstReadKeepsAnId() {
  const Found found = FindApps({Edition("b.app", "org.a.one", "Second"),
                                Edition("a.app", "org.a.one", "First")},
                               kRoots);
  Expect(found.apps.Size() == 1 && Field(found, 0, &FoundApp::name) == "First");
  Expect(found.lines.size() == 1);
  Expect(Line(found, 0) == kEdition + "b.app/manifest.kdl: duplicate app id");
}

void TestEntriesAreReadInByteOrderWhateverOrderTheyCome() {
  const Found found = FindApps(
      {Edition("b.app", "org.a.b", "B"), Edition("B.app", "org.a.b", "Capital"),
       Edition("a.app", "org.a.a", "A")},
      kRoots);
  // `B.app` sorts before `a.app` and `b.app`, so it is read first.
  Expect(found.apps.Size() == 2);
  Expect(Field(found, 0, &FoundApp::name) == "A" &&
         Field(found, 1, &FoundApp::name) == "Capital");
  Expect(found.lines.size() == 1 &&
         Line(found, 0) == kEdition + "b.app/manifest.kdl: duplicate app id");
}

void TestDockOrderIsFilesThenNamesWithoutCaseThenIds() {
  const Found found = FindApps(
      {Edition("z.app", "org.a.z", "zed"), Edition("b.app", "org.a.b", "Beta"),
       Edition("c.app", "org.a.c", "beta"), Edition("d.app", "org.a.a", "BETA"),
       Edition("f.app", "org.solibre.files", "Zzz Files")},
      kRoots);
  Expect(found.apps.Size() == 5);
  Expect(Field(found, 0, &FoundApp::id) == "org.solibre.files");
  Expect(Field(found, 1, &FoundApp::id) == "org.a.a");
  Expect(Field(found, 2, &FoundApp::id) == "org.a.b");
  Expect(Field(found, 3, &FoundApp::id) == "org.a.c");
  Expect(Field(found, 4, &FoundApp::id) == "org.a.z");
}

void TestOnlyTheLettersOfTheAlphabetAreLowered() {
  // `[` (91) and `{` (123) lie between `Z` and `a`, and `@` (64) before `A`:
  // a lowered `A` sorts after `[`, a lowered `Z` after `a`, and `@` stays.
  const Found found = FindApps(
      {Edition("a.app", "org.a.a", "Alpha"), Edition("b.app", "org.a.b", "[b"),
       Edition("c.app", "org.a.c", "Zulu"),
       Edition("d.app", "org.a.d", "alpha"), Edition("e.app", "org.a.e", "@e")},
      kRoots);
  Expect(found.apps.Size() == 5);
  Expect(Field(found, 0, &FoundApp::name) == "@e");
  Expect(Field(found, 1, &FoundApp::name) == "[b");
  Expect(Field(found, 2, &FoundApp::name) == "Alpha");
  Expect(Field(found, 3, &FoundApp::name) == "alpha");
  Expect(Field(found, 4, &FoundApp::name) == "Zulu");
}

void TestTheEditionsEntriesAreReadBeforeTheMachinesWhateverOrderTheyCome() {
  const BundleEntry edition{.root = BundleRoot::kEdition,
                            .name = "a.app",
                            .folder = true,
                            .manifest = std::string("other id=\"a.b\"")};
  const BundleEntry machine{.root = BundleRoot::kMachine,
                            .name = "a.app",
                            .folder = true,
                            .manifest = std::string("other id=\"a.b\"")};
  const Found found = FindApps({machine, edition}, kRoots);
  Expect(found.lines.size() == 2);
  Expect(Line(found, 0).starts_with(kEdition));
  Expect(Line(found, 1).starts_with("display-core: /applications/"));
}

void TestOnly16AreKeptAndEachOneLeftOutPrintsTheLimit() {
  std::vector<BundleEntry> entries;
  for (std::size_t each = 0; each < 18; ++each) {
    const std::string n = std::to_string(100 + each);
    entries.push_back(Edition(n + ".app", "org.a.n" + n, "App " + n));
  }
  const Found found = FindApps(entries, kRoots);
  Expect(found.apps.Size() == 16);
  Expect(found.lines.size() == 2);
  // Those last in dock order go.
  Expect(Line(found, 0) == kEdition + "117.app/manifest.kdl: too many apps");
  Expect(Line(found, 1) == kEdition + "116.app/manifest.kdl: too many apps");
  Expect(!found.apps.IndexOf("org.a.n117") && found.apps.IndexOf("org.a.n115"));
}

void TestFilesIsKeptWhenItIsThe17th() {
  std::vector<BundleEntry> entries;
  for (std::size_t each = 0; each < 16; ++each) {
    const std::string n = std::to_string(100 + each);
    entries.push_back(Edition(n + ".app", "org.a.n" + n, "App " + n));
  }
  entries.push_back(Edition("zz.app", "org.solibre.files", "Files"));
  const Found found = FindApps(entries, kRoots);
  Expect(found.apps.Size() == 16 &&
         Field(found, 0, &FoundApp::id) == "org.solibre.files");
  Expect(found.lines.size() == 1 &&
         Line(found, 0) == kEdition + "115.app/manifest.kdl: too many apps");
}

void TestIndexOfFindsAnIdOrNothing() {
  const Found found = FindApps(
      {Edition("a.app", "org.a.a", "A"), Edition("b.app", "org.a.b", "B")},
      kRoots);
  Expect(found.apps.IndexOf("org.a.b") == 1);
  Expect(!found.apps.IndexOf("org.a.c"));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnAppRemembersWhichFormatsItOpens();
  TestAnAppRemembersItsAboutValues();
  TestOnlyAClaimInTheEditionsBundleHoldsTheThemeRight();
  TestABuiltInIdReplacedFromTheMachineLosesTheThemeRight();
  TestAnInvalidRightsSkipsTheBundleWithItsLine();
  TestEachSkippedEntryPrintsOneLineInByteOrder();
  TestAnEntryThatIsNotNamedAppIsSkippedInSilence();
  TestANameOver128BytesIsTooLong();
  TestTheMachinesBundleWinsAnIdTheEditionAlsoHas();
  TestWithinOneFolderTheFirstReadKeepsAnId();
  TestEntriesAreReadInByteOrderWhateverOrderTheyCome();
  TestDockOrderIsFilesThenNamesWithoutCaseThenIds();
  TestOnlyTheLettersOfTheAlphabetAreLowered();
  TestTheEditionsEntriesAreReadBeforeTheMachinesWhateverOrderTheyCome();
  TestOnly16AreKeptAndEachOneLeftOutPrintsTheLimit();
  TestFilesIsKeptWhenItIsThe17th();
  TestIndexOfFindsAnIdOrNothing();
  return check_status();
}
