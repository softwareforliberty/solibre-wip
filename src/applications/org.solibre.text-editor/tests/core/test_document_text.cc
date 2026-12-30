// Covers: text-editor R22, R23
//
// A file's bytes read as a document's text, in place: CR LF and lone CR as
// LF, the ending from the first break; and a document's text written back with
// its ending, a chunk at a time.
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
using solibre::texteditor::Decoded;
using solibre::texteditor::Encoder;
using solibre::texteditor::Ending;
using solibre::texteditor::EndingName;

// What decoding `bytes` in place gives: the text, and the ending.
struct Outcome {
  std::string content;
  Ending ending = Ending::kLf;
};

Outcome Read(std::string bytes) {
  const Decoded decoded = Decode(std::span<char>(bytes.data(), bytes.size()));
  return {.content = bytes.substr(0, decoded.size), .ending = decoded.ending};
}

void TestPlainLfTextIsUnchangedAndKeepsLf() {
  const Outcome read = Read("one\ntwo\n");

  Expect(read.content == "one\ntwo\n");
  Expect(read.ending == Ending::kLf);
}

void TestEmptyAndBreakFreeTextAreLf() {
  const Outcome empty = Read("");
  const Outcome none = Read("no break");

  Expect(empty.content.empty() && empty.ending == Ending::kLf);
  Expect(none.content == "no break" && none.ending == Ending::kLf);
}

void TestCrLfPairsReadAsLfAndGiveTheCrLfEnding() {
  const Outcome read = Read("a\r\nb\r\n\r\nc");

  Expect(read.content == "a\nb\n\nc");
  Expect(read.ending == Ending::kCrLf);
}

void TestLoneCrsReadAsLfAndGiveTheCrEnding() {
  const Outcome read = Read("a\rb\rc\r");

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

  Expect(bytes.data() == start);
  Expect(decoded.size == 5);
  Expect(std::string_view(bytes).substr(0, decoded.size) == "x\ny\nz");
}

void TestMultiByteCharactersReadAsTheyAre() {
  for (const char *const good :
       {"\xC2\x80", "\xF4\x8F\xBF\xBF", "\xC3\xA9", "\xE2\x82\xAC"}) {
    Expect(Read(std::string("a") + good + "z").content ==
           std::string("a") + good + "z");
  }
}

void TestControlsOtherThanNulReadAsTheyAre() {
  Expect(Read("a\tb\x01\x7F\xC2\x85\x0B").content ==
         "a\tb\x01\x7F\xC2\x85\x0B");
}

// Covers: adoption R14: the status bar names each ending.
void TestEachEndingHasItsName() {
  Expect(EndingName(Ending::kLf) == "LF");
  Expect(EndingName(Ending::kCrLf) == "CRLF");
  Expect(EndingName(Ending::kCr) == "CR");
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
    const Decoded decoded = Decode(std::span<char>(bytes.data(), bytes.size()));
    const Encoder encoder(decoded.ending);

    Expect(encoder.Encode(std::string_view(bytes).substr(0, decoded.size)) ==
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
  TestMultiByteCharactersReadAsTheyAre();
  TestControlsOtherThanNulReadAsTheyAre();
  TestEachEndingHasItsName();
  TestLfEncodesAsItself();
  TestCrLfEncodesEachLfAsCrLf();
  TestCrEncodesEachLfAsCr();
  TestEncodingChunkByChunkIsEncodingTheWhole();
  TestADocumentReadAndWrittenKeepsItsBytes();
  return check_status();
}
