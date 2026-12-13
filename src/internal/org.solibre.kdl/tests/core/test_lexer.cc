// Covers: display-core R55
//
// The KDL lexer: each kind of token, white space and comments, the places of
// tokens, and the errors with their line and column (counted in code points).
#include "core/lexer.h"

#include <cmath>
#include <cstddef>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#include "../../../../../tests/support/check.h"

// The texts below mix KDL's escapes with C++'s, and a raw literal would hide
// which is which.
// NOLINTBEGIN(modernize-raw-string-literal)
namespace {

using solibre::kdl::Token;
using solibre::kdl::Tokenize;
using solibre::kdl::TokenKind;

std::string Escaped(const std::string &text) {
  std::string out;
  for (const char c : text) {
    if (c == '\n') {
      out += "\\n";
    } else if (c == '\t') {
      out += "\\t";
    } else {
      out += c;
    }
  }
  return out;
}

std::string Describe(const Token &token) {
  switch (token.kind) {
    case TokenKind::kString:
      return "str(" + Escaped(token.text) + ")";
    case TokenKind::kNumber:
      return "num(" + token.text + ")";
    case TokenKind::kKeyword:
      return "kw(" + token.text + ")";
    case TokenKind::kEquals:
      return "=";
    case TokenKind::kOpenParen:
      return "(";
    case TokenKind::kCloseParen:
      return ")";
    case TokenKind::kOpenBrace:
      return "{";
    case TokenKind::kCloseBrace:
      return "}";
    case TokenKind::kSemicolon:
      return ";";
    case TokenKind::kSlashdash:
      return "/-";
    case TokenKind::kSpace:
      return "_";
    case TokenKind::kNewline:
      return "nl";
    case TokenKind::kEnd:
      return "end";
  }
  return "?";
}

// The tokens as one line, or the error's message.
std::string Lex(std::string_view text) {
  const auto tokens = Tokenize(text);
  if (!tokens.has_value()) {
    return "error " + tokens.error().Message();
  }
  std::string out;
  for (const Token &token : *tokens) {
    out += out.empty() ? "" : " ";
    out += Describe(token);
  }
  return out;
}

// The place of each token as line:column, in order.
std::string Where(std::string_view text) {
  const auto tokens = Tokenize(text);
  if (!tokens.has_value()) {
    return "error";
  }
  std::string out;
  for (const Token &token : *tokens) {
    out += out.empty() ? "" : " ";
    out += std::to_string(token.line) + ":" + std::to_string(token.column);
  }
  return out;
}

void ExpectLex(std::string_view text, const std::string &expected) {
  const std::string actual = Lex(text);
  if (actual != expected) {
    std::cout << "for \"" << Escaped(std::string(text)) << "\" got \""
              << Escaped(actual) << "\", wanted \"" << Escaped(expected)
              << "\"\n";
    CHECK(false);
  }
}

void ExpectWhere(std::string_view text, const std::string &expected) {
  CHECK(Where(text) == expected);
}

// The first token of a text that holds a number.
Token FirstToken(std::string_view text) {
  const auto tokens = Tokenize(text);
  CHECK(tokens.has_value());
  return tokens.has_value() ? tokens->front() : Token{};
}

void ExpectValue(std::string_view text, double expected) {
  CHECK(FirstToken(text).number == expected);
}

void ExpectInteger(std::string_view text, bool expected) {
  CHECK(FirstToken(text).is_integer == expected);
}

void TestEmptyTextIsOnlyTheEnd() { ExpectLex("", "end"); }

void TestBareIdentifiers() {
  ExpectLex("node", "str(node) end");
  ExpectLex("a-b_c.d", "str(a-b_c.d) end");
  ExpectLex("<a,b>", "str(<a,b>) end");
  ExpectLex("-", "str(-) end");
  ExpectLex("--", "str(--) end");
  ExpectLex("+", "str(+) end");
  ExpectLex("-a", "str(-a) end");
  ExpectLex(".a", "str(.a) end");
  ExpectLex("-.a", "str(-.a) end");
  ExpectLex("_1", "str(_1) end");
  ExpectLex("truex", "str(truex) end");
  ExpectLex("\xc3\xa9t\xc3\xa9", "str(\xc3\xa9t\xc3\xa9) end");
}

void TestBareIdentifiersStopAtTheirSeparators() {
  ExpectLex("a=b", "str(a) = str(b) end");
  ExpectLex("a;b", "str(a) ; str(b) end");
  ExpectLex("a{b}", "str(a) { str(b) } end");
  ExpectLex("a(b)", "str(a) ( str(b) ) end");
  ExpectLex("a\"b\"", "str(a) str(b) end");
}

void TestBareKeywordsAreRefused() {
  for (const char *word : {"true", "false", "null", "inf", "-inf", "nan"}) {
    ExpectLex(word, std::string("error 1:1: bare keyword"));
  }
}

void TestKeywords() {
  ExpectLex("#true #false #null", "kw(#true) _ kw(#false) _ kw(#null) end");
  ExpectLex("#maybe", "error 1:1: invalid keyword");
  ExpectLex("#True", "error 1:1: invalid keyword");
  ExpectLex("#", "error 1:1: invalid keyword");
  ExpectLex("#nullx", "error 1:1: invalid keyword");
}

void TestKeywordNumbers() {
  ExpectLex("#inf #-inf #nan", "num(#inf) _ num(#-inf) _ num(#nan) end");
  CHECK(std::isinf(FirstToken("#inf").number));
  CHECK(FirstToken("#inf").number > 0);
  CHECK(FirstToken("#-inf").number < 0);
  CHECK(std::isnan(FirstToken("#nan").number));
  ExpectInteger("#inf", false);
}

// The numbers below are the values the lexer must read out of their text.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
void TestDecimalNumbers() {
  ExpectLex("0 7 -7 +7", "num(0) _ num(7) _ num(-7) _ num(+7) end");
  ExpectValue("42", 42.0);
  ExpectInteger("42", true);
  ExpectValue("-42", -42.0);
  ExpectValue("1_000", 1000.0);
  CHECK(FirstToken("1_000").text == "1_000");
  ExpectValue("1_", 1.0);
  ExpectValue("0012", 12.0);
}

void TestFractionsAndExponentsAreNotIntegers() {
  ExpectValue("1.5", 1.5);
  ExpectInteger("1.5", false);
  ExpectValue("-0.25", -0.25);
  ExpectValue("1e3", 1000.0);
  ExpectInteger("1e3", false);
  ExpectValue("2E+2", 200.0);
  ExpectValue("5e-1", 0.5);
  ExpectValue("1_0.2_5e1_0", 10.25e10);
}

void TestRadixNumbers() {
  ExpectValue("0x1f", 31.0);
  ExpectValue("0x1F", 31.0);
  ExpectValue("0x1_f", 31.0);
  ExpectValue("-0xff", -255.0);
  ExpectValue("+0xff", 255.0);
  ExpectValue("0o17", 15.0);
  ExpectValue("0b101", 5.0);
  ExpectValue("0b1_", 1.0);
  ExpectInteger("0xff", true);
  ExpectInteger("0o7", true);
  ExpectInteger("0b1", true);
  CHECK(FirstToken("0xffffffffffffffffff").number > 1e21);
}

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

void TestInvalidNumbers() {
  for (const char *text :
       {"1.",   "1.e5",   "1.5.5", "1e",  "1e+", "1ee1", "1._5", "0x",
        "0x_1", "0xg",    "0o8",   "0b2", "0b",  "0o",   "1x",   "1a",
        "-1a",  "+1.2.3", "1e1.5", ".5",  "-.5", "+.5",  "0x1.5"}) {
    ExpectLex(text, "error 1:1: invalid number");
  }
}

void TestNumbersStopAtTheirSeparators() {
  ExpectLex("a=1", "str(a) = num(1) end");
  ExpectLex("1;2", "num(1) ; num(2) end");
  ExpectLex("1)", "num(1) ) end");
  ExpectLex("1}", "num(1) } end");
}

void TestQuotedStrings() {
  ExpectLex("\"\"", "str() end");
  ExpectLex("\"hello world\"", "str(hello world) end");
  ExpectLex("\"a=b;{c}\"", "str(a=b;{c}) end");
  ExpectLex("\"\xc3\xa9\xe2\x82\xac\"", "str(\xc3\xa9\xe2\x82\xac) end");
  ExpectLex("\"tab\there\"", "str(tab\\there) end");
}

void TestSingleCharacterEscapes() {
  ExpectLex(R"("\n\r\t\\\"\b\f\s")", "str(\\n\r\\t\\\"\b\f ) end");
}

void TestUnicodeEscapes() {
  ExpectLex(R"("\u{41}")", "str(A) end");
  ExpectLex(R"("\u{00e9}")", "str(\xc3\xa9) end");
  ExpectLex(R"("\u{1F600}")", "str(\xf0\x9f\x98\x80) end");
  ExpectLex(R"("\u{10FFFF}")", "str(\xf4\x8f\xbf\xbf) end");
  ExpectLex(R"("\u{0}")", std::string("str(") + '\0' + ") end");
  ExpectLex(R"("\u{110000}")", "error 1:2: invalid escape");
  ExpectLex(R"("\u{D800}")", "error 1:2: invalid escape");
  ExpectLex(R"("\u{DFFF}")", "error 1:2: invalid escape");
  ExpectLex(R"("\u{1234567}")", "error 1:2: invalid escape");
  ExpectLex(R"("\u{}")", "error 1:2: invalid escape");
  ExpectLex(R"("\u{g}")", "error 1:2: invalid escape");
  ExpectLex(R"("\u41")", "error 1:2: invalid escape");
  ExpectLex(R"("\u{41")", "error 1:2: invalid escape");
}

void TestOtherEscapesAreRefused() {
  ExpectLex(R"("\q")", "error 1:2: invalid escape");
  ExpectLex(R"("\/")", "error 1:2: invalid escape");
  ExpectLex(R"("\0")", "error 1:2: invalid escape");
  ExpectLex(R"("ab\x")", "error 1:4: invalid escape");
}

void TestEscapedWhiteSpaceIsDropped() {
  ExpectLex("\"a\\   b\"", "str(ab) end");
  ExpectLex("\"a\\\n   b\"", "str(ab) end");
  ExpectLex("\"1\\\n\n\n2\"", "str(12) end");
  ExpectLex("\"a\\\r\n\tb\"", "str(ab) end");
  ExpectLex("\"Hello\\n\\\n   World\"", "str(Hello\\nWorld) end");
}

void TestQuotedStringErrors() {
  ExpectLex("\"abc", "error 1:1: unterminated string");
  ExpectLex("a \"abc", "error 1:3: unterminated string");
  ExpectLex("\"abc\\", "error 1:1: unterminated string");
  ExpectLex("\"a\nb\"", "error 1:3: newline in string");
  ExpectLex("\"a\r\nb\"", "error 1:3: newline in string");
  ExpectLex("\"a\xc2\x85", "error 1:3: newline in string");
}

void TestRawStrings() {
  ExpectLex("#\"a\\n\"#", "str(a\\n) end");
  ExpectLex("#\"\"#", "str() end");
  ExpectLex("#\"say \"hi\"\"#", "str(say \"hi\") end");
  ExpectLex("##\"a\"#b\"##", "str(a\"#b) end");
  ExpectLex("###\"x\"###", "str(x) end");
  ExpectLex("#\"\xc3\xa9\"#", "str(\xc3\xa9) end");
  ExpectLex("#\"a\"", "error 1:1: unterminated string");
  ExpectLex("##\"a\"#", "error 1:1: unterminated string");
  ExpectLex("#\"a\nb\"#", "error 1:4: newline in string");
  ExpectLex("#a\"b\"#", "error 1:1: invalid keyword");
}

void TestMultiLineStrings() {
  ExpectLex("\"\"\"\nhey\neveryone\n\"\"\"", "str(hey\\neveryone) end");
  ExpectLex("\"\"\"\n\"\"\"", "str() end");
  ExpectLex("\"\"\"\n  a\n  \"\"\"", "str(a) end");
  ExpectLex("\"\"\"\r\n  a\r\n  b\r\n  \"\"\"", "str(a\\nb) end");
  ExpectLex("\"\"\"\n  a\n \"\"\"", "str( a) end");
  ExpectLex("\"\"\"\n a\n   b\n \"\"\"", "str(a\\n  b) end");
  ExpectLex("\"\"\"\n\ta\n\t\"\"\"", "str(a) end");
}

void TestMultiLineStringsKeepQuotesAndEscapes() {
  ExpectLex("\"\"\"\n  say \"hi\" and \"\"hi\"\"\n  \"\"\"",
            "str(say \"hi\" and \"\"hi\"\") end");
  ExpectLex("\"\"\"\n\\\"\"\"\n\"\"\"", "str(\"\"\") end");
  ExpectLex("\"\"\"\na\\\\ b\na\\\\\\ b\n\"\"\"", "str(a\\ b\\na\\b) end");
  ExpectLex("\"\"\"\n  a\\nb\n  \"\"\"", "str(a\\nb) end");
}

void TestMultiLineStringsNormaliseLineEnds() {
  ExpectLex("\"\"\"\n  a\r\n\r\n  b\n  \"\"\"", "str(a\\n\\nb) end");
  ExpectLex(
      "\"\"\"\n  a\xe2\x80\xa8"
      "  b\n  \"\"\"",
      "str(a\\nb) end");
}

void TestMultiLineStringsDedentByTheClosingLine() {
  ExpectLex("\"\"\"\n    a\n  \n   b\n  \"\"\"", "str(  a\\n\\n b) end");
  ExpectLex("\"\"\"\n  a\n\n  b\n  \"\"\"", "str(a\\n\\nb) end");
  ExpectLex("\"\"\"\n  a\n \n  b\n  \"\"\"", "str(a\\n\\nb) end");
  ExpectLex("\"\"\"\n  a\n      \n  b\n  \"\"\"", "str(a\\n    \\nb) end");
}

void TestMultiLineStringsWithEscapedLineEnds() {
  ExpectLex("\"\"\"\n  foo \\\nbar\n  baz\n  \\   \"\"\"",
            "str(foo bar\\nbaz) end");
  ExpectLex("\"\"\"\n  foo \\\nbar\n  baz\n\\   \"\"\"",
            "str(  foo bar\\n  baz) end");
  ExpectLex("\"\"\"\n    a\n   \\\n\"\"\"", "str( a) end");
  ExpectLex("\"\"\"\n  a \\\n      b\n  \"\"\"", "str(a b) end");
}

void TestMultiLineStringErrors() {
  ExpectLex("\"\"\"abc\"\"\"",
            "error 1:1: multi-line string needs a line end after its quotes");
  ExpectLex("\"\"\"\nabc", "error 1:1: unterminated string");
  ExpectLex("\"\"\"\n  a\n  b\"\"\"",
            "error 1:1: only white space may come before the closing quotes");
  ExpectLex(
      "\"\"\"\n  a\n b\n  \"\"\"",
      "error 3:1: line does not start with the closing line's white space");
  ExpectLex(
      "\"\"\"\n\\s a\n  b\n  \"\"\"",
      "error 2:1: line does not start with the closing line's white space");
  ExpectLex("\"\"\"\n  a \\\n\"\"\"",
            "error 1:1: only white space may come before the closing quotes");
}

void TestMultiLineRawStrings() {
  ExpectLex("#\"\"\"\nhello\nworld\n\"\"\"#", "str(hello\\nworld) end");
  ExpectLex("#\"\"\"\n  a\\n\n  \"\"\"#", "str(a\\n) end");
  ExpectLex("#\"\"\"\n  say \"\"hi\"\"\n  \"\"\"#", "str(say \"\"hi\"\") end");
  ExpectLex("##\"\"\"\n  a\"\"\"#\n  \"\"\"##", "str(a\"\"\"#) end");
  ExpectLex("#\"\"\"abc\"\"\"#",
            "error 1:1: multi-line string needs a line end after its quotes");
  ExpectLex(
      "#\"\"\"\n a\n  \"\"\"#",
      "error 2:1: line does not start with the closing line's white space");
  ExpectLex("#\"\"\"\n  a", "error 1:1: unterminated string");
}

void TestPunctuation() { ExpectLex("={}();", "= { } ( ) ; end"); }

void TestWhiteSpace() {
  ExpectLex("a b", "str(a) _ str(b) end");
  ExpectLex("a   \t b", "str(a) _ str(b) end");
  ExpectLex(
      "a\xc2\xa0"
      "b",
      "str(a) _ str(b) end");
  ExpectLex(
      "a\xe3\x80\x80"
      "b",
      "str(a) _ str(b) end");
  ExpectLex(
      "a\xe2\x80\x89"
      "b",
      "str(a) _ str(b) end");
  ExpectLex(" a", "_ str(a) end");
  ExpectLex("a ", "str(a) _ end");
}

void TestLineEnds() {
  ExpectLex("a\nb", "str(a) nl str(b) end");
  ExpectLex("a\r\nb", "str(a) nl str(b) end");
  ExpectLex("a\rb", "str(a) nl str(b) end");
  ExpectLex(
      "a\xc2\x85"
      "b",
      "str(a) nl str(b) end");
  ExpectLex("a\vb", "str(a) nl str(b) end");
  ExpectLex("a\fb", "str(a) nl str(b) end");
  ExpectLex(
      "a\xe2\x80\xa8"
      "b",
      "str(a) nl str(b) end");
  ExpectLex(
      "a\xe2\x80\xa9"
      "b",
      "str(a) nl str(b) end");
  ExpectLex("a\n\nb", "str(a) nl nl str(b) end");
  ExpectLex("a\r\n\r\nb", "str(a) nl nl str(b) end");
}

void TestLineComments() {
  ExpectLex("a // note\nb", "str(a) _ nl str(b) end");
  ExpectLex("// only\n", "nl end");
  ExpectLex("a //", "str(a) _ end");
  ExpectLex("//", "_ end");
  ExpectLex("a // note", "str(a) _ end");
  ExpectLex("a // note\r\nb", "str(a) _ nl str(b) end");
  ExpectLex("a // x /* y\nb */", "error 2:4: unexpected character");
}

void TestBlockComments() {
  ExpectLex("a /* note */ b", "str(a) _ str(b) end");
  ExpectLex("a/* note */b", "str(a) _ str(b) end");
  ExpectLex("a /* x\ny */ b", "str(a) _ str(b) end");
  ExpectLex("a /* /* nested */ still */ b", "str(a) _ str(b) end");
  ExpectLex("/**/", "_ end");
  ExpectLex("/***/", "_ end");
  ExpectLex("/* a * b / c */", "_ end");
  ExpectLex("a /* open", "error 1:3: unterminated comment");
  ExpectLex("a /* /* open */", "error 1:3: unterminated comment");
}

void TestEscapedLineEnds() {
  ExpectLex("a \\\nb", "str(a) _ str(b) end");
  ExpectLex("a \\   \n   b", "str(a) _ str(b) end");
  ExpectLex("a \\\r\nb", "str(a) _ str(b) end");
  ExpectLex("a \\ // note\nb", "str(a) _ str(b) end");
  ExpectLex("a \\ /* c */ \nb", "str(a) _ str(b) end");
  ExpectLex("a \\", "str(a) _ end");
  ExpectLex("a \\ ", "str(a) _ end");
  ExpectLex("a\\\nb", "str(a) _ str(b) end");
  ExpectLex("a \\x", "error 1:3: unexpected character");
  ExpectLex("a \\ x", "error 1:3: unexpected character");
  ExpectLex("a\\b", "error 1:2: unexpected character");
}

void TestSlashdash() {
  ExpectLex("/-a", "/- str(a) end");
  ExpectLex("/- a", "/- _ str(a) end");
  ExpectLex("a /-b", "str(a) _ /- str(b) end");
  ExpectLex("/", "error 1:1: unexpected character");
  ExpectLex("/x", "error 1:1: unexpected character");
}

void TestUnexpectedCharacters() {
  ExpectLex("[", "error 1:1: unexpected character");
  ExpectLex("a]", "error 1:2: unexpected character");
}

void TestLeadingByteOrderMark() {
  ExpectLex(
      "\xef\xbb\xbf"
      "a",
      "str(a) end");
  ExpectWhere(
      "\xef\xbb\xbf"
      "a",
      "1:1 1:2");
  ExpectLex("a\xef\xbb\xbf", "error 1:2: disallowed code point");
  ExpectLex("\xef\xbb\xbf\xef\xbb\xbf", "error 1:1: disallowed code point");
}

// The direction controls are what the lexer must refuse.
// NOLINTBEGIN(misc-misleading-bidirectional)
void TestDisallowedCodePoints() {
  ExpectLex(std::string_view("a\0", 2), "error 1:2: disallowed code point");
  ExpectLex("a\x01", "error 1:2: disallowed code point");
  ExpectLex("a\x08", "error 1:2: disallowed code point");
  ExpectLex("a\x0e", "error 1:2: disallowed code point");
  ExpectLex("a\x1f", "error 1:2: disallowed code point");
  ExpectLex("a\x7f", "error 1:2: disallowed code point");
  ExpectLex("a\xe2\x80\x8e", "error 1:2: disallowed code point");
  ExpectLex("a\xe2\x80\x8f", "error 1:2: disallowed code point");
  ExpectLex("a\xe2\x80\xaa", "error 1:2: disallowed code point");
  ExpectLex("a\xe2\x80\xae", "error 1:2: disallowed code point");
  ExpectLex("a\xe2\x81\xa6", "error 1:2: disallowed code point");
  ExpectLex("a\xe2\x81\xa9", "error 1:2: disallowed code point");
  ExpectLex("a\xe2\x81\xaa", "str(a\xe2\x81\xaa) end");
}

// NOLINTEND(misc-misleading-bidirectional)

void TestDisallowedCodePointsInsideStringsAndComments() {
  ExpectLex("\"a\x01\"", "error 1:3: disallowed code point");
  ExpectLex("#\"a\x7f\"#", "error 1:4: disallowed code point");
  ExpectLex("// a\x01", "error 1:5: disallowed code point");
  ExpectLex("/* \xe2\x80\x8e */", "error 1:4: disallowed code point");
  ExpectLex(R"("\u{1}")", std::string("str(\x01) end"));
}

void TestInvalidUtf8() {
  ExpectLex("a\xff", "error 1:2: invalid UTF-8");
  ExpectLex("a\xc3", "error 1:2: invalid UTF-8");
  ExpectLex("\"\xed\xa0\x80\"", "error 1:2: invalid UTF-8");
  ExpectLex("// \xc0\x80", "error 1:4: invalid UTF-8");
}

void TestPlacesAreCountedInCodePoints() {
  ExpectWhere("a b", "1:1 1:2 1:3 1:4");
  ExpectWhere("\xc3\xa9 b", "1:1 1:2 1:3 1:4");
  ExpectWhere("\xf0\x9f\x98\x80 b", "1:1 1:2 1:3 1:4");
  ExpectLex("\xc3\xa9\xc3\xa9 \"\\q\"", "error 1:5: invalid escape");
}

void TestPlacesFollowLineEnds() {
  ExpectWhere("a\nb", "1:1 1:2 2:1 2:2");
  ExpectWhere("a\r\nb", "1:1 1:2 2:1 2:2");
  ExpectWhere("a\r\n\r\nb", "1:1 1:2 2:1 3:1 3:2");
  ExpectWhere("a\rb", "1:1 1:2 2:1 2:2");
  ExpectWhere(
      "a\xe2\x80\xa8"
      "b",
      "1:1 1:2 2:1 2:2");
  ExpectWhere("a /* x\ny */ b", "1:1 1:2 2:6 2:7");
  ExpectLex("a\nb\n \"x", "error 3:2: unterminated string");
  ExpectLex(
      "\"\"\"\n  a\n b\n  \"\"\"",
      "error 3:1: line does not start with the closing line's white space");
}

void TestPlacesOfLaterTokensFollowMultiLineStrings() {
  ExpectWhere("\"\"\"\n  a\n  \"\"\" b", "1:1 3:6 3:7 3:8");
  ExpectWhere("a \\\n  b", "1:1 1:2 2:3 2:4");
}

}  // namespace
// NOLINTEND(modernize-raw-string-literal)

int main() {
  TestEmptyTextIsOnlyTheEnd();
  TestBareIdentifiers();
  TestBareIdentifiersStopAtTheirSeparators();
  TestBareKeywordsAreRefused();
  TestKeywords();
  TestKeywordNumbers();
  TestDecimalNumbers();
  TestFractionsAndExponentsAreNotIntegers();
  TestRadixNumbers();
  TestInvalidNumbers();
  TestNumbersStopAtTheirSeparators();
  TestQuotedStrings();
  TestSingleCharacterEscapes();
  TestUnicodeEscapes();
  TestOtherEscapesAreRefused();
  TestEscapedWhiteSpaceIsDropped();
  TestQuotedStringErrors();
  TestRawStrings();
  TestMultiLineStrings();
  TestMultiLineStringsKeepQuotesAndEscapes();
  TestMultiLineStringsNormaliseLineEnds();
  TestMultiLineStringsDedentByTheClosingLine();
  TestMultiLineStringsWithEscapedLineEnds();
  TestMultiLineStringErrors();
  TestMultiLineRawStrings();
  TestPunctuation();
  TestWhiteSpace();
  TestLineEnds();
  TestLineComments();
  TestBlockComments();
  TestEscapedLineEnds();
  TestSlashdash();
  TestUnexpectedCharacters();
  TestLeadingByteOrderMark();
  TestDisallowedCodePoints();
  TestDisallowedCodePointsInsideStringsAndComments();
  TestInvalidUtf8();
  TestPlacesAreCountedInCodePoints();
  TestPlacesFollowLineEnds();
  TestPlacesOfLaterTokensFollowMultiLineStrings();
  return check_status();
}
