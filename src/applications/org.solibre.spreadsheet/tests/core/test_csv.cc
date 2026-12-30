// Covers: spreadsheet R28, R29, R30, R49
//
// Reading and writing CSV: every RFC 4180 case and each lenient one, the
// limits, the exact bytes written, and what is written read back byte for
// byte.
#include "core/csv.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <solibre/memory/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/address.h"
#include "core/sheet.h"
#include "sheet_fixtures.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

using solibre::memory::HeapMemory;
using solibre::spreadsheet::AddressText;
using solibre::spreadsheet::CsvFailure;
using solibre::spreadsheet::CsvSink;
using solibre::spreadsheet::ReadCsv;
using solibre::spreadsheet::Sheet;
using solibre::spreadsheet::WriteCsv;
using solibre::spreadsheet::testing::At;
using solibre::spreadsheet::testing::Typed;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;

using Fields = std::vector<std::pair<std::string, std::string>>;

// What a file reads as: each non-empty cell's address and input, in order;
// `kTooBig` and `kNoMemory` as the strings `<too big>` and `<no memory>`.
Fields Read(std::string_view bytes) {
  auto records = ReadCsv(bytes, HeapMemory());
  if (!records.has_value()) {
    return {
        {records.error() == CsvFailure::kTooBig ? "<too big>" : "<no memory>",
         ""}};
  }
  Fields fields;
  for (const auto &record : records->fields()) {
    fields.emplace_back(AddressText(record.address),
                        std::string(record.text.view()));
  }
  return fields;
}

class StringSink final : public CsvSink {
 public:
  void Write(std::string_view bytes) override { text.append(bytes); }
  std::string text;
};

std::string Written(const Sheet &sheet) {
  StringSink sink;
  WriteCsv(sheet, sink);
  return sink.text;
}

void TestRecordsEndAtCrLfAndTheLastOneMayLackIt() {
  const Fields want = {{"A1", "a"}, {"B1", "b"}, {"A2", "c"}, {"B2", "d"}};
  Expect(Read("a,b\r\nc,d\r\n") == want);
  Expect(Read("a,b\r\nc,d") == want);
}

void TestLeniencyAlsoEndsRecordsAtALoneLfOrCr() {
  const Fields want = {{"A1", "a"}, {"A2", "b"}, {"A3", "c"}};
  Expect(Read("a\nb\nc\n") == want);
  Expect(Read("a\rb\rc\r") == want);
  Expect(Read("a\r\nb\nc\r") == want);
  Expect(Read("a\n\rb") == (Fields{{"A1", "a"}, {"A3", "b"}}));
}

void TestAnEmptyFileIsAnEmptySheetAndAFinalRecordEndAddsNoRecord() {
  Expect(Read("").empty());
  Expect(Read("\r\n").empty());
  Expect(Read("a\r\n\r\n") == (Fields{{"A1", "a"}}));
  Expect(Read("\n\nz") == (Fields{{"A3", "z"}}));
}

void TestFieldsSplitAtCommasAndEmptyOnesAreEmptyCells() {
  Expect(Read("a,,c") == (Fields{{"A1", "a"}, {"C1", "c"}}));
  Expect(Read(",,").empty());
  Expect(Read(",x") == (Fields{{"B1", "x"}}));
}

void TestAQuotedFieldHoldsCommasAndLineBreaksAndDoubledQuotes() {
  Expect(Read("\"a,b\",c") == (Fields{{"A1", "a,b"}, {"B1", "c"}}));
  Expect(Read("\"a\r\nb\",c") == (Fields{{"A1", "a\r\nb"}, {"B1", "c"}}));
  Expect(Read("\"a\nb\"") == (Fields{{"A1", "a\nb"}}));
  Expect(Read("\"a\rb\"") == (Fields{{"A1", "a\rb"}}));
  Expect(Read("\"say \"\"hi\"\"\"") == (Fields{{"A1", "say \"hi\""}}));
  Expect(Read("\"\"\"\"") == (Fields{{"A1", "\""}}));
  Expect(Read("\"\"").empty());
  Expect(Read("\"a\"\r\n\"b\"") == (Fields{{"A1", "a"}, {"A2", "b"}}));
}

void TestSpacesAroundAFieldArePartOfItSoAQuoteAfterThemIsNotAQuote() {
  Expect(Read(" \"a\"") == (Fields{{"A1", " \"a\""}}));
  Expect(Read(" a , b ") == (Fields{{"A1", " a "}, {"B1", " b "}}));
  Expect(Read("\"a\" ,b") == (Fields{{"A1", "a "}, {"B1", "b"}}));
}

