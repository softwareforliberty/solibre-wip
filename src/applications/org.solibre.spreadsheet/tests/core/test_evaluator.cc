// Covers: spreadsheet R3, R5, R6, R7, R9
//
// The evaluator over a fake sheet: every row of Value rules, each error, the
// leftmost error first, `IF` evaluating only its branch, and a formula that
// isn't well formed giving `#ERROR!` and never reading out of bounds.
#include "core/evaluator.h"

#include <algorithm>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/memory/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/address.h"
#include "core/formula.h"
#include "core/formula_parser.h"
#include "core/value.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

using solibre::memory::HeapMemory;
using solibre::spreadsheet::CellReader;
using solibre::spreadsheet::ErrorCode;
using solibre::spreadsheet::Evaluate;
using solibre::spreadsheet::Formula;
using solibre::spreadsheet::Node;
using solibre::spreadsheet::Op;
using solibre::spreadsheet::ParseAddress;
using solibre::spreadsheet::ParseFormula;
using solibre::spreadsheet::Value;
using solibre::spreadsheet::ValueKind;
using solibre::testing::Expect;

// A sheet of values by address, counting each cell read.
class FakeCells final : public CellReader {
 public:
  void Set(std::string_view address, Value value) {
    values_[ParseAddress(address)->Index()] = value;
  }
  void Number(std::string_view address, double number) {
    Set(address, Value::Number(number));
  }
  void Text(std::string_view address, std::string_view text) {
    texts_.emplace_back(text);
    Set(address, Value::Text(texts_.back()));
  }
  void Error(std::string_view address, ErrorCode code) {
    Set(address, Value::Error(code));
  }
  Value Read(int index) const override {
    reads_.push_back(index);
    const auto found = values_.find(index);
    return found == values_.end() ? Value::Empty() : found->second;
  }
  bool Read(std::string_view address) const {
    const int index = ParseAddress(address)->Index();
    return std::ranges::any_of(reads_,
                               [index](int read) { return read == index; });
  }

 private:
  std::map<int, Value> values_;
  std::vector<std::string> texts_ = [] {
    std::vector<std::string> texts;
    texts.reserve(64);  // views into it stay valid
    return texts;
  }();
  mutable std::vector<int> reads_;
};

Value Eval(std::string_view formula, const CellReader &cells) {
  const auto parsed = ParseFormula(formula, HeapMemory());
  if (!parsed.has_value()) {
    return Value::Error(ErrorCode::kParse);
  }
  return Evaluate(*parsed, cells);
}

bool IsNumber(const Value &value, double number) {
  return value.kind == ValueKind::kNumber && value.number == number;
}

bool IsError(const Value &value, ErrorCode code) {
  return value.IsError() && value.error == code;
}

// Whether the formula's value is that text. The value's text may point into
// the parsed formula, so it is compared while the formula lives.
bool IsText(std::string_view formula, const CellReader &cells,
            std::string_view text) {
  const auto parsed = ParseFormula(formula, HeapMemory());
  const Value value = Evaluate(*parsed, cells);
  return value.kind == ValueKind::kText && value.text == text;
}

void TestArithmeticFollowsTheGrammarsPrecedence() {
  const FakeCells none;
  Expect(IsNumber(Eval("=1+2*3", none), 7));
  Expect(IsNumber(Eval("=(1+2)*3", none), 9));
  Expect(IsNumber(Eval("=2^3^2", none), 64));
  Expect(IsNumber(Eval("=-2^2", none), 4));
  Expect(IsNumber(Eval("=2^-1", none), 0.5));
  Expect(IsNumber(Eval("=1-2-3", none), -4));
  Expect(IsNumber(Eval("=8/2/2", none), 2));
  Expect(IsNumber(Eval("=--3", none), 3));
  // A run of minus signs has no bound: odd gives the negative, even the
  // number, and a text is still a value error whatever the length.
  Expect(IsNumber(Eval("=" + std::string(100001, '-') + "3", none), -3));
  Expect(IsNumber(Eval("=" + std::string(100000, '-') + "3", none), 3));
  Expect(IsError(Eval("=" + std::string(100000, '-') + "\"a\"", none),
                 ErrorCode::kValue));
  Expect(IsNumber(Eval("=1+1<3-1", none), 0));
  Expect(IsNumber(Eval("=.5+1.5e1", none), 15.5));
}

