// Covers: spreadsheet R2, R8, R9, R10, R11, R12
//
// The sheet: what a commit classifies and evaluates, which cells a change
// evaluates and in what order, cycles of every shape, opening a whole file,
// and a chain of 26,000.
#include "core/sheet.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <solibre/memory/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/address.h"
#include "core/value.h"
#include "sheet_fixtures.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

// jscpd:ignore-start (each test names the symbols it uses)
using solibre::memory::FallibleText;
using solibre::memory::HeapMemory;
using solibre::spreadsheet::Address;
using solibre::spreadsheet::ErrorCode;
using solibre::spreadsheet::InputRecord;
using solibre::spreadsheet::Sheet;
using solibre::spreadsheet::ValueKind;
using solibre::spreadsheet::testing::At;
using solibre::spreadsheet::testing::Typed;
using solibre::testing::Expect;
// jscpd:ignore-end

using Names = std::vector<std::string>;

void TestAnInputIsClassifiedAndKeptByteForByte() {
  Typed t;
  t.Put("A1", "12");
  t.Put("A2", " 12");
  t.Put("A3", "12 ");
  t.Put("A4", "abc");
  t.Put("A5", "=1+2");
  t.Put("A6", "1e999");
  t.Put("A7", "");
  Expect(t.Num("A1") == 12);
  Expect(t.Str("A2") == " 12");
  Expect(t.Str("A3") == "12 ");
  Expect(t.Str("A4") == "abc");
  Expect(t.Num("A5") == 3);
  Expect(t.Str("A6") == "1e999");
  Expect(t.IsEmpty("A7"));
  Expect(t.sheet().Input(At("A2")) == " 12");
  Expect(t.sheet().Input(At("A5")) == "=1+2");
  Expect(t.sheet().NonEmpty() == 6);
}

void TestAFormulaThatDoesNotParseHasTheValueErrorAndKeepsItsText() {
  Typed t;
  t.Put("A1", "=1+");
  Expect(t.IsError("A1", ErrorCode::kParse));
  Expect(t.sheet().Input(At("A1")) == "=1+");
  t.Put("A2", "=SUM()");
  Expect(t.IsError("A2", ErrorCode::kParse));
  t.Put("A3", "=A1+1");
  Expect(t.IsError("A3", ErrorCode::kParse));
  t.Put("A1", "5");
  Expect(t.Num("A3") == 6);
}

void TestAFormulaWhoseResultIsEmptyHasTheValueZero() {
  Typed t;
  t.Put("B1", "=A1");
  Expect(t.Num("B1") == 0);
  t.Put("A1", "text");
  Expect(t.Str("B1") == "text");
  t.Put("A1", "");
  Expect(t.Num("B1") == 0);
}

void TestClearingACellIsACommitOfNothing() {
  Typed t;
  t.Put("A1", "5");
  t.Put("B1", "=A1+1");
  Expect(t.sheet().Clear(At("A1")).has_value());
  Expect(t.IsEmpty("A1"));
  Expect(t.Num("B1") == 1);
  Expect(t.sheet().NonEmpty() == 1);
}

void TestACommitEvaluatesTheCellAndItsDependentsInOrderAndNoOther() {
  Typed t;
  t.Put("A1", "1");
  t.Put("B1", "=A1*2");
  t.Put("C1", "=B1+1");
  t.Put("D1", "=5");
  Expect(t.Put("A1", "2") == (Names{"A1", "B1", "C1"}));
  Expect(t.Num("B1") == 4 && t.Num("C1") == 5 && t.Num("D1") == 5);
}

void TestACellEvaluatedAfterEveryCellItDependsOnThatChanged() {
  Typed t;
  t.Put("A1", "1");
  t.Put("B1", "=A1+1");
  t.Put("C1", "=A1+B1");
  t.Put("D1", "=C1+B1+A1");
  const Names order = t.Put("A1", "10");
  Expect(order.size() == 4);
  Expect(order == (Names{"A1", "B1", "C1", "D1"}));
  Expect(t.Num("D1") == 11 + 21 + 10);
}

