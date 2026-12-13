// Covers: display-core R55
//
// UTF-8 decoding: each length of sequence, and every kind of malformed bytes.
#include "core/utf8.h"

#include <cstddef>
#include <string>
#include <string_view>

#include "../../../../../tests/support/check.h"

namespace {

using solibre::kdl::AppendUtf8;
using solibre::kdl::DecodeAt;

void CheckDecodesAt(std::string_view text, std::size_t offset,
                    char32_t code_point, std::size_t length) {
  const auto decoded = DecodeAt(text, offset);
  CHECK(decoded.has_value());
  if (decoded.has_value()) {
    CHECK(decoded->code_point == code_point);
    CHECK(decoded->length == length);
  }
}

void CheckDecodes(std::string_view bytes, char32_t code_point) {
  CheckDecodesAt(bytes, 0, code_point, bytes.size());
}

void CheckRejects(std::string_view bytes) {
  CHECK(!DecodeAt(bytes, 0).has_value());
}

void TestOneByte() {
  CheckDecodes("a", U'a');
  CheckDecodes(std::string_view("\0", 1), U'\0');
  CheckDecodes("\x7f", U'\x7f');
}

void TestTwoBytes() {
  CheckDecodes("\xc2\x80", U'\x80');
  CheckDecodes("\xc3\xa9", U'é');
  CheckDecodes("\xdf\xbf", U'߿');
}

void TestThreeBytes() {
  CheckDecodes("\xe0\xa0\x80", U'ࠀ');
  CheckDecodes("\xe2\x82\xac", U'€');
  CheckDecodes("\xef\xbf\xbf", U'￿');
  CheckDecodes("\xed\x9f\xbf", U'퟿');
  CheckDecodes("\xee\x80\x80", U'');
}

void TestFourBytes() {
  CheckDecodes("\xf0\x90\x80\x80", U'\U00010000');
  CheckDecodes("\xf0\x9f\x98\x80", U'\U0001f600');
  CheckDecodes("\xf4\x8f\xbf\xbf", U'\U0010ffff');
}

void TestDecodesAtAnOffset() {
  const std::string_view text = "a\xc3\xa9z";
  CheckDecodesAt(text, 0, U'a', 1);
  CheckDecodesAt(text, 1, U'\u00e9', 2);
  CheckDecodesAt(text, 3, U'z', 1);
}

void TestNothingAtTheEnd() {
  CHECK(!DecodeAt("", 0).has_value());
  CHECK(!DecodeAt("ab", 2).has_value());
  CHECK(!DecodeAt("ab", 9).has_value());
}

void TestRejectsStrayContinuationBytes() {
  CheckRejects("\x80");
  CheckRejects("\xbf");
}

void TestRejectsBytesNoSequenceStartsWith() {
  CheckRejects("\xc0\x80");
  CheckRejects("\xc1\xbf");
  CheckRejects("\xf5\x80\x80\x80");
  CheckRejects("\xff");
  CheckRejects("\xfe");
}

void TestRejectsTruncatedSequences() {
  CheckRejects("\xc3");
  CheckRejects("\xe2\x82");
  CheckRejects("\xf0\x9f\x98");
}

void TestRejectsMissingContinuationBytes() {
  CheckRejects("\xc3\x28");
  CheckRejects("\xe2\x28\xac");
  CheckRejects("\xe2\x82\x28");
  CheckRejects("\xf0\x9f\x28\x80");
  CheckRejects("\xf0\x9f\x98\x28");
}

void TestRejectsOverlongSequences() {
  CheckRejects("\xe0\x80\x80");
  CheckRejects("\xe0\x9f\xbf");
  CheckRejects("\xf0\x80\x80\x80");
  CheckRejects("\xf0\x8f\xbf\xbf");
}

void TestRejectsSurrogatesAndValuesAboveTheLimit() {
  CheckRejects("\xed\xa0\x80");
  CheckRejects("\xed\xbf\xbf");
  CheckRejects("\xf4\x90\x80\x80");
}

std::string Encoded(char32_t code_point) {
  std::string out;
  AppendUtf8(out, code_point);
  return out;
}

void ExpectEncoded(char32_t code_point, const std::string &bytes) {
  CHECK(Encoded(code_point) == bytes);
}

void TestEncodesEachLength() {
  ExpectEncoded(U'a', "a");
  ExpectEncoded(U'\0', std::string(1, '\0'));
  ExpectEncoded(U'\x7f', "\x7f");
  ExpectEncoded(U'\x80', "\xc2\x80");
  ExpectEncoded(U'\u00e9', "\xc3\xa9");
  ExpectEncoded(U'\u07ff', "\xdf\xbf");
  ExpectEncoded(U'\u0800', "\xe0\xa0\x80");
  ExpectEncoded(U'\u20ac', "\xe2\x82\xac");
  ExpectEncoded(U'\uffff', "\xef\xbf\xbf");
  ExpectEncoded(U'\U00010000', "\xf0\x90\x80\x80");
  ExpectEncoded(U'\U0010ffff', "\xf4\x8f\xbf\xbf");
}

void TestEncodingAppends() {
  std::string out = "x";
  AppendUtf8(out, U'\u00e9');
  AppendUtf8(out, U'y');
  CHECK(out == "x\xc3\xa9y");
}

void TestEncodingRoundTrips() {
  for (const char32_t code_point :
       {U'a', U'\u00e9', U'\u20ac', U'\U0001f600', U'\U0010ffff'}) {
    const std::string bytes = Encoded(code_point);
    CheckDecodes(bytes, code_point);
  }
}

}  // namespace

int main() {
  TestOneByte();
  TestTwoBytes();
  TestThreeBytes();
  TestFourBytes();
  TestDecodesAtAnOffset();
  TestNothingAtTheEnd();
  TestRejectsStrayContinuationBytes();
  TestRejectsBytesNoSequenceStartsWith();
  TestRejectsTruncatedSequences();
  TestRejectsMissingContinuationBytes();
  TestRejectsOverlongSequences();
  TestRejectsSurrogatesAndValuesAboveTheLimit();
  TestEncodesEachLength();
  TestEncodingAppends();
  TestEncodingRoundTrips();
  return check_status();
}