void TestAnEmptyCellIsZeroInArithmeticAndATextIsAValueError() {
  FakeCells cells;
  cells.Text("B1", "abc");
  cells.Number("C1", 4);
  Expect(IsNumber(Eval("=A1+1", cells), 1));
  Expect(IsNumber(Eval("=-A1", cells), 0));
  Expect(IsNumber(Eval("=A1*C1", cells), 0));
  Expect(IsError(Eval("=B1+1", cells), ErrorCode::kValue));
  Expect(IsError(Eval("=-B1", cells), ErrorCode::kValue));
  Expect(IsError(Eval("=\"a\"+1", cells), ErrorCode::kValue));
  Expect(IsError(Eval("=1^\"2\"", cells), ErrorCode::kValue));
}

void TestDivisionByZeroAndResultsThatAreNotFinite() {
  const FakeCells none;
  Expect(IsError(Eval("=1/0", none), ErrorCode::kDivZero));
  Expect(IsError(Eval("=0/0", none), ErrorCode::kDivZero));
  Expect(IsError(Eval("=1/A1", none), ErrorCode::kDivZero));
  Expect(IsError(Eval("=10^400", none), ErrorCode::kValue));
  Expect(IsError(Eval("=(-8)^0.5", none), ErrorCode::kValue));
  Expect(IsError(Eval("=1e999", none), ErrorCode::kValue));
  Expect(IsError(Eval("=1e308*10", none), ErrorCode::kValue));
  Expect(IsNumber(Eval("=0.1+0.2", none), 0.1 + 0.2));
}

void TestAnErrorPassesThroughAnOperatorLeftmostFirst() {
  FakeCells cells;
  cells.Error("A1", ErrorCode::kRef);
  cells.Error("B1", ErrorCode::kName);
  cells.Error("A2", ErrorCode::kCycle);
  cells.Text("C1", "x");
  Expect(IsError(Eval("=A1+B1", cells), ErrorCode::kRef));
  Expect(IsError(Eval("=B1+A1", cells), ErrorCode::kName));
  Expect(IsError(Eval("=-A1", cells), ErrorCode::kRef));
  Expect(IsError(Eval("=C1+B1", cells), ErrorCode::kValue));
  Expect(IsError(Eval("=A1=1", cells), ErrorCode::kRef));
  Expect(IsError(Eval("=1<>B1", cells), ErrorCode::kName));
  // A range's cells are read row by row, each left to right.
  Expect(IsError(Eval("=SUM(A1:B2)", cells), ErrorCode::kRef));
  Expect(IsError(Eval("=SUM(B1:B2,A1)", cells), ErrorCode::kName));
  Expect(IsError(Eval("=SUM(A2:B2,B1)", cells), ErrorCode::kCycle));
  Expect(IsError(Eval("=MAX(B1,A1)", cells), ErrorCode::kName));
}

void TestARangeThatIsNotAWholeAggregateArgumentIsAValueError() {
  const FakeCells none;
  Expect(IsError(Eval("=A1:B2", none), ErrorCode::kValue));
  Expect(IsError(Eval("=A1:B2+1", none), ErrorCode::kValue));
  Expect(IsError(Eval("=IF(A1:A2,1,2)", none), ErrorCode::kValue));
  Expect(IsError(Eval("=SUM((A1:A2))", none), ErrorCode::kValue));
  Expect(IsError(Eval("=SUM(A1:A2+1)", none), ErrorCode::kValue));
  Expect(IsError(Eval("=1=A1:A2", none), ErrorCode::kValue));
  Expect(IsError(Eval("=-A1:A2", none), ErrorCode::kValue));
  Expect(IsNumber(Eval("=SUM(A1:A2)", none), 0));
}

