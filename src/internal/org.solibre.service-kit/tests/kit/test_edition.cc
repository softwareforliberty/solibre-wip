// Covers: desktop R39, Assumptions (the edition id); file-tracking R27
//
// The edition id read from a kernel command line.
#include "kit/edition.h"

#include "../../../../../tests/support/check.h"

namespace {

using solibre::kit::EditionOf;

void TestTheEditionIsTheValueOfSolibreEdition() {
  CHECK(EditionOf("solibre.edition=desktop") == "desktop");
  CHECK(EditionOf("ro quiet solibre.edition=minimal root=/dev/sda1") ==
        "minimal");
  CHECK(EditionOf("solibre.edition=desktop\n") == "desktop");
}

void TestTheLastSolibreEditionWins() {
  CHECK(EditionOf("solibre.edition=a solibre.edition=b") == "b");
  CHECK(EditionOf("solibre.edition=a x solibre.edition= y").empty());
}

void TestNoEditionGivesEmpty() {
  CHECK(EditionOf("").empty());
  CHECK(EditionOf("quiet ro").empty());
  CHECK(EditionOf("solibre.edition=").empty());
}

void TestOnlyAWholeWordIsTheKey() {
  CHECK(EditionOf("xsolibre.edition=a").empty());
  CHECK(EditionOf("solibre.editionx=a").empty());
  CHECK(EditionOf("a=solibre.edition=b").empty());
}

}  // namespace

int main() {
  TestTheEditionIsTheValueOfSolibreEdition();
  TestTheLastSolibreEditionWins();
  TestNoEditionGivesEmpty();
  TestOnlyAWholeWordIsTheKey();
  return check_status();
}
