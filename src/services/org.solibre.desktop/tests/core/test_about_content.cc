// Covers: desktop R39, Assumptions (the edition id)
//
// What About Solibre and an app's About show, and the edition id read from a
// kernel command line.
#include "core/about_content.h"

#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::desktop::AboutContent;
using solibre::desktop::AppAbout;
using solibre::desktop::EditionOf;
using solibre::desktop::SystemAbout;
using solibre::desktop::SystemInfo;
using solibre::testing::Expect;

void TestTheEditionIsTheValueOfSolibreEdition() {
  Expect(EditionOf("solibre.edition=desktop") == "desktop");
  Expect(EditionOf("ro quiet solibre.edition=minimal root=/dev/sda1") ==
         "minimal");
  Expect(EditionOf("solibre.edition=desktop\n") == "desktop");
}

void TestTheLastSolibreEditionWins() {
  Expect(EditionOf("solibre.edition=a solibre.edition=b") == "b");
  Expect(EditionOf("solibre.edition=a x solibre.edition= y").empty());
}

void TestNoEditionGivesEmpty() {
  Expect(EditionOf("").empty());
  Expect(EditionOf("quiet ro").empty());
  Expect(EditionOf("solibre.edition=").empty());
}

void TestOnlyAWholeWordIsTheKey() {
  Expect(EditionOf("xsolibre.edition=a").empty());
  Expect(EditionOf("solibre.editionx=a").empty());
  Expect(EditionOf("a=solibre.edition=b").empty());
}

void TestAboutSolibreShowsTheEditionAndTheKernel() {
  const AboutContent about =
      SystemAbout(SystemInfo{"desktop", "6.12.1", "x86_64"});

  Expect(about.title == "About Solibre");
  Expect(about.heading == "Solibre");
  Expect(!about.app);
  Expect(about.lines ==
         std::vector<std::string>({"Edition desktop", "Linux 6.12.1 x86_64"}));
  Expect(about.icon.empty());
}

void TestAboutSolibreLeavesTheEditionLineOutWithNoEdition() {
  const AboutContent about = SystemAbout(SystemInfo{"", "6.12.1", "x86_64"});

  Expect(about.lines == std::vector<std::string>({"Linux 6.12.1 x86_64"}));
  Expect(about.heading == "Solibre");
}

void TestAnAppsAboutShowsItsNameItsIdAndItsIcon() {
  const AboutContent about = AppAbout("Files", "org.solibre.files",
                                      "/applications/files.app", "files");

  Expect(about.title == "About Files");
  Expect(about.heading == "Files");
  Expect(about.app);
  Expect(about.lines == std::vector<std::string>({"org.solibre.files"}));
  Expect(about.bundle == "/applications/files.app");
  Expect(about.icon == "files");
}

void TestAnAppWithNoIconKeepsItEmptySoTheDesktopsOwnIsDrawn() {
  const AboutContent about = AppAbout("Notes", "org.x.notes", "/b", "");

  Expect(about.app);
  Expect(about.icon.empty());
}

}  // namespace

int main() {
  TestTheEditionIsTheValueOfSolibreEdition();
  TestTheLastSolibreEditionWins();
  TestNoEditionGivesEmpty();
  TestOnlyAWholeWordIsTheKey();
  TestAboutSolibreShowsTheEditionAndTheKernel();
  TestAboutSolibreLeavesTheEditionLineOutWithNoEdition();
  TestAnAppsAboutShowsItsNameItsIdAndItsIcon();
  TestAnAppWithNoIconKeepsItEmptySoTheDesktopsOwnIsDrawn();
  return check_status();
}