void TestAggregatesCountNumbersAndSkipTextAndEmptyInReferences() {
  FakeCells cells;
  cells.Number("A1", 1);
  cells.Number("A2", 2);
  cells.Text("A3", "abc");
  cells.Number("B1", 4);
  Expect(IsNumber(Eval("=SUM(A1:A4)", cells), 3));
  Expect(IsNumber(Eval("=SUM(A1:B1)", cells), 5));
  Expect(IsNumber(Eval("=SUM(A3)", cells), 0));
  Expect(IsNumber(Eval("=SUM(A1,A2,B1,5)", cells), 12));
  Expect(IsNumber(Eval("=AVERAGE(A1:A4)", cells), 1.5));
  Expect(IsNumber(Eval("=MIN(A1:B1,0.5)", cells), 0.5));
  Expect(IsNumber(Eval("=MAX(A1:B1)", cells), 4));
  Expect(IsNumber(Eval("=COUNT(A1:B3)", cells), 3));
  Expect(IsNumber(Eval("=COUNT(A3,A4)", cells), 0));
  Expect(IsNumber(Eval("=sum(a1:a2)", cells), 3));
}

void TestAnAggregateWithNoNumbersGivesItsEmptyResult() {
  const FakeCells none;
  Expect(IsError(Eval("=AVERAGE(A1:A3)", none), ErrorCode::kDivZero));
  Expect(IsNumber(Eval("=MIN(A1:A3)", none), 0));
  Expect(IsNumber(Eval("=MAX(A1)", none), 0));
  Expect(IsNumber(Eval("=SUM(A1:A3)", none), 0));
  Expect(IsNumber(Eval("=COUNT(A1:A3)", none), 0));
}

void TestAnAggregatesOtherArgumentsGiveTheirValues() {
  FakeCells cells;
  cells.Text("A1", "abc");
  Expect(IsNumber(Eval("=SUM(1,2,3)", cells), 6));
  Expect(IsError(Eval("=SUM(\"a\")", cells), ErrorCode::kValue));
  Expect(IsError(Eval("=SUM(1,\"2\")", cells), ErrorCode::kValue));
  Expect(IsError(Eval("=SUM((A1))", cells), ErrorCode::kValue));
  Expect(IsError(Eval("=COUNT(\"a\")", cells), ErrorCode::kValue));
  Expect(IsError(Eval("=COUNT(1/0)", cells), ErrorCode::kDivZero));
  Expect(IsNumber(Eval("=SUM(B1+1)", cells), 1));
  Expect(IsNumber(Eval("=SUM(IF(1,2,3),4)", cells), 6));
  Expect(IsError(Eval("=SUM(1e999)", cells), ErrorCode::kValue));
  Expect(IsError(Eval("=SUM(1e308,1e308)", cells), ErrorCode::kValue));
}

void TestCountSkipsErrorsInReferencesAndRanges() {
  FakeCells cells;
  cells.Number("A1", 1);
  cells.Error("A2", ErrorCode::kDivZero);
  cells.Number("A3", 3);
  Expect(IsNumber(Eval("=COUNT(A1:A3)", cells), 2));
  Expect(IsNumber(Eval("=COUNT(A2)", cells), 0));
  Expect(IsError(Eval("=SUM(A1:A3)", cells), ErrorCode::kDivZero));
  Expect(IsError(Eval("=AVERAGE(A2)", cells), ErrorCode::kDivZero));
}