void TestADiamondEvaluatesEachCellOnce() {
  Typed t;
  t.Put("A1", "1");
  t.Put("B1", "=A1");
  t.Put("B2", "=A1");
  t.Put("B3", "=A1");
  t.Put("C1", "=B1+B2+B3");
  const Names order = t.Put("A1", "2");
  Expect(order.size() == 5);
  Expect(order.front() == "A1" && order.back() == "C1");
  Expect(t.Num("C1") == 6);
}

void TestARangeReadsEveryCellOfItEmptyOrNot() {
  Typed t;
  t.Put("D1", "=SUM(A1:B2)");
  Expect(t.Put("B2", "7") == (Names{"B2", "D1"}));
  Expect(t.Num("D1") == 7);
  Expect(t.Put("A1", "1") == (Names{"A1", "D1"}));
  Expect(t.Put("C3", "9") == (Names{"C3"}));
  Expect(t.Num("D1") == 8);
}

void TestAnAggregateOverARangeInTheSameColumnAsItsReaders() {
  Typed t;
  for (int row = 1; row <= 10; ++row) {
    t.Put("A" + std::to_string(row), std::to_string(row));
  }
  t.Put("B1", "=SUM(A1:A10)");
  t.Put("B2", "=SUM(A3:A5)");
  t.Put("B3", "=B1+B2");
  Expect(t.Num("B3") == 55 + 12);
  Expect(t.Put("A4", "100") == (Names{"A4", "B1", "B2", "B3"}));
  Expect(t.Num("B3") == 151 + 108);
  Expect(t.Put("A9", "0") == (Names{"A9", "B1", "B3"}));
}

void TestAFormulaChangedToReadElsewhereNoLongerFollowsTheOld() {
  Typed t;
  t.Put("A1", "1");
  t.Put("A2", "2");
  t.Put("B1", "=A1");
  Expect(t.Put("B1", "=A2") == (Names{"B1"}));
  Expect(t.Put("A1", "5") == (Names{"A1"}));
  Expect(t.Put("A2", "6") == (Names{"A2", "B1"}));
  Expect(t.Num("B1") == 6);
  t.Put("B1", "plain");
  Expect(t.Put("A2", "7") == (Names{"A2"}));
}

void TestACommitOfTheSameInputEvaluatesNothingButSaysSo() {
  Typed t;
  t.Put("A1", "1");
  t.Put("B1", "=A1");
  auto changed = t.sheet().Commit(At("A1"), "1");
  Expect(changed.has_value());
  Expect(changed->unchanged);
  Expect(changed->evaluated.empty());
  Expect(changed->shown.size() == 1);
  Expect(changed->shown[0] == At("A1"));
}

void TestOnlyCellsWhoseValueDiffersMayHaveNewShownText() {
  Typed t;
  t.Put("A1", "5");
  t.Put("B1", "=A1>0");
  t.Put("C1", "=B1+1");
  auto changed = t.sheet().Commit(At("A1"), "6");
  Expect(changed.has_value());
  Expect(changed->evaluated.size() == 3);
  Expect(changed->shown.size() == 1);  // the committed cell alone
  Expect(changed->shown[0] == At("A1"));
  auto flipped = t.sheet().Commit(At("A1"), "-1");
  Expect(flipped->shown.size() == 3);
}

void TestASelfReferenceIsACycle() {
  Typed t;
  t.Put("A1", "=A1");
  Expect(t.IsError("A1", ErrorCode::kCycle));
  t.Put("B1", "=B1+1");
  Expect(t.IsError("B1", ErrorCode::kCycle));
  t.Put("C1", "=SUM(C1:C3)");
  Expect(t.IsError("C1", ErrorCode::kCycle));
}

void TestEveryCellOfALongerCycleIsACycleAndReadersGetTheErrorToo() {
  Typed t;
  t.Put("A1", "=B1");
  t.Put("B1", "=C1");
  t.Put("C1", "=A1");
  Expect(t.IsError("A1", ErrorCode::kCycle));
  Expect(t.IsError("B1", ErrorCode::kCycle));
  Expect(t.IsError("C1", ErrorCode::kCycle));
  t.Put("D1", "=A1+1");
  Expect(t.IsError("D1", ErrorCode::kCycle));
  t.Put("E1", "=IF(1,5,A1)");  // both branches count, but it is not in it
  Expect(t.Num("E1") == 5);
}

