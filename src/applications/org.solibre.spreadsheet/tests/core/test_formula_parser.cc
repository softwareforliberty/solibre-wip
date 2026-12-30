// Covers: spreadsheet R3, R4, R12, R49
//
// The formula grammar: every row of it, spaces, case, the nodes it gives, the
// references it reads, what fails, how deep it goes, and every allocation
// failing in turn.
#include "core/formula_parser.h"

#include <cstddef>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/memory/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/formula.h"
#include "core/value.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

using solibre::memory::HeapMemory;
using solibre::spreadsheet::CellBox;
using solibre::spreadsheet::ErrorCode;
using solibre::spreadsheet::Formula;
using solibre::spreadsheet::Node;
using solibre::spreadsheet::Op;
using solibre::spreadsheet::ParseFailure;
using solibre::spreadsheet::ParseFormula;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;

std::vector<Op> OpsOf(const Formula &formula) {
  std::vector<Op> ops;
  for (const Node &node : formula.nodes()) {
    ops.push_back(node.op);
  }
  return ops;
}

bool Parses(std::string_view text) {
  return ParseFormula(text, HeapMemory()).has_value();
}

bool FailsAsSyntax(std::string_view text) {
  const auto parsed = ParseFormula(text, HeapMemory());
  return !parsed.has_value() && parsed.error() == ParseFailure::kSyntax;
}

void TestEveryRowOfTheGrammarParses() {
  for (const std::string_view text :
       {"=1",          "=1.5",          "=.5",
        "=1e5",        "=1.5E-3",       "=\"a\"",
        "=\"a\"\"b\"", "=A1",           "=a1",
        "=A1:B2",      "=1+2",          "=1-2",
        "=1*2",        "=1/2",          "=2^3",
        "=-1",         "=--1",          "=(1)",
        "=((1))",      "=1=2",          "=1<>2",
        "=1<2",        "=1>2",          "=1<=2",
        "=1>=2",       "=SUM(A1)",      "=sum(A1:B2)",
        "=IF(1,2)",    "=IF(1,2,3)",    "=MIN(1,2)",
        "=MAX(1,2)",   "=COUNT(A1,B1)", "=AVERAGE(A1:A3)",
        "=SUM(1,2,3)", "=1+2*3^4-5/6"}) {
    Expect(Parses(text), std::string(text));
  }
}

void TestSpacesMayStandBetweenTokensAndBeforeTheBracket() {
  for (const std::string_view text :
       {"= 1 + 2 ", "=SUM (A1)", "=SUM ( A1 , B1 )", "=  A1 : B2",
        "=IF (1 , 2 , 3)", "= - 1", "=( 1 )", "=1 <> 2", "=1 < = 2"}) {
    const bool parses = Parses(text);
    // `< =` is two tokens, which the grammar doesn't allow.
    Expect(parses == (text != std::string_view("=1 < = 2")), std::string(text));
  }
}

void TestMalformedFormulasAreSyntaxErrors() {
  for (const std::string_view text :
       {"=",     "= ",       "=1+",      "=+1",       "=*2",    "=(1",
        "=1)",   "=()",      "=1 2",     "=1.",       "=1e",    "=1e+",
        "=A1:",  "=A1:B",    "=:A1",     "=\"abc",    "=A1 B1", "=1,2",
        "=SUM(", "=SUM(1,)", "=SUM(,1)", "=SUM(1 2)", "=1==2",  "=1<>",
        "=!1",   "=1 % 2",   "=#REF!",   "=A1:B2:C3", "=1:2",   "=1..2",
        "=$A$1", "=A1B"}) {
    Expect(FailsAsSyntax(text), std::string(text));
  }
}

