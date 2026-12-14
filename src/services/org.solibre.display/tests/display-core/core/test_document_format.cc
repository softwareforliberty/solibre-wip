// Covers: spreadsheet R31
//
// A path's format: csv when its last segment ends in `.csv`, in any case, else
// text; and the set of formats a manifest's `opens` lists.
#include "core/document_format.h"

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::display::DocumentFormat;
using solibre::display::DocumentFormats;
using solibre::display::FormatOf;
using solibre::testing::Expect;

void TestAPathEndingInCsvInAnyCaseIsCsv() {
  Expect(FormatOf("/users/user/sums.csv") == DocumentFormat::kCsv);
  Expect(FormatOf("/users/user/SUMS.CSV") == DocumentFormat::kCsv);
  Expect(FormatOf("/users/user/a.CsV") == DocumentFormat::kCsv);
  Expect(FormatOf("a.csv") == DocumentFormat::kCsv);
  Expect(FormatOf(".csv") == DocumentFormat::kCsv);
  Expect(FormatOf("/a.b.csv") == DocumentFormat::kCsv);
}

void TestAnyOtherPathIsText() {
  Expect(FormatOf("/users/user/notes.txt") == DocumentFormat::kText);
  Expect(FormatOf("/users/user/notes") == DocumentFormat::kText);
  Expect(FormatOf("/users/user/csv") == DocumentFormat::kText);
  Expect(FormatOf("/users/user/a.csv.txt") == DocumentFormat::kText);
  Expect(FormatOf("/users/user/a.csvx") == DocumentFormat::kText);
  Expect(FormatOf("/users/user/acsv") == DocumentFormat::kText);
  Expect(FormatOf("") == DocumentFormat::kText);
  Expect(FormatOf("/") == DocumentFormat::kText);
}

// Only the last segment counts.
void TestAFolderNamedCsvDoesNotMakeItsFilesCsv() {
  Expect(FormatOf("/users/user/old.csv/notes.txt") == DocumentFormat::kText);
  Expect(FormatOf("/users/user/old.csv/") == DocumentFormat::kText);
  Expect(FormatOf("/users/user/old.txt/a.csv") == DocumentFormat::kCsv);
}

void TestASetHoldsEachFormatOnceAndStartsEmpty() {
  DocumentFormats formats;
  Expect(formats.Empty());
  Expect(!formats.Has(DocumentFormat::kText) &&
         !formats.Has(DocumentFormat::kCsv));
  Expect(formats.Add(DocumentFormat::kCsv));
  Expect(!formats.Empty() && formats.Has(DocumentFormat::kCsv) &&
         !formats.Has(DocumentFormat::kText));
  // A second Add of the same format says it was there, and changes nothing.
  Expect(!formats.Add(DocumentFormat::kCsv));
  Expect(formats.Has(DocumentFormat::kCsv) &&
         !formats.Has(DocumentFormat::kText));
  Expect(formats.Add(DocumentFormat::kText));
  Expect(formats.Has(DocumentFormat::kText) &&
         formats.Has(DocumentFormat::kCsv));
}

void TestTwoSetsAreEqualWhenTheyHoldTheSameFormats() {
  DocumentFormats one;
  DocumentFormats two;
  Expect(one == two);
  static_cast<void>(one.Add(DocumentFormat::kText));
  Expect(one != two);
  static_cast<void>(two.Add(DocumentFormat::kText));
  Expect(one == two);
}

}  // namespace

int main() {
  TestAPathEndingInCsvInAnyCaseIsCsv();
  TestAnyOtherPathIsText();
  TestAFolderNamedCsvDoesNotMakeItsFilesCsv();
  TestASetHoldsEachFormatOnceAndStartsEmpty();
  TestTwoSetsAreEqualWhenTheyHoldTheSameFormats();
  return check_status();
}