void TestBothBranchesOfIfAndEveryCellOfARangeCountForACycle() {
  Typed t;
  t.Put("A1", "=IF(1,5,B1)");
  t.Put("B1", "=A1");
  Expect(t.IsError("A1", ErrorCode::kCycle));
  Expect(t.IsError("B1", ErrorCode::kCycle));
  Typed r;
  r.Put("A1", "=SUM(A2:A5)");
  r.Put("A5", "=A1");
  Expect(r.IsError("A1", ErrorCode::kCycle));
  Expect(r.IsError("A5", ErrorCode::kCycle));
}

void TestAnEditThatEndsACycleRecalculatesEachOfItsCells() {
  Typed t;
  t.Put("A1", "=B1");
  t.Put("B1", "=C1");
  t.Put("C1", "=A1");
  const Names order = t.Put("C1", "7");
  Expect(order.size() == 3);
  Expect(order.front() == "C1");
  Expect(t.Num("A1") == 7 && t.Num("B1") == 7 && t.Num("C1") == 7);
  t.Put("C1", "=A1");
  Expect(t.IsError("B1", ErrorCode::kCycle));
}

void TestTwoSeparateCyclesAndACellJoiningBoth() {
  Typed t;
  t.Put("A1", "=A2");
  t.Put("A2", "=A1");
  t.Put("B1", "=B2");
  t.Put("B2", "=B1");
  t.Put("C1", "=A1+B1");
  Expect(t.IsError("C1", ErrorCode::kCycle));
  t.Put("A2", "1");
  Expect(t.Num("A1") == 1);
  Expect(t.IsError("C1", ErrorCode::kCycle));
  t.Put("B2", "2");
  Expect(t.Num("C1") == 3);
}

void TestAnErrorFlowsThroughDependentsAndRecovers() {
  Typed t;
  t.Put("A1", "=1/0");
  t.Put("B1", "=A1+1");
  t.Put("C1", "=SUM(B1:B2)");
  Expect(t.IsError("C1", ErrorCode::kDivZero));
  t.Put("A1", "1");
  Expect(t.Num("C1") == 2);
}

void TestLoadAllEvaluatesEveryCellInDependencyOrder() {
  const Typed t;
  // The formulas come before what they read.
  const std::string_view inputs[] = {"=B1+C1", "=C1*2", "=D1", "21", "title"};
  const char *const addresses[] = {"A1", "B1", "C1", "D1", "E1"};
  std::vector<InputRecord> records;
  for (int i = 0; i < 5; ++i) {
    FallibleText text(HeapMemory());
    Expect(text.Assign(inputs[i]));
    records.push_back({.address = At(addresses[i]), .text = std::move(text)});
  }
  Sheet sheet = *Sheet::Create(HeapMemory());
  Expect(sheet.LoadAll(records).has_value());
  Expect(sheet.ValueAt(At("D1")).number == 21);
  Expect(sheet.ValueAt(At("C1")).number == 21);
  Expect(sheet.ValueAt(At("B1")).number == 42);
  Expect(sheet.ValueAt(At("A1")).number == 63);
  Expect(sheet.ValueAt(At("E1")).kind == ValueKind::kText);
  Expect(sheet.NonEmpty() == 5);
  Expect(sheet.Input(At("B1")) == "=C1*2");
}

void TestLoadAllMovesTheTextsInAndLeavesTheRecordsEmpty() {
  FallibleText text(HeapMemory());
  Expect(text.Assign("hello"));
  std::vector<InputRecord> records;
  records.push_back({.address = At("B2"), .text = std::move(text)});
  Sheet sheet = *Sheet::Create(HeapMemory());
  Expect(sheet.LoadAll(records).has_value());
  Expect(sheet.Input(At("B2")) == "hello");
  Expect(records[0].text.view().empty());
}