void TestIfEvaluatesOnlyTheBranchItTakes() {
  FakeCells cells;
  cells.Number("A1", 1);
  cells.Number("A2", 0);
  cells.Text("A3", "t");
  cells.Error("A4", ErrorCode::kRef);
  cells.Number("B1", 10);
  cells.Number("C1", 20);
  Expect(IsNumber(Eval("=IF(A1,B1,C1)", cells), 10));
  Expect(!cells.Read("C1"));
  Expect(IsNumber(Eval("=IF(A2,B1,C1)", cells), 20));
  Expect(IsNumber(Eval("=IF(A5,B1,C1)", cells), 20));
  Expect(IsNumber(Eval("=IF(1,2,1/0)", cells), 2));
  Expect(IsNumber(Eval("=IF(0,1/0,5)", cells), 5));
  Expect(IsNumber(Eval("=IF(0,5)", cells), 0));
  Expect(IsNumber(Eval("=IF(1,5)", cells), 5));
  Expect(IsNumber(Eval("=IF(-2,5,6)", cells), 5));
  Expect(IsError(Eval("=IF(A3,1,2)", cells), ErrorCode::kValue));
  Expect(IsError(Eval("=IF(A4,1,2)", cells), ErrorCode::kRef));
  Expect(IsError(Eval("=IF(1,A4,2)", cells), ErrorCode::kRef));
  Expect(IsError(Eval("=IF(0,1,A4)", cells), ErrorCode::kRef));
  Expect(IsNumber(Eval("=IF(IF(1,0,1),1,2)", cells), 2));
  Expect(IsNumber(Eval("=1+IF(1,2,3)*2", cells), 5));
  Expect(IsNumber(Eval("=SUM(IF(1,1,2),IF(0,1,2))", cells), 3));
}

void TestIfsErrorIsOnlyOfWhatItEvaluates() {
  FakeCells cells;
  cells.Error("A1", ErrorCode::kName);
  cells.Error("A2", ErrorCode::kCycle);
  Expect(IsError(Eval("=IF(1,A1,A2)", cells), ErrorCode::kName));
  Expect(IsError(Eval("=IF(0,A1,A2)", cells), ErrorCode::kCycle));
  Expect(IsNumber(Eval("=IF(1,2,A2)", cells), 2));
}

void TestComparisonsGiveOneOrZero() {
  FakeCells cells;
  cells.Number("A1", 5);
  cells.Text("B1", "abc");
  cells.Text("C1", "ABC");
  Expect(IsNumber(Eval("=1<2", cells), 1));
  Expect(IsNumber(Eval("=2<=2", cells), 1));
  Expect(IsNumber(Eval("=2>2", cells), 0));
  Expect(IsNumber(Eval("=2>=3", cells), 0));
  Expect(IsNumber(Eval("=2<>3", cells), 1));
  Expect(IsNumber(Eval("=2=2.0", cells), 1));
  Expect(IsNumber(Eval("=A1=5", cells), 1));
  Expect(IsNumber(Eval("=\"a\"<\"b\"", cells), 1));
  Expect(IsNumber(Eval("=\"B\"<\"a\"", cells), 1));
  Expect(IsNumber(Eval("=B1=C1", cells), 0));
  Expect(IsNumber(Eval("=B1<>C1", cells), 1));
  Expect(IsNumber(Eval("=B1=\"abc\"", cells), 1));
  Expect(IsNumber(Eval("=\"ab\"<\"abc\"", cells), 1));
  Expect(IsNumber(Eval("=\"\"=\"\"", cells), 1));
}

void TestAnEmptyCellComparesAsZeroAsEmptyTextAndAsEqualToEmpty() {
  FakeCells cells;
  cells.Text("B1", "x");
  cells.Number("C1", -1);
  Expect(IsNumber(Eval("=A1=0", cells), 1));
  Expect(IsNumber(Eval("=A1<1", cells), 1));
  Expect(IsNumber(Eval("=C1<A1", cells), 1));
  Expect(IsNumber(Eval("=A1=\"\"", cells), 1));
  Expect(IsNumber(Eval("=A1<\"a\"", cells), 1));
  Expect(IsNumber(Eval("=B1>A1", cells), 1));
  Expect(IsNumber(Eval("=A1=A2", cells), 1));
  Expect(IsNumber(Eval("=A1<>A2", cells), 0));
  Expect(IsNumber(Eval("=A1<=A2", cells), 1));
}

