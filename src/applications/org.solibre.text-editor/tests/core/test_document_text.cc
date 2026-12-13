// Covers: text-editor R22, R23
//
// A file's bytes read as a document's text, in place: CR LF and lone CR as
// LF, the ending from the first break, and bytes that aren't UTF-8 text
// refused; and a document's text written back with its ending, a chunk at a
// time.
#include "core/document_text.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The sizes are the bytes of the texts.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::texteditor::Decode;
using solibre::texteditor::Encoder;
using solibre::texteditor::Ending;

// What decoding `bytes` in place gives: the text, and the ending, or a failure
// as an empty optional-like pair.
struct Outcome {
  bool text = false;
  std::string content;
  Ending ending = Ending::kLf;
};

Outcome Read(std::string bytes) {
  const auto decoded = Decode(std::span<char>(bytes.data(), bytes.size()));
  if (!decoded) {
    return {};
  }
  return {true, bytes.substr(0, decoded->size), decoded->ending};
}

void TestPlainLfTextIsUnchangedAndKeepsLf() {
  const Outcome read = Read("one\ntwo\n");

  Expect(read.text);
  Expect(read.content == "one\ntwo\n");
  Expect(read.ending == Ending::kLf);
}

void TestEmptyAndBreakFreeTextAreLf() {
  const Outcome empty = Read("");
  const Outcome none = Read("no break");

  Expect(empty.text && empty.content.empty() && empty.ending == Ending::kLf);
  Expect(none.text && none.content == "no break" && none.ending == Ending::kLf);
}

void TestCrLfPairsReadAsLfAndGiveTheCrLfEnding() {
  const Outcome read = Read("a\r\nb\r\n\r\nc");

  Expect(read.text);
  Expect(read.content == "a\nb\n\nc");
  Expect(read.ending == Ending::kCrLf);
}

void TestLoneCrsReadAsLfAndGiveTheCrEnding() {
  const Outcome read = Read("a\rb\rc\r");

  Expect(read.text);
  Expect(read.content == "a\nb\nc\n");
  Expect(read.ending == Ending::kCr);
}

void TestTheEndingIsTheFirstBreaksAndEveryBreakReadsAsLf() {
  const Outcome crlf_first = Read("a\r\nb\nc\rd");
  const Outcome lf_first = Read("a\nb\r\nc\rd");
  const Outcome cr_first = Read("a\rb\r\nc\nd");

  Expect(crlf_first.content == "a\nb\nc\nd" &&
         crlf_first.ending == Ending::kCrLf);
  Expect(lf_first.content == "a\nb\nc\nd" && lf_first.ending == Ending::kLf);
  Expect(cr_first.content == "a\nb\nc\nd" && cr_first.ending == Ending::kCr);
}

void TestACrBeforeACrLfIsItsOwnBreak() {
  const Outcome read = Read("\r\r\n");

  Expect(read.text);
  Expect(read.content == "\n\n");
  Expect(read.ending == Ending::kCr);
}

void TestACrAtTheEndIsABreak() {
  const Outcome read = Read("a\r");

  Expect(read.content == "a\n" && read.ending == Ending::kCr);
}

void TestItReadsInPlaceAndTheSizeIsTheTextsLength() {
  std::string bytes = "x\r\ny\r\nz";
  const char *const start = bytes.data();

  const auto decoded = Decode(std::span<char>(bytes.data(), bytes.size()));

  Expect(decoded.has_value());
  Expect(bytes.data() == start);
  Expect(decoded->size == 5);
  Expect(std::string_view(bytes).substr(0, decoded->size) == "x\ny\nz");
}

void TestANulIsNotText() {
  using namespace std::string_literals;

  Expect(!Read("ab\0cd"s).text);
  Expect(!Read("\0"s).text);
}

void TestBytesThatAreNotUtf8AreNotText() {
  for (const char *const bad :
       {"\x80", "a\xBF", "\xC0\x80", "\xC1\xBF", "\xE0\x80\x80", "\xE0\x9F\xBF",
        "\xED\xA0\x80", "\xED\xBF\xBF", "\xF0\x80\x80\x80", "\xF4\x90\x80\x80",
        "\xF5\x80\x80\x80", "\xFF", "\xC3", "\xE2\x82", "\xF0\x9F\x98",
        "\xC3\x28", "\xE2\x28\xA1", "\xF0\x28\x8C\xBC"}) {
    Expect(!Read(bad).text);
  }
}