void TestLeniencyKeepsAQuoteInsideAnUnquotedFieldAndTextAfterAClosingQuote() {
  Expect(Read("a\"b,c") == (Fields{{"A1", "a\"b"}, {"B1", "c"}}));
  Expect(Read("\"a\"b,c") == (Fields{{"A1", "ab"}, {"B1", "c"}}));
  Expect(Read("\"a\"\"b\"c\r\nd") == (Fields{{"A1", "a\"bc"}, {"A2", "d"}}));
}

void TestAQuoteLeftOpenRunsToTheEndOfTheFile() {
  Expect(Read("\"abc,def\r\nghi") == (Fields{{"A1", "abc,def\r\nghi"}}));
  Expect(Read("a,\"b") == (Fields{{"A1", "a"}, {"B1", "b"}}));
  Expect(Read("\"").empty());
}

void TestAByteOrderMarkAtTheStartIsDroppedAndNowhereElse() {
  Expect(Read("\xEF\xBB\xBF"
              "a,b") == (Fields{{"A1", "a"}, {"B1", "b"}}));
  Expect(Read("a\xEF\xBB\xBF") == (Fields{{"A1", "a\xEF\xBB\xBF"}}));
  Expect(Read("x\r\n\xEF\xBB\xBF"
              "y") == (Fields{{"A1", "x"},
                              {"A2",
                               "\xEF\xBB\xBF"
                               "y"}}));
  Expect(Read("\xEF\xBB\xBF").empty());
  Expect(Read("\xEF\xBB\xBF\xEF\xBB\xBF"
              "a") == (Fields{{"A1",
                               "\xEF\xBB\xBF"
                               "a"}}));
}

void TestZeroBytesAreOrdinaryBytes() {
  const std::string with_nul("a\0b,c", 5);
  Expect(Read(with_nul) ==
         (Fields{{"A1", std::string("a\0b", 3)}, {"B1", "c"}}));
}

void TestUtf8PassesThrough() {
  Expect(Read("caf\xC3\xA9,\xE2\x82\xAC") ==
         (Fields{{"A1", "caf\xC3\xA9"}, {"B1", "\xE2\x82\xAC"}}));
}

void TestARecordNumberIsTheRowAndAFieldNumberTheColumn() {
  Expect(Read("\r\n\r\n,,x") == (Fields{{"C3", "x"}}));
}

void TestMoreThan1000RecordsOrTwentySixFieldsOr1024BytesIsTooBig() {
  std::string rows;
  for (int i = 0; i < 1000; ++i) {
    rows += "x\r\n";
  }
  Expect(Read(rows).size() == 1000);
  Expect(Read(rows + "x") == (Fields{{"<too big>", ""}}));
  // A blank line is a record.
  Expect(Read(rows + "\r\n") == (Fields{{"<too big>", ""}}));
  const std::string blank(1001, '\n');
  Expect(Read(blank) == (Fields{{"<too big>", ""}}));
  Expect(Read(std::string(1000, '\n')).empty());

  std::string columns;
  for (int i = 0; i < 25; ++i) {
    columns += "x,";
  }
  Expect(Read(columns + "x").size() == 26);
  Expect(Read(columns + "x,") == (Fields{{"<too big>", ""}}));
  Expect(Read(columns + "x,y") == (Fields{{"<too big>", ""}}));

  Expect(Read(std::string(1024, 'a')).size() == 1);
  Expect(Read(std::string(1025, 'a')) == (Fields{{"<too big>", ""}}));
  Expect(Read("\"" + std::string(1024, 'a') + "\"").size() == 1);
  Expect(Read("\"" + std::string(1025, 'a') + "\"") ==
         (Fields{{"<too big>", ""}}));
  // The limit counts the bytes of the input, not of the file's field.
  Expect(Read("\"" + std::string(1023, 'a') + "\"\"\"").size() == 1);
}

void TestWritingGivesRowsToTheLastNonEmptyCellEachEndingInCrLf() {
  Typed t;
  Expect(Written(t.sheet()).empty());
  t.Put("A1", "a");
  t.Put("C2", "c");
  Expect(Written(t.sheet()) == "a,,\r\n,,c\r\n");
  t.Put("A4", "z");
  Expect(Written(t.sheet()) == "a,,\r\n,,c\r\n,,\r\nz,,\r\n");
}

void TestWritingKeepsTheLastColumnOfAnyRowForAllRows() {
  Typed t;
  t.Put("A1", "a");
  t.Put("D3", "d");
  Expect(Written(t.sheet()) == "a,,,\r\n,,,\r\n,,,d\r\n");
}

void TestWritingQuotesWhatHoldsACommaAQuoteOrALineBreak() {
  Typed t;
  t.Put("A1", "a,b");
  t.Put("B1", "say \"hi\"");
  t.Put("C1", "x\ny");
  t.Put("D1", "x\ry");
  t.Put("E1", "tab\there");
  t.Put("F1", " spaced ");
  t.Put("G1", "caf\xC3\xA9");
  Expect(Written(t.sheet()) ==
         "\"a,b\",\"say \"\"hi\"\"\",\"x\ny\",\"x\ry\",tab\there, spaced "
         ",caf\xC3\xA9\r\n");
}