void TestPostfixKeepsPrecedenceAndLeftToRightOrder() {
  const auto sum = ParseFormula("=1+2*3", HeapMemory());
  Expect(sum.has_value());
  Expect(OpsOf(*sum) == (std::vector<Op>{Op::kNumber, Op::kNumber, Op::kNumber,
                                         Op::kMul, Op::kAdd}));
  const auto power = ParseFormula("=2^3^2", HeapMemory());
  Expect(OpsOf(*power) == (std::vector<Op>{Op::kNumber, Op::kNumber, Op::kPow,
                                           Op::kNumber, Op::kPow}));
  // `-2^2` negates 2 first, as the grammar's unary sits below power.
  const auto negated = ParseFormula("=-2^2", HeapMemory());
  Expect(OpsOf(*negated) ==
         (std::vector<Op>{Op::kNumber, Op::kNegate, Op::kNumber, Op::kPow}));
  const auto compare = ParseFormula("=1+1<3-1", HeapMemory());
  Expect(OpsOf(*compare).back() == Op::kLt);
}

void TestANumberLiteralKeepsItsValueAndAStringItsQuotes() {
  const auto number = ParseFormula("=1.5e2", HeapMemory());
  Expect(number->nodes()[0].number == 150.0);
  const auto text = ParseFormula("=\"a\"\"b\"", HeapMemory());
  Expect(text->nodes()[0].op == Op::kString);
  Expect(text->pool().substr(text->nodes()[0].a, text->nodes()[0].b) == "a\"b");
}

void TestANumberPastADoubleIsAValueError() {
  const auto huge = ParseFormula("=1e999", HeapMemory());
  Expect(huge.has_value());
  Expect(huge->nodes()[0].op == Op::kError);
  Expect(huge->nodes()[0].a == static_cast<unsigned>(ErrorCode::kValue));
}

void TestAReferenceOutsideTheSheetIsARefError() {
  for (const std::string_view text :
       {"=AA1", "=A0", "=A00", "=A1001", "=A1:AA1", "=AA1:B2", "=A0:B2",
        "=A1:B1001"}) {
    const auto parsed = ParseFormula(text, HeapMemory());
    Expect(parsed.has_value(), std::string(text));
    Expect(parsed->nodes()[0].op == Op::kError, std::string(text));
    Expect(parsed->nodes()[0].a == static_cast<unsigned>(ErrorCode::kRef),
           std::string(text));
    Expect(parsed->reads().empty(), std::string(text));
  }
}

void TestAnUnknownNameOrFunctionIsANameError() {
  for (const std::string_view text :
       {"=total", "=A", "=FOO(1)", "=foo()", "=SUMX(A1)", "=IFF(1,2)"}) {
    const auto parsed = ParseFormula(text, HeapMemory());
    Expect(parsed.has_value(), std::string(text));
    Expect(parsed->nodes().size() == 1, std::string(text));
    Expect(parsed->nodes()[0].op == Op::kError, std::string(text));
    Expect(parsed->nodes()[0].a == static_cast<unsigned>(ErrorCode::kName),
           std::string(text));
  }
}

void TestAnUnknownFunctionReadsNothing() {
  const auto parsed = ParseFormula("=FOO(A1,B1:C3)+D1", HeapMemory());
  Expect(parsed.has_value());
  Expect(parsed->reads().size() == 1);  // D1 alone
  Expect(parsed->RangeCells() == 0);
}

void TestARowMayHaveLeadingZerosAndCaseDoesNotMatter() {
  const auto parsed = ParseFormula("=a01+B0002", HeapMemory());
  Expect(parsed.has_value());
  Expect(parsed->nodes()[0].op == Op::kRef && parsed->nodes()[0].a == 0);
  Expect(parsed->nodes()[1].op == Op::kRef && parsed->nodes()[1].a == 26 + 1);
}

void TestARangeIsBoxedInAnyOrderAndCountedByItsCells() {
  const auto forward = ParseFormula("=SUM(A1:B5)", HeapMemory());
  const auto backward = ParseFormula("=SUM(B5:A1)", HeapMemory());
  Expect(forward.has_value() && backward.has_value());
  const CellBox box{.row_first = 0,
                    .row_last = 4,
                    .column_first = 0,
                    .column_last = 1,
                    .range = true};
  Expect(forward->reads().size() == 1 && forward->reads()[0] == box);
  Expect(backward->reads().size() == 1 && backward->reads()[0] == box);
  Expect(forward->RangeCells() == 10);
}