void TestLoadAllFindsCyclesAndErrors() {
  std::vector<InputRecord> records;
  for (const auto &[address, input] :
       std::vector<std::pair<const char *, const char *>>{
           {"A1", "=B1"}, {"B1", "=A1"}, {"C1", "=1+"}, {"D1", "=A1+1"}}) {
    FallibleText text(HeapMemory());
    Expect(text.Assign(input));
    records.push_back({.address = At(address), .text = std::move(text)});
  }
  Sheet sheet = *Sheet::Create(HeapMemory());
  Expect(sheet.LoadAll(records).has_value());
  Expect(sheet.ValueAt(At("A1")).error == ErrorCode::kCycle);
  Expect(sheet.ValueAt(At("B1")).error == ErrorCode::kCycle);
  Expect(sheet.ValueAt(At("C1")).error == ErrorCode::kParse);
  Expect(sheet.ValueAt(At("D1")).error == ErrorCode::kCycle);
}

void TestAChainOf26000CellsEvaluatesWithoutExhaustingTheStack() {
  Typed t;
  // A1 is 1; each cell below reads the one before: down column A, then on.
  Expect(t.sheet().Commit(At("A1"), "1").has_value());
  std::vector<InputRecord> records;
  for (int index = 1; index < 26000; ++index) {
    const Address address = solibre::spreadsheet::AddressOfIndex(index);
    const Address before = solibre::spreadsheet::AddressOfIndex(index - 1);
    FallibleText text(HeapMemory());
    Expect(text.Assign("=" + solibre::spreadsheet::AddressText(before) + "+1"));
    records.push_back({.address = address, .text = std::move(text)});
  }
  FallibleText first(HeapMemory());
  Expect(first.Assign("1"));
  records.insert(records.begin(),
                 {.address = At("A1"), .text = std::move(first)});
  Sheet sheet = *Sheet::Create(HeapMemory());
  Expect(sheet.LoadAll(records).has_value());
  Expect(sheet.ValueAt(At("Z1000")).number == 26000);
  // Changing the head of the chain recalculates all of it, once each.
  auto changed = sheet.Commit(At("A1"), "2");
  Expect(changed.has_value());
  Expect(changed->evaluated.size() == 26000);
  Expect(sheet.ValueAt(At("Z1000")).number == 26001);
  // And a commit at the tail evaluates itself alone.
  auto tail = sheet.Commit(At("Z1000"), "=1");
  Expect(tail->evaluated.size() == 1);
}

void TestAFanOfReadersOfOneCellEvaluatesAfterIt() {
  Typed t;
  for (int row = 1; row <= 200; ++row) {
    t.Put("B" + std::to_string(row), "=A1+" + std::to_string(row));
  }
  const Names order = t.Put("A1", "10");
  Expect(order.size() == 201);
  Expect(order.front() == "A1");
  Expect(t.Num("B200") == 210);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestAnInputIsClassifiedAndKeptByteForByte();
  TestAFormulaThatDoesNotParseHasTheValueErrorAndKeepsItsText();
  TestAFormulaWhoseResultIsEmptyHasTheValueZero();
  TestClearingACellIsACommitOfNothing();
  TestACommitEvaluatesTheCellAndItsDependentsInOrderAndNoOther();
  TestACellEvaluatedAfterEveryCellItDependsOnThatChanged();
  TestADiamondEvaluatesEachCellOnce();
  TestARangeReadsEveryCellOfItEmptyOrNot();
  TestAnAggregateOverARangeInTheSameColumnAsItsReaders();
  TestAFormulaChangedToReadElsewhereNoLongerFollowsTheOld();
  TestACommitOfTheSameInputEvaluatesNothingButSaysSo();
  TestOnlyCellsWhoseValueDiffersMayHaveNewShownText();
  TestASelfReferenceIsACycle();
  TestEveryCellOfALongerCycleIsACycleAndReadersGetTheErrorToo();
  TestBothBranchesOfIfAndEveryCellOfARangeCountForACycle();
  TestAnEditThatEndsACycleRecalculatesEachOfItsCells();
  TestTwoSeparateCyclesAndACellJoiningBoth();
  TestAnErrorFlowsThroughDependentsAndRecovers();
  TestLoadAllEvaluatesEveryCellInDependencyOrder();
  TestLoadAllMovesTheTextsInAndLeavesTheRecordsEmpty();
  TestLoadAllFindsCyclesAndErrors();
  TestAChainOf26000CellsEvaluatesWithoutExhaustingTheStack();
  TestAFanOfReadersOfOneCellEvaluatesAfterIt();
  return check_status();
}
