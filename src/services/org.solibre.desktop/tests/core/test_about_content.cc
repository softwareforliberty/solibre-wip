// Covers: desktop R39
//
// What About Solibre and an app's About show.
#include "core/about_content.h"

#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::desktop::AboutContent;
using solibre::desktop::SystemAbout;
using solibre::desktop::SystemInfo;
using solibre::testing::Expect;

void TestAboutSolibreShowsTheEditionAndTheKernel() {
  const AboutContent about = SystemAbout(SystemInfo{
      .edition = "desktop", .release = "6.12.1", .machine = "x86_64"});

  Expect(about.title == "About Solibre");
  Expect(about.heading == "Solibre");
  Expect(about.lines ==
         std::vector<std::string>({"Edition desktop", "Linux 6.12.1 x86_64"}));
}

void TestAboutSolibreLeavesTheEditionLineOutWithNoEdition() {
  const AboutContent about = SystemAbout(
      SystemInfo{.edition = "", .release = "6.12.1", .machine = "x86_64"});

  Expect(about.lines == std::vector<std::string>({"Linux 6.12.1 x86_64"}));
  Expect(about.heading == "Solibre");
}

}  // namespace

int main() {
  TestAboutSolibreShowsTheEditionAndTheKernel();
  TestAboutSolibreLeavesTheEditionLineOutWithNoEdition();
  return check_status();
}