void TestARangeWrittenTwiceCountsTwiceAndAReferenceNone() {
  const auto parsed = ParseFormula("=SUM(A1:A3)+SUM(A1:A3)+B1", HeapMemory());
  Expect(parsed->RangeCells() == 6);
  Expect(parsed->reads().size() == 3);
  const auto one = ParseFormula("=SUM(A1:A1)", HeapMemory());
  Expect(one->RangeCells() == 1);
}

void TestOnlyAWholeArgumentOfAnAggregateIsAReferenceOrRangeArgument() {
  const auto direct = ParseFormula("=SUM(A1,A1:B2)", HeapMemory());
  Expect(OpsOf(*direct) ==
         (std::vector<Op>{Op::kRefArg, Op::kRangeArg, Op::kCall}));
  const auto bracketed = ParseFormula("=SUM((A1),(A1:B2))", HeapMemory());
  Expect(OpsOf(*bracketed) ==
         (std::vector<Op>{Op::kRef, Op::kRange, Op::kCall}));
  const auto operand = ParseFormula("=SUM(A1+1,-A1)", HeapMemory());
  Expect(OpsOf(*operand)[0] == Op::kRef);
  const auto bare = ParseFormula("=A1:B2", HeapMemory());
  Expect(OpsOf(*bare) == (std::vector<Op>{Op::kRange}));
  const auto inside_if = ParseFormula("=IF(A1,A1:B2,2)", HeapMemory());
  Expect(OpsOf(*inside_if)[0] == Op::kRef);
}

void TestAnAggregateTakesOneToThirtyArguments() {
  const auto call = [](int count) {
    std::string text = "=SUM(";
    for (int i = 0; i < count; ++i) {
      text += i == 0 ? "1" : ",1";
    }
    return text + ")";
  };
  Expect(FailsAsSyntax("=SUM()"));
  Expect(Parses(call(1)));
  Expect(Parses(call(30)));
  Expect(FailsAsSyntax(call(31)));
  for (const std::string_view name : {"AVERAGE", "MIN", "MAX", "COUNT"}) {
    Expect(FailsAsSyntax("=" + std::string(name) + "()"));
    Expect(Parses("=" + std::string(name) + "(1)"));
  }
}

void TestIfTakesTwoOrThreeArguments() {
  Expect(FailsAsSyntax("=IF()"));
  Expect(FailsAsSyntax("=IF(1)"));
  Expect(Parses("=IF(1,2)"));
  Expect(Parses("=IF(1,2,3)"));
  Expect(FailsAsSyntax("=IF(1,2,3,4)"));
  Expect(Parses("=if(1,2)"));
}

void TestIfJumpsOverTheBranchNotTaken() {
  const auto parsed = ParseFormula("=IF(1,2,3)", HeapMemory());
  Expect(OpsOf(*parsed) ==
         (std::vector<Op>{Op::kNumber, Op::kIfJump, Op::kNumber, Op::kJump,
                          Op::kNumber}));
  // False goes to the else branch; an error or a text to the end.
  Expect(parsed->nodes()[1].a == 4 && parsed->nodes()[1].b == 5);
  Expect(parsed->nodes()[3].a == 5);
  const auto two = ParseFormula("=IF(1,2)", HeapMemory());
  Expect(OpsOf(*two).back() == Op::kNumber);  // the else branch is 0
  Expect(two->nodes().back().number == 0.0);
}