void TestWritingQuotesAFirstCellThatStartsWithAByteOrderMark() {
  Typed t;
  t.Put("A1",
        "\xEF\xBB\xBF"
        "x");
  t.Put("B1",
        "\xEF\xBB\xBF"
        "y");
  t.Put("A2",
        "\xEF\xBB\xBF"
        "z");
  Expect(Written(t.sheet()) ==
         "\"\xEF\xBB\xBF"
         "x\",\xEF\xBB\xBF"
         "y\r\n\xEF\xBB\xBF"
         "z,\r\n");
}

void TestWritingAFormulaWritesItsInputAndANumberItsText() {
  Typed t;
  t.Put("A1", "=1+2");
  t.Put("B1", "007");
  t.Put("C1", "=\"a,b\"");
  Expect(Written(t.sheet()) == "=1+2,007,\"=\"\"a,b\"\"\"\r\n");
}

void TestWhatIsWrittenReadsBackByteForByte() {
  Typed t;
  const std::pair<const char *, std::string> inputs[] = {
      {"A1",
       "\xEF\xBB\xBF"
       "first"},
      {"B1", "a,b"},
      {"C1", "q\"uote\""},
      {"D1", "\"starts"},
      {"A2", "line\r\nbreak"},
      {"B2", "lone\rcr"},
      {"C2", "lone\nlf"},
      {"D2", " lead and trail "},
      {"A3", "=SUM(A1:B2)"},
      {"Z3", "z"},
      {"B5", "\"\""},
      {"C5", ","},
      {"A1000", "last"}};
  for (const auto &[address, input] : inputs) {
    t.Put(address, input);
  }
  const std::string file = Written(t.sheet());
  auto records = ReadCsv(file, HeapMemory());
  Expect(records.has_value());
  Sheet back = *Sheet::Create(HeapMemory());
  Expect(back.LoadAll(records->fields()).has_value());
  for (const auto &[address, input] : inputs) {
    Expect(back.Input(At(address)) == input, address);
  }
  Expect(back.NonEmpty() == t.sheet().NonEmpty());
  Expect(Written(back) == file);
}

void TestEveryAllocationFailingInTurnGivesNoMemoryAndLeaksNothing() {
  const std::string file = "a,\"b,\r\nc\",\r\n\"d\"\"e\",f\r\n,g";
  FailingMemory counter;
  {
    const auto records = ReadCsv(file, counter);
    Expect(records.has_value());
  }
  Expect(counter.live() == 0);
  const long allocations = counter.count();
  Expect(allocations > 3);
  for (long at = 0; at < allocations; ++at) {
    FailingMemory memory(at);
    {
      auto records = ReadCsv(file, memory);
      Expect(!records.has_value());
      Expect(!records.has_value() && records.error() == CsvFailure::kNoMemory);
    }
    Expect(memory.live() == 0);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestRecordsEndAtCrLfAndTheLastOneMayLackIt();
  TestLeniencyAlsoEndsRecordsAtALoneLfOrCr();
  TestAnEmptyFileIsAnEmptySheetAndAFinalRecordEndAddsNoRecord();
  TestFieldsSplitAtCommasAndEmptyOnesAreEmptyCells();
  TestAQuotedFieldHoldsCommasAndLineBreaksAndDoubledQuotes();
  TestSpacesAroundAFieldArePartOfItSoAQuoteAfterThemIsNotAQuote();
  TestLeniencyKeepsAQuoteInsideAnUnquotedFieldAndTextAfterAClosingQuote();
  TestAQuoteLeftOpenRunsToTheEndOfTheFile();
  TestAByteOrderMarkAtTheStartIsDroppedAndNowhereElse();
  TestZeroBytesAreOrdinaryBytes();
  TestUtf8PassesThrough();
  TestARecordNumberIsTheRowAndAFieldNumberTheColumn();
  TestMoreThan1000RecordsOrTwentySixFieldsOr1024BytesIsTooBig();
  TestWritingGivesRowsToTheLastNonEmptyCellEachEndingInCrLf();
  TestWritingKeepsTheLastColumnOfAnyRowForAllRows();
  TestWritingQuotesWhatHoldsACommaAQuoteOrALineBreak();
  TestWritingQuotesAFirstCellThatStartsWithAByteOrderMark();
  TestWritingAFormulaWritesItsInputAndANumberItsText();
  TestWhatIsWrittenReadsBackByteForByte();
  TestEveryAllocationFailingInTurnGivesNoMemoryAndLeaksNothing();
  return check_status();
}