void TestANumberAndATextAreUnequalAndUnordered() {
  FakeCells cells;
  cells.Text("B1", "1");
  Expect(IsNumber(Eval("=1=\"1\"", cells), 0));
  Expect(IsNumber(Eval("=1<>\"1\"", cells), 1));
  Expect(IsNumber(Eval("=B1=1", cells), 0));
  Expect(IsError(Eval("=1<\"1\"", cells), ErrorCode::kValue));
  Expect(IsError(Eval("=B1>1", cells), ErrorCode::kValue));
  Expect(IsError(Eval("=1<=B1", cells), ErrorCode::kValue));
  Expect(IsError(Eval("=\"a\">=1", cells), ErrorCode::kValue));
}

void TestAFormulaWhoseResultIsEmptyHasTheValueZero() {
  FakeCells cells;
  cells.Text("B1", "txt");
  Expect(IsNumber(Eval("=A1", cells), 0));
  Expect(IsNumber(Eval("=(A1)", cells), 0));
  Expect(IsText("=B1", cells, "txt"));
  Expect(IsText("=\"\"", cells, ""));
  Expect(IsText("=\"a\"\"b\"", cells, "a\"b"));
  Expect(IsNumber(Eval("=IF(1,A1,2)", cells), 0));
}

void TestAnUnknownNameOrAReferenceOutsideTheSheetGivesItsError() {
  const FakeCells none;
  Expect(IsError(Eval("=total", none), ErrorCode::kName));
  Expect(IsError(Eval("=FOO(1)", none), ErrorCode::kName));
  Expect(IsError(Eval("=1+total", none), ErrorCode::kName));
  Expect(IsError(Eval("=AA1", none), ErrorCode::kRef));
  Expect(IsError(Eval("=SUM(A1:A1001)", none), ErrorCode::kRef));
  Expect(IsError(Eval("=A0+total", none), ErrorCode::kRef));
}

Formula Malformed(std::initializer_list<Node> nodes) {
  Formula formula(HeapMemory());
  for (const Node &node : nodes) {
    Expect(formula.mutable_nodes().PushBack(node));
  }
  return formula;
}

void TestAFormulaThatIsNotWellFormedIsAnErrorNeverAnOverrun() {
  const FakeCells none;
  // An operator with no operands, a call with too few values, a jump out of
  // the formula or backwards, and an empty formula.
  const Formula operators =
      Malformed({{.op = Op::kAdd, .a = 0, .b = 0, .number = 0}});
  Expect(IsError(Evaluate(operators, none), ErrorCode::kParse));
  const Formula one_value =
      Malformed({{.op = Op::kNumber, .a = 0, .b = 0, .number = 1},
                 {.op = Op::kAdd, .a = 0, .b = 0, .number = 0}});
  Expect(IsError(Evaluate(one_value, none), ErrorCode::kParse));
  const Formula call =
      Malformed({{.op = Op::kNumber, .a = 0, .b = 0, .number = 1},
                 {.op = Op::kCall, .a = 0, .b = 5, .number = 0}});
  Expect(IsError(Evaluate(call, none), ErrorCode::kParse));
  const Formula jump =
      Malformed({{.op = Op::kJump, .a = 99, .b = 0, .number = 0}});
  Expect(IsError(Evaluate(jump, none), ErrorCode::kParse));
  const Formula back =
      Malformed({{.op = Op::kNumber, .a = 0, .b = 0, .number = 1},
                 {.op = Op::kJump, .a = 0, .b = 0, .number = 0}});
  Expect(IsError(Evaluate(back, none), ErrorCode::kParse));
  const Formula if_jump =
      Malformed({{.op = Op::kNumber, .a = 0, .b = 0, .number = 0},
                 {.op = Op::kIfJump, .a = 77, .b = 88, .number = 0},
                 {.op = Op::kNumber, .a = 0, .b = 0, .number = 2}});
  Expect(IsError(Evaluate(if_jump, none), ErrorCode::kParse));
  const Formula empty = Malformed({});
  Expect(IsError(Evaluate(empty, none), ErrorCode::kParse));
  const Formula two_results =
      Malformed({{.op = Op::kNumber, .a = 0, .b = 0, .number = 1},
                 {.op = Op::kNumber, .a = 0, .b = 0, .number = 2}});
  Expect(IsError(Evaluate(two_results, none), ErrorCode::kParse));
  const Formula bad_function =
      Malformed({{.op = Op::kNumber, .a = 0, .b = 0, .number = 1},
                 {.op = Op::kCall, .a = 200, .b = 1, .number = 0}});
  Expect(IsError(Evaluate(bad_function, none), ErrorCode::kParse));
  const Formula bad_cell =
      Malformed({{.op = Op::kRef, .a = 1'000'000, .b = 0, .number = 0}});
  Expect(IsError(Evaluate(bad_cell, none), ErrorCode::kParse));
  const Formula bad_error =
      Malformed({{.op = Op::kError, .a = 99, .b = 0, .number = 0}});
  Expect(IsError(Evaluate(bad_error, none), ErrorCode::kParse));
}

