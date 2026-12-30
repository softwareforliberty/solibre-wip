// Covers: config-service R58, Q2
//
// The KDL writer: the text it writes for each kind of name and value, its
// escapes, its two errors, and R58's two equalities over kdl-org's 2.0.0 test
// cases.
#include <kdl.h>

#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../equal.h"
#include "core/utf8.h"

// The texts below mix KDL's escapes with C++'s, and a raw literal would hide
// which is which; the numbers are the cases' own, and the strings hold the
// direction marks that the writer must escape.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,misc-misleading-bidirectional,modernize-raw-string-literal,readability-magic-numbers)
namespace {

using solibre::kdl::Document;
using solibre::kdl::Node;
using solibre::kdl::Null;
using solibre::kdl::Number;
using solibre::kdl::Parse;
using solibre::kdl::Value;
using solibre::kdl::Write;
using solibre::kdl::testing::Equal;

Value Text(std::string text) {
  Value value;
  value.data = std::move(text);
  return value;
}

Value Flag(bool flag) {
  Value value;
  value.data = flag;
  return value;
}

Value Digits(double number, bool is_integer, std::string text = "") {
  Value value;
  value.data = Number{
      .text = std::move(text), .value = number, .is_integer = is_integer};
  return value;
}

Node Named(std::string name) {
  Node node;
  node.name = std::move(name);
  return node;
}

Document Of(Node node) {
  Document document;
  document.nodes.push_back(std::move(node));
  return document;
}

// The text of a document, or a marker for one that can't be written.
std::string Written(const Document &document) {
  const auto text = Write(document);
  CHECK(text.has_value());
  return text.has_value() ? *text : "<error>";
}

// The written text of a node whose one argument is `value`.
std::string WrittenWith(Value value) {
  Node node = Named("n");
  node.arguments.push_back(std::move(value));
  return Written(Of(std::move(node)));
}

// R58: Parse(Write(d)) equals d, and Write(Parse(Write(d))) equals Write(d).
bool RoundTrips(const Document &document) {
  const auto written = Write(document);
  if (!written.has_value()) {
    return false;
  }
  const auto reparsed = Parse(*written);
  if (!reparsed.has_value() || !Equal(document, *reparsed)) {
    return false;
  }
  const auto again = Write(*reparsed);
  return again.has_value() && *again == *written;
}

void TestAnEmptyDocumentWritesNothing() { CHECK(Written(Document{}).empty()); }

void TestNodesAreWrittenOneToALineInOrder() {
  Document document;
  document.nodes.push_back(Named("first"));
  document.nodes.push_back(Named("second"));
  CHECK(Written(document) == "first\nsecond\n");
}

void TestEveryKindOfArgumentIsWritten() {
  Node node = Named("n");
  node.arguments.push_back(Text("a b"));
  node.arguments.push_back(Digits(1, true, "1"));
  node.arguments.push_back(Digits(-0.5, false, "-0.5"));
  node.arguments.push_back(Flag(true));
  node.arguments.push_back(Flag(false));
  Value null;
  null.data = Null{};
  node.arguments.push_back(null);
  CHECK(Written(Of(std::move(node))) ==
        "n \"a b\" 1 -0.5 #true #false #null\n");
}

void TestANumberWithTextIsWrittenAsItsText() {
  CHECK(WrittenWith(Digits(31, true, "0x1F")) == "n 0x1F\n");
  CHECK(WrittenWith(Digits(1000, false, "1e3")) == "n 1e3\n");
  CHECK(WrittenWith(Digits(1, true, "1_0")) == "n 1_0\n");
}

void TestANumberWithoutTextIsWrittenFromItsValue() {
  CHECK(WrittenWith(Digits(7, true)) == "n 7\n");
  CHECK(WrittenWith(Digits(2.5, false)) == "n 2.5\n");
  CHECK(WrittenWith(Digits(3, false)) == "n 3.0\n");
  CHECK(WrittenWith(Digits(-0.0, false)) == "n -0.0\n");
  CHECK(WrittenWith(Digits(1e21, false)) == "n 1e+21\n");
  CHECK(WrittenWith(Digits(0.1, false)) == "n 0.1\n");
}

void TestTheSpecialNumbersAreWrittenWithTheirKeywords() {
  const double infinity = std::numeric_limits<double>::infinity();
  CHECK(WrittenWith(Digits(infinity, false)) == "n #inf\n");
  CHECK(WrittenWith(Digits(-infinity, false)) == "n #-inf\n");
  CHECK(WrittenWith(Digits(std::nan(""), false)) == "n #nan\n");
}

void TestPropertiesFollowTheArgumentsInTheirOrder() {
  Node node = Named("n");
  node.properties.emplace_back("b", Digits(1, true, "1"));
  node.properties.emplace_back("a", Text("x"));
  node.arguments.push_back(Flag(true));
  CHECK(Written(Of(std::move(node))) == "n #true b=1 a=\"x\"\n");
}

void TestTypeAnnotationsAreKept() {
  Node node = Named("n");
  node.type = "node-type";
  Value typed = Text("v");
  typed.type = "u8";
  node.arguments.push_back(typed);
  node.properties.emplace_back("k", typed);
  CHECK(Written(Of(std::move(node))) == "(node-type)n (u8)\"v\" k=(u8)\"v\"\n");
}

void TestATypeThatIsNotAnIdentifierIsQuoted() {
  Node node = Named("n");
  node.type = "two words";
  CHECK(Written(Of(std::move(node))) == "(\"two words\")n\n");
}

void TestChildrenAreIndentedByFourSpaces() {
  Node child = Named("child");
  child.arguments.push_back(Digits(1, true, "1"));
  Node grandchild = Named("grandchild");
  Node middle = Named("middle");
  middle.has_children = true;
  middle.children.push_back(std::move(grandchild));
  Node parent = Named("parent");
  parent.has_children = true;
  parent.children.push_back(std::move(child));
  parent.children.push_back(std::move(middle));
  CHECK(Written(Of(std::move(parent))) ==
        "parent {\n"
        "    child 1\n"
        "    middle {\n"
        "        grandchild\n"
        "    }\n"
        "}\n");
}

void TestAnEmptyChildrenBlockIsKept() {
  Node node = Named("n");
  node.has_children = true;
  const Document document = Of(std::move(node));
  CHECK(Written(document) == "n {}\n");
  const auto reparsed = Parse(Written(document));
  CHECK(reparsed.has_value());
  if (reparsed) {
    CHECK(reparsed->nodes.front().has_children);
    CHECK(Equal(document, *reparsed));
  }
}

void TestANodeWithNoChildrenBlockWritesNone() {
  CHECK(Written(Of(Named("n"))) == "n\n");
}

void TestNamesAreBareOnlyWhenTheyCanBe() {
  const std::vector<std::pair<std::string, std::string>> names = {
      {"node", "node\n"},
      {"snake_case-1", "snake_case-1\n"},
      {"_leading", "_leading\n"},
      {"has space", "\"has space\"\n"},
      {"1st", "\"1st\"\n"},
      {"-dash", "\"-dash\"\n"},
      {"a=b", "\"a=b\"\n"},
      {"a.b", "\"a.b\"\n"},
      {"", "\"\"\n"},
      {"caf\xc3\xa9", "\"caf\xc3\xa9\"\n"},
      {"true", "\"true\"\n"},
      {"false", "\"false\"\n"},
      {"null", "\"null\"\n"},
      {"inf", "\"inf\"\n"},
      {"nan", "\"nan\"\n"},
      {"say \"hi\"", "\"say \\\"hi\\\"\"\n"},
  };
  for (const auto &[name, expected] : names) {
    CHECK(Written(Of(Named(name))) == expected);
  }
}

void TestPropertyKeysAreNamedTheSameWay() {
  Node node = Named("n");
  node.properties.emplace_back("plain", Flag(true));
  node.properties.emplace_back("two words", Flag(false));
  CHECK(Written(Of(std::move(node))) == "n plain=#true \"two words\"=#false\n");
}

void TestAStringIsAlwaysQuotedAndEscaped() {
  CHECK(WrittenWith(Text("plain")) == "n \"plain\"\n");
  CHECK(WrittenWith(Text("")) == "n \"\"\n");
  CHECK(WrittenWith(Text("a\"b\\c")) == "n \"a\\\"b\\\\c\"\n");
  CHECK(WrittenWith(Text("l1\nl2\tt\r\b\f")) == "n \"l1\\nl2\\tt\\r\\b\\f\"\n");
}

void TestControlCharactersAndLineEndsAreWrittenAsCodePoints() {
  const std::vector<std::pair<std::string, std::string>> cases = {
      {std::string("\x01", 1), "\\u{1}"},
      {std::string("a\0b", 3), "a\\u{0}b"},
      {"\x1f", "\\u{1f}"},
      {"\x7f", "\\u{7f}"},
      {"\xc2\x85", "\\u{85}"},
      {"\xe2\x80\xa8", "\\u{2028}"},
      {"\xe2\x80\xa9", "\\u{2029}"},
      {"\xe2\x80\x8e", "\\u{200e}"},
      {"\xe2\x80\xae", "\\u{202e}"},
      {"\xe2\x81\xa6", "\\u{2066}"},
      {"\xef\xbb\xbf", "\\u{feff}"},
  };
  for (const auto &[text, escaped] : cases) {
    CHECK(WrittenWith(Text(text)) == "n \"" + escaped + "\"\n");
  }
}

void TestCharactersNextToTheEscapedOnesStayAsTheyAre() {
  // The space, the tilde, the first Latin-1 letters, and the code points just
  // outside each escaped range.
  CHECK(WrittenWith(Text(" ~\xc2\xa0\xc3\xa9")) ==
        "n \" ~\xc2\xa0\xc3\xa9\"\n");
  CHECK(WrittenWith(Text("\xe2\x80\x8d\xe2\x80\x8f")) ==
        "n \"\xe2\x80\x8d\\u{200f}\"\n");
  CHECK(WrittenWith(Text("\xe2\x80\xa7\xe2\x80\xaa")) ==
        "n \"\xe2\x80\xa7\\u{202a}\"\n");
  CHECK(WrittenWith(Text("\xe2\x81\xa5\xe2\x81\xa9\xe2\x81\xaa")) ==
        "n \"\xe2\x81\xa5\\u{2069}\xe2\x81\xaa\"\n");
  CHECK(WrittenWith(Text("\xf0\x9f\x98\x80")) == "n \"\xf0\x9f\x98\x80\"\n");
}

void TestEveryEscapedStringReadsBackAsItself() {
  Node node = Named("n");
  node.arguments.push_back(
      Text("a\"b\\c\nd\te\r\x01 \x7f \xc2\x85 \xe2\x80\xa8"));
  node.arguments.push_back(Text(std::string("nul\0inside", 10)));
  CHECK(RoundTrips(Of(std::move(node))));
}

void TestTextThatIsNotUtf8IsRefusedWherever() {
  const std::string bad = "\xff\xfe";
  const auto refused = [](const Document &document) {
    const auto written = Write(document);
    return !written.has_value() && written.error().problem == "not UTF-8";
  };
  CHECK(refused(Of(Named(bad))));
  Node in_type = Named("n");
  in_type.type = bad;
  CHECK(refused(Of(std::move(in_type))));
  Node in_argument = Named("n");
  in_argument.arguments.push_back(Text(bad));
  CHECK(refused(Of(std::move(in_argument))));
  Value bad_type = Flag(true);
  bad_type.type = bad;
  Node in_value_type = Named("n");
  in_value_type.arguments.push_back(bad_type);
  CHECK(refused(Of(std::move(in_value_type))));
  Node in_key = Named("n");
  in_key.properties.emplace_back(bad, Flag(true));
  CHECK(refused(Of(std::move(in_key))));
  Node in_property = Named("n");
  in_property.properties.emplace_back("k", Text(bad));
  CHECK(refused(Of(std::move(in_property))));
  Node in_child = Named("n");
  in_child.has_children = true;
  in_child.children.push_back(Named(bad));
  CHECK(refused(Of(std::move(in_child))));
}

void TestOverlongAndSurrogateBytesAreNotUtf8() {
  for (const char *bad :
       {"\xc0\xaf", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\x80", "\xe2\x80"}) {
    CHECK(!Write(Of(Named(bad))).has_value());
  }
}

// A chain of nodes with children blocks, `levels` deep.
Document Nested(int levels) {
  Node chain = Named("n");
  chain.has_children = true;
  for (int level = 1; level < levels; ++level) {
    Node parent = Named("n");
    parent.has_children = true;
    parent.children.push_back(std::move(chain));
    chain = std::move(parent);
  }
  return Of(std::move(chain));
}

constexpr int kDepthLimit = 64;

void TestChildrenBlocksNestingToTheLimitAreWritten() {
  const Document document = Nested(kDepthLimit);
  CHECK(Write(document).has_value());
  CHECK(RoundTrips(document));
}

void TestNestingDeeperThanTheLimitIsRefused() {
  const auto written = Write(Nested(kDepthLimit + 1));
  CHECK(!written.has_value());
  if (!written.has_value()) {
    CHECK(written.error().problem == "nested too deeply");
  }
}

void TestAHandBuiltDocumentRoundTrips() {
  const auto parsed = Parse(
      "(t)node (u)\"a b\" 1 -0.0 0x1F 1e3 #true #false #null #inf #-inf #nan "
      "key=\"v\" other=(k)5 {\n  child \"x\"\n  \"quoted name\" \\\n  1\n}\n"
      "empty {}\n");
  CHECK(parsed.has_value());
  if (parsed) {
    CHECK(RoundTrips(*parsed));
  }
}

// R58's equality tells what it should: it is no more than the documents.
void TestEqualTellsDocumentsApart() {
  const Document one = Of(Named("a"));
  Node other = Named("a");
  other.has_children = true;
  CHECK(Equal(one, one));
  CHECK(!Equal(one, Of(std::move(other))));
  CHECK(!Equal(one, Of(Named("b"))));
  CHECK(!Equal(one, Document{}));
  Node typed = Named("a");
  typed.type = "t";
  CHECK(!Equal(one, Of(std::move(typed))));
}

void TestEqualComparesNumbersByValueAndKind() {
  const auto numbers = [](Value value) {
    Node node = Named("n");
    node.arguments.push_back(std::move(value));
    return Of(std::move(node));
  };
  const double nan = std::nan("");
  CHECK(Equal(numbers(Digits(nan, false)), numbers(Digits(nan, false))));
  CHECK(!Equal(numbers(Digits(-0.0, false)), numbers(Digits(0.0, false))));
  CHECK(!Equal(numbers(Digits(1, true)), numbers(Digits(1, false))));
  CHECK(!Equal(numbers(Digits(1, true)), numbers(Digits(2, true))));
  CHECK(Equal(numbers(Digits(31, true, "0x1F")),
              numbers(Digits(31, true, "31"))));
  // Past 2^53 a double stands for several integers, so the digits decide.
  CHECK(!Equal(numbers(Digits(1e19, true, "10000000000000000000")),
               numbers(Digits(1e19, true, "10000000000000000001"))));
  CHECK(Equal(numbers(Digits(1e19, true, "10_000_000_000_000_000_000")),
              numbers(Digits(1e19, true, "10000000000000000000"))));
}

// A node with an argument and a property, changed in one way by `change`: 0
// leaves it as it is, 1 changes the argument, 2 the property's value, 3 its
// key, 4 adds an argument, 5 makes the argument another kind and 6 adds a
// child.
Node Varied(int change) {
  Node node = Named("n");
  node.arguments.push_back(Text(change == 1 ? "y" : "x"));
  node.properties.emplace_back(change == 3 ? "j" : "k",
                               Text(change == 2 ? "w" : "v"));
  if (change == 4) {
    node.arguments.push_back(Text("z"));
  }
  if (change == 5) {
    node.arguments[0] = Flag(true);
  }
  if (change == 6) {
    node.has_children = true;
    node.children.push_back(Named("c"));
  }
  return node;
}

void TestEqualComparesEveryPartOfANode() {
  CHECK(Equal(Of(Varied(0)), Of(Varied(0))));
  for (int change = 1; change <= 6; ++change) {
    CHECK(!Equal(Of(Varied(0)), Of(Varied(change))));
  }
}

constexpr const char *kCases =
    "vendor/test-data/dev.kdl.spec/src/tests/test_cases/input";

// Most of the 319 inputs are not valid documents; the 232 that are give the
// parser's results that the writer must carry.
constexpr std::size_t kAcceptedCount = 232;

std::string ReadFile(const std::filesystem::path &path) {
  std::ostringstream text;
  text << std::ifstream(path, std::ios::binary).rdbuf();
  return text.str();
}

void TestEveryConformanceCaseRoundTrips() {
  std::error_code error;
  std::size_t round_tripped = 0;
  for (std::filesystem::directory_iterator it(kCases, error), end;
       !error && it != end; it.increment(error)) {
    const auto parsed = Parse(ReadFile(it->path()));
    if (!parsed.has_value()) {
      continue;
    }
    ++round_tripped;
    if (!RoundTrips(*parsed)) {
      std::cout << it->path().filename().string() << " does not round trip\n";
      CHECK(false);
    }
  }
  CHECK(!error);
  CHECK(round_tripped == kAcceptedCount);
}

// Whether the writer spells a code point with an escape, from the text it
// writes for a string of that one code point.
bool IsEscaped(char32_t code_point) {
  std::string text;
  solibre::kdl::AppendUtf8(text, code_point);
  const std::string written = WrittenWith(Text(text));
  // The text is `n "` and the string's first character.
  return written.at(3) == '\\';
}

void TestTheEdgesOfEachEscapedRangeAreEscapedAndTheirNeighboursAreNot() {
  const std::vector<char32_t> escaped = {
      0x0,    0x1f,   0x7f,   0x85,   0x2028, 0x2029, 0x200e, 0x200f, 0x202a,
      0x202b, 0x202c, 0x202d, 0x202e, 0x2066, 0x2067, 0x2068, 0x2069, 0xfeff};
  const std::vector<char32_t> plain = {
      0x20,   0x21,   0x7e,   0x84,   0x86,   0xa0,   0x2027, 0x202f,
      0x200d, 0x2010, 0x2065, 0x206a, 0xfefe, 0xff00, 0xffff, 0x10000};
  for (const char32_t code_point : escaped) {
    CHECK(IsEscaped(code_point));
  }
  for (const char32_t code_point : plain) {
    CHECK(!IsEscaped(code_point));
  }
}

void TestTheEdgesOfTheBareNameCharactersAreBareAndTheirNeighboursAreNot() {
  for (const char *bare : {"a", "z", "A", "Z", "_", "a0", "a9", "a-", "_-"}) {
    CHECK(Written(Of(Named(bare))) == std::string(bare) + "\n");
  }
  // The characters just outside each range, in a name and at its start.
  for (const char *quoted : {"`", "{", "@", "[", "a/", "a:", "a,", "a.", "0",
                             "9", "-", "a`", "a{", "a@", "a["}) {
    CHECK(Written(Of(Named(quoted))) == "\"" + std::string(quoted) + "\"\n");
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,misc-misleading-bidirectional,modernize-raw-string-literal,readability-magic-numbers)

int main() {
  TestAnEmptyDocumentWritesNothing();
  TestNodesAreWrittenOneToALineInOrder();
  TestEveryKindOfArgumentIsWritten();
  TestANumberWithTextIsWrittenAsItsText();
  TestANumberWithoutTextIsWrittenFromItsValue();
  TestTheSpecialNumbersAreWrittenWithTheirKeywords();
  TestPropertiesFollowTheArgumentsInTheirOrder();
  TestTypeAnnotationsAreKept();
  TestATypeThatIsNotAnIdentifierIsQuoted();
  TestChildrenAreIndentedByFourSpaces();
  TestAnEmptyChildrenBlockIsKept();
  TestANodeWithNoChildrenBlockWritesNone();
  TestNamesAreBareOnlyWhenTheyCanBe();
  TestPropertyKeysAreNamedTheSameWay();
  TestAStringIsAlwaysQuotedAndEscaped();
  TestControlCharactersAndLineEndsAreWrittenAsCodePoints();
  TestCharactersNextToTheEscapedOnesStayAsTheyAre();
  TestEveryEscapedStringReadsBackAsItself();
  TestTheEdgesOfEachEscapedRangeAreEscapedAndTheirNeighboursAreNot();
  TestTheEdgesOfTheBareNameCharactersAreBareAndTheirNeighboursAreNot();
  TestTextThatIsNotUtf8IsRefusedWherever();
  TestOverlongAndSurrogateBytesAreNotUtf8();
  TestChildrenBlocksNestingToTheLimitAreWritten();
  TestNestingDeeperThanTheLimitIsRefused();
  TestAHandBuiltDocumentRoundTrips();
  TestEqualTellsDocumentsApart();
  TestEqualComparesNumbersByValueAndKind();
  TestEqualComparesEveryPartOfANode();
  TestEveryConformanceCaseRoundTrips();
  return check_status();
}