void TestBracketsAndCallsNestToSixtyFourAndNoDeeper() {
  const auto brackets = [](int depth) {
    return "=" + std::string(static_cast<std::size_t>(depth), '(') + "1" +
           std::string(static_cast<std::size_t>(depth), ')');
  };
  Expect(Parses(brackets(64)));
  Expect(FailsAsSyntax(brackets(65)));
  const auto calls = [](int depth) {
    std::string text = "=";
    for (int i = 0; i < depth; ++i) {
      text += "SUM(";
    }
    text += '1';
    return text + std::string(static_cast<std::size_t>(depth), ')');
  };
  Expect(Parses(calls(64)));
  Expect(FailsAsSyntax(calls(65)));
  // Brackets and calls count together.
  Expect(FailsAsSyntax("=" + std::string(33, '(') + calls(32).substr(1) +
                       std::string(33, ')')));
}

void TestAHugeFormulaNeverRecursesPerOperator() {
  std::string sum = "=1";
  for (int i = 0; i < 20000; ++i) {
    sum += "+1";
  }
  Expect(Parses(sum));
  std::string power = "=2";
  for (int i = 0; i < 20000; ++i) {
    power += "^1";
  }
  Expect(Parses(power));
  // A chain of minus signs is a loop, with no bound (R3).
  Expect(Parses("=" + std::string(100000, '-') + "1"));
  Expect(Parses("=" + std::string(601, '-') + "1"));
}

void TestAFormulaNeedingMoreThanSixHundredValuesIsASyntaxError() {
  // 64 nested calls of 30 arguments each hold 30 values apiece.
  std::string text = "=";
  for (int i = 0; i < 64; ++i) {
    text += "SUM(1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,";
  }
  text += "1" + std::string(64, ')');
  Expect(FailsAsSyntax(text));
  // 20 nested calls of 30 arguments need 20 * 29 + 1 values, which fit.
  std::string fits = "=";
  for (int i = 0; i < 20; ++i) {
    fits += "SUM(1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,";
  }
  fits += "1" + std::string(20, ')');
  Expect(Parses(fits));
}

void TestEveryAllocationFailingInTurnGivesNoMemoryAndLeaksNothing() {
  const std::string text = "=IF(SUM(A1:B2,\"text\",C3)>1,MAX(1,2)+D4,-E5^2)";
  FailingMemory counter;
  Expect(ParseFormula(text, counter).has_value());
  const long allocations = counter.count();
  Expect(allocations > 3);
  for (long at = 0; at < allocations; ++at) {
    FailingMemory memory(at);
    const auto parsed = ParseFormula(text, memory);
    Expect(!parsed.has_value());
    Expect(!parsed.has_value() && parsed.error() == ParseFailure::kNoMemory);
    Expect(memory.live() == 0);
  }
  FailingMemory last;
  {
    const auto parsed = ParseFormula(text, last);
    Expect(parsed.has_value());
  }
  Expect(last.live() == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestEveryRowOfTheGrammarParses();
  TestSpacesMayStandBetweenTokensAndBeforeTheBracket();
  TestMalformedFormulasAreSyntaxErrors();
  TestPostfixKeepsPrecedenceAndLeftToRightOrder();
  TestANumberLiteralKeepsItsValueAndAStringItsQuotes();
  TestANumberPastADoubleIsAValueError();
  TestAReferenceOutsideTheSheetIsARefError();
  TestAnUnknownNameOrFunctionIsANameError();
  TestAnUnknownFunctionReadsNothing();
  TestARowMayHaveLeadingZerosAndCaseDoesNotMatter();
  TestARangeIsBoxedInAnyOrderAndCountedByItsCells();
  TestARangeWrittenTwiceCountsTwiceAndAReferenceNone();
  TestOnlyAWholeArgumentOfAnAggregateIsAReferenceOrRangeArgument();
  TestAnAggregateTakesOneToThirtyArguments();
  TestIfTakesTwoOrThreeArguments();
  TestIfJumpsOverTheBranchNotTaken();
  TestBracketsAndCallsNestToSixtyFourAndNoDeeper();
  TestAHugeFormulaNeverRecursesPerOperator();
  TestAFormulaNeedingMoreThanSixHundredValuesIsASyntaxError();
  TestEveryAllocationFailingInTurnGivesNoMemoryAndLeaksNothing();
  return check_status();
}