void TestMoreThanSixHundredValuesIsAnErrorNeverAnOverrun() {
  const FakeCells none;
  Formula formula(HeapMemory());
  for (int i = 0; i < 700; ++i) {
    Expect(formula.mutable_nodes().PushBack(
        {.op = Op::kNumber, .a = 0, .b = 0, .number = 1}));
  }
  Expect(IsError(Evaluate(formula, none), ErrorCode::kParse));
  // Exactly 600 on the stack, then a call to fold them, is the limit.
  Formula fits(HeapMemory());
  for (int i = 0; i < 600; ++i) {
    Expect(fits.mutable_nodes().PushBack(
        {.op = Op::kNumber, .a = 0, .b = 0, .number = 1}));
  }
  Expect(fits.mutable_nodes().PushBack(
      {.op = Op::kCall, .a = 0, .b = 600, .number = 0}));
  Expect(IsNumber(Evaluate(fits, none), 600));
}

void TestARangeOfTheWholeSheetIsReadCellByCell() {
  FakeCells cells;
  cells.Number("A1", 1);
  cells.Number("Z1000", 2);
  Expect(IsNumber(Eval("=SUM(A1:Z1000)", cells), 3));
  Expect(IsNumber(Eval("=SUM(Z1000:A1)", cells), 3));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestArithmeticFollowsTheGrammarsPrecedence();
  TestAnEmptyCellIsZeroInArithmeticAndATextIsAValueError();
  TestDivisionByZeroAndResultsThatAreNotFinite();
  TestAnErrorPassesThroughAnOperatorLeftmostFirst();
  TestARangeThatIsNotAWholeAggregateArgumentIsAValueError();
  TestAggregatesCountNumbersAndSkipTextAndEmptyInReferences();
  TestAnAggregateWithNoNumbersGivesItsEmptyResult();
  TestAnAggregatesOtherArgumentsGiveTheirValues();
  TestCountSkipsErrorsInReferencesAndRanges();
  TestIfEvaluatesOnlyTheBranchItTakes();
  TestIfsErrorIsOnlyOfWhatItEvaluates();
  TestComparisonsGiveOneOrZero();
  TestAnEmptyCellComparesAsZeroAsEmptyTextAndAsEqualToEmpty();
  TestANumberAndATextAreUnequalAndUnordered();
  TestAFormulaWhoseResultIsEmptyHasTheValueZero();
  TestAnUnknownNameOrAReferenceOutsideTheSheetGivesItsError();
  TestAFormulaThatIsNotWellFormedIsAnErrorNeverAnOverrun();
  TestMoreThanSixHundredValuesIsAnErrorNeverAnOverrun();
  TestARangeOfTheWholeSheetIsReadCellByCell();
  return check_status();
}
