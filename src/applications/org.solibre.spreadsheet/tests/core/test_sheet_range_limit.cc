// Covers: spreadsheet R3
//
// A sheet's range cells are at most 2,000,000: a formula past it is `#ERROR!`,
// in no index and no cycle, on commit and on opening, and an unchanged commit
// of it is checked again.
#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <solibre/memory/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/sheet.h"
#include "core/value.h"
#include "sheet_fixtures.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

// jscpd:ignore-start (each test names the symbols it uses)
using solibre::memory::FallibleText;
using solibre::memory::HeapMemory;
using solibre::spreadsheet::ErrorCode;
using solibre::spreadsheet::InputRecord;
using solibre::spreadsheet::Sheet;
using solibre::spreadsheet::testing::At;
using solibre::spreadsheet::testing::Typed;
using solibre::testing::Expect;
// jscpd:ignore-end

using Names = std::vector<std::string>;

// 80 formulas in column Z, each over 25,000 cells: 2,000,000 range cells.
void FillToTheLimit(Typed &t) {
  for (int row = 1; row <= 80; ++row) {
    t.Put("Z" + std::to_string(row), "=SUM(A1:Y1000)");
  }
}

bool Has(const Names &names, const std::string &name) {
  return std::ranges::find(names, name) != names.end();
}

void TestEightyFormulasOf25000CellsFillTheLimit() {
  Typed t;
  FillToTheLimit(t);
  Expect(t.sheet().RangeCells() == 2'000'000);
  for (int row = 1; row <= 80; ++row) {
    Expect(t.Num("Z" + std::to_string(row)) == 0);
  }
}

void TestARangeCountsItsCellsEachTimeItIsWrittenAndAReferenceNone() {
  Typed t;
  t.Put("A1", "=SUM(A2:A4)+SUM(A2:A4)+B1");
  Expect(t.sheet().RangeCells() == 6);
  t.Put("A1", "=B1");
  Expect(t.sheet().RangeCells() == 0);
  t.Put("C1", "=SUM(B1:B2)");
  t.Put("C1", "text");
  Expect(t.sheet().RangeCells() == 0);
}

void TestACommitPastTheLimitIsAnErrorAndKeepsItsText() {
  Typed t;
  FillToTheLimit(t);
  t.Put("Z81", "=SUM(A1:Y1000)");
  Expect(t.IsError("Z81", ErrorCode::kParse));
  Expect(t.sheet().Input(At("Z81")) == "=SUM(A1:Y1000)");
  Expect(t.sheet().RangeCells() == 2'000'000);
}

void TestARangeHoldingItselfPastTheLimitIsNotACycle() {
  Typed t;
  FillToTheLimit(t);
  t.Put("A1", "1");
  t.Put("Z81", "=SUM(A1:Z1000)");
  Expect(t.IsError("Z81", ErrorCode::kParse));
  const Names order = t.Put("A1", "2");
  Expect(order.size() == 81);  // A1 and Z1 to Z80, not Z81
  Expect(order.front() == "A1");
  Expect(!Has(order, "Z81"));
  Expect(t.Num("Z80") == 2);
  Expect(t.IsError("Z81", ErrorCode::kParse));
}

void TestAFormulaPastTheLimitReadsNothingSoNothingWakesIt() {
  Typed t;
  FillToTheLimit(t);
  t.Put("Z81", "=SUM(A1:Y1000)");
  Expect(!Has(t.Put("B2", "5"), "Z81"));
  Expect(t.IsError("Z81", ErrorCode::kParse));
}

void TestAnUnchangedCommitIsCheckedAgainAndTakesWhatNowFits() {
  Typed t;
  FillToTheLimit(t);
  t.Put("A1", "3");
  t.Put("Z81", "=SUM(A1:Y1000)");
  Expect(t.IsError("Z81", ErrorCode::kParse));
  // Clearing Z80 frees its cells but doesn't wake Z81 by itself.
  t.Put("Z80", "");
  Expect(t.IsError("Z81", ErrorCode::kParse));
  const auto again = t.sheet().Commit(At("Z81"), "=SUM(A1:Y1000)");
  Expect(again.has_value());
  Expect(again->unchanged);  // no undo step, edited as it was
  Expect(Has(Typed::Names(again->evaluated), "Z81"));
  Expect(t.Num("Z81") == 3);
  Expect(t.sheet().RangeCells() == 2'000'000);
}

void TestAnUnchangedCommitStillPastTheLimitChangesNothing() {
  Typed t;
  FillToTheLimit(t);
  t.Put("Z81", "=SUM(A1:Y1000)");
  const auto again = t.sheet().Commit(At("Z81"), "=SUM(A1:Y1000)");
  Expect(again.has_value());
  Expect(again->unchanged);
  Expect(again->evaluated.empty());
  Expect(again->shown.size() == 1);
  Expect(t.IsError("Z81", ErrorCode::kParse));
}

void TestAnUnchangedCommitOfAnOrdinaryFormulaIsStillSkipped() {
  Typed t;
  t.Put("A1", "=SUM(B1:B3)");
  const auto again = t.sheet().Commit(At("A1"), "=SUM(B1:B3)");
  Expect(again->unchanged);
  Expect(again->evaluated.empty());
}

void TestReplacingAFormulaGivesItsRangeCellsBack() {
  Typed t;
  FillToTheLimit(t);
  t.Put("Z80", "=A1");
  Expect(t.sheet().RangeCells() == 79 * std::int64_t{25000});
  t.Put("Z81", "=SUM(A1:Y1000)");
  Expect(t.Num("Z81") == 0);
  Expect(t.sheet().RangeCells() == 80 * std::int64_t{25000});
  // Two cells over what is left is past it.
  t.Put("Z82", "=SUM(A1:A2)");
  Expect(t.IsError("Z82", ErrorCode::kParse));
}

std::vector<InputRecord> Column(int count, const std::string &input) {
  std::vector<InputRecord> records;
  for (int row = 1; row <= count; ++row) {
    FallibleText text(HeapMemory());
    Expect(text.Assign(input));
    records.push_back(
        {.address = At("Z" + std::to_string(row)), .text = std::move(text)});
  }
  return records;
}

void TestOpeningAFileGivesTheLastFormulaPastTheLimitItsError() {
  std::vector<InputRecord> records = Column(81, "=SUM(A1:Y1000)");
  Sheet sheet = *Sheet::Create(HeapMemory());
  Expect(sheet.LoadAll(records).has_value());
  Expect(sheet.ValueAt(At("Z80")).number == 0);
  Expect(sheet.ValueAt(At("Z81")).IsError());
  Expect(sheet.ValueAt(At("Z81")).error == ErrorCode::kParse);
  Expect(sheet.RangeCells() == 2'000'000);
  Expect(sheet.Input(At("Z81")) == "=SUM(A1:Y1000)");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestEightyFormulasOf25000CellsFillTheLimit();
  TestARangeCountsItsCellsEachTimeItIsWrittenAndAReferenceNone();
  TestACommitPastTheLimitIsAnErrorAndKeepsItsText();
  TestARangeHoldingItselfPastTheLimitIsNotACycle();
  TestAFormulaPastTheLimitReadsNothingSoNothingWakesIt();
  TestAnUnchangedCommitIsCheckedAgainAndTakesWhatNowFits();
  TestAnUnchangedCommitStillPastTheLimitChangesNothing();
  TestAnUnchangedCommitOfAnOrdinaryFormulaIsStillSkipped();
  TestReplacingAFormulaGivesItsRangeCellsBack();
  TestOpeningAFileGivesTheLastFormulaPastTheLimitItsError();
  return check_status();
}