void TestEveryLengthOfUtf8AtItsEdgesIsText() {
  for (const char *const good :
       {"\xC2\x80", "\xDF\xBF", "\xE0\xA0\x80", "\xED\x9F\xBF", "\xEE\x80\x80",
        "\xEF\xBF\xBF", "\xF0\x90\x80\x80", "\xF4\x8F\xBF\xBF", "\xC3\xA9",
        "\xE2\x82\xAC", "\xF0\x9F\x98\x80"}) {
    const Outcome read = Read(std::string("a") + good + "z");
    Expect(read.text);
    Expect(read.content == std::string("a") + good + "z");
  }
}

void TestControlsOtherThanNulAreText() {
  const Outcome read = Read("a\tb\x01\x7F\xC2\x85\x0B");

  Expect(read.text);
}

void TestAFailedDecodeNeedsNoSpecialCare() {
  const Outcome read = Read("fine\r\n\xFF");

  Expect(!read.text);
}

void TestLfEncodesAsItself() {
  const Encoder encoder(Ending::kLf);

  Expect(encoder.Encode("a\nb\n") == "a\nb\n");
  Expect(encoder.Encode("").empty());
  Expect(encoder.Encode("none") == "none");
}

void TestCrLfEncodesEachLfAsCrLf() {
  const Encoder encoder(Ending::kCrLf);

  Expect(encoder.Encode("a\nb\n\nc") == "a\r\nb\r\n\r\nc");
  Expect(encoder.Encode("\n") == "\r\n");
  Expect(encoder.Encode("none") == "none");
  Expect(encoder.Encode("").empty());
}

void TestCrEncodesEachLfAsCr() {
  const Encoder encoder(Ending::kCr);

  Expect(encoder.Encode("a\nb\n") == "a\rb\r");
}

void TestEncodingChunkByChunkIsEncodingTheWhole() {
  const Encoder encoder(Ending::kCrLf);
  const std::string whole = "one\ntwo\n\nthree\n";
  std::string joined;

  for (std::size_t at = 0; at < whole.size(); at += 3) {
    joined += encoder.Encode(std::string_view(whole).substr(at, 3));
  }

  Expect(joined == encoder.Encode(whole));
  Expect(joined == "one\r\ntwo\r\n\r\nthree\r\n");
}

void TestADocumentReadAndWrittenKeepsItsBytes() {
  for (const char *const file : {"a\nb\n", "a\r\nb\r\n", "a\rb\r", "x"}) {
    std::string bytes = file;
    const auto decoded = Decode(std::span<char>(bytes.data(), bytes.size()));
    Expect(decoded.has_value());
    const Encoder encoder(decoded->ending);

    Expect(encoder.Encode(std::string_view(bytes).substr(0, decoded->size)) ==
           file);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestPlainLfTextIsUnchangedAndKeepsLf();
  TestEmptyAndBreakFreeTextAreLf();
  TestCrLfPairsReadAsLfAndGiveTheCrLfEnding();
  TestLoneCrsReadAsLfAndGiveTheCrEnding();
  TestTheEndingIsTheFirstBreaksAndEveryBreakReadsAsLf();
  TestACrBeforeACrLfIsItsOwnBreak();
  TestACrAtTheEndIsABreak();
  TestItReadsInPlaceAndTheSizeIsTheTextsLength();
  TestANulIsNotText();
  TestBytesThatAreNotUtf8AreNotText();
  TestEveryLengthOfUtf8AtItsEdgesIsText();
  TestControlsOtherThanNulAreText();
  TestAFailedDecodeNeedsNoSpecialCare();
  TestLfEncodesAsItself();
  TestCrLfEncodesEachLfAsCrLf();
  TestCrEncodesEachLfAsCr();
  TestEncodingChunkByChunkIsEncodingTheWhole();
  TestADocumentReadAndWrittenKeepsItsBytes();
  return check_status();
}
