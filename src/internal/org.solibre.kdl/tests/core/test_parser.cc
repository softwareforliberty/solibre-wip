// Covers: display-core R55
//
// The KDL parser: the shape of the document it builds, its errors with their
// places, its depth limit, and kdl-org's 2.0.0 test cases (every input with an
// expected output parses, every other is rejected).
#include <kdl.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"

// The texts below mix KDL's escapes with C++'s, and a raw literal would hide
// which is which.
// NOLINTBEGIN(modernize-raw-string-literal)
namespace {

using solibre::kdl::Node;
using solibre::kdl::Number;
using solibre::kdl::Parse;
using solibre::kdl::Value;

std::string Show(const Value &value) {
  std::string out;
  if (value.type) {
    out += "(" + *value.type + ")";
  }
  if (const auto *text = std::get_if<std::string>(&value.data)) {
    out += "\"" + *text + "\"";
  } else if (const auto *number = std::get_if<Number>(&value.data)) {
    out += number->text;
  } else if (const auto *flag = std::get_if<bool>(&value.data)) {
    out += *flag ? "#true" : "#false";
  } else {
    out += "#null";
  }
  return out;
}

// Showing a document recurses once for each level of children blocks.
// NOLINTBEGIN(misc-no-recursion)
std::string Show(const Node &node);

std::string Show(const std::vector<Node> &nodes) {
  std::string out;
  for (const Node &node : nodes) {
    out += out.empty() ? "" : "; ";
    out += Show(node);
  }
  return out;
}

// A node as `(type)name arg key=value { children }`.
std::string Show(const Node &node) {
  std::string out;
  if (node.type) {
    out += "(" + *node.type + ")";
  }
  out += node.name;
  for (const Value &argument : node.arguments) {
    out += " " + Show(argument);
  }
  for (const auto &[key, value] : node.properties) {
    out += " " + key + "=" + Show(value);
  }
  if (node.has_children) {
    out += " {" +
           (node.children.empty() ? "" : " " + Show(node.children) + " ") + "}";
  }
  return out;
}

// NOLINTEND(misc-no-recursion)

// The document as one line, or the error's message.
std::string Parsed(std::string_view text) {
  const auto document = Parse(text);
  if (!document.has_value()) {
    return "error " + document.error().Message();
  }
  return Show(document->nodes);
}

void ExpectParsed(std::string_view text, const std::string &expected) {
  const std::string actual = Parsed(text);
  if (actual != expected) {
    std::cout << "for \"" << text << "\" got \"" << actual << "\", wanted \""
              << expected << "\"\n";
    CHECK(false);
  }
}

void TestEmptyDocuments() {
  ExpectParsed("", "");
  ExpectParsed("\n\n", "");
  ExpectParsed("  \t ", "");
  ExpectParsed("// only a comment", "");
  ExpectParsed("/* a */ // b\n", "");
  ExpectParsed("\xef\xbb\xbf", "");
}

void TestNodeNames() {
  ExpectParsed("node", "node");
  ExpectParsed("\"quoted name\"", "quoted name");
  ExpectParsed("#\"raw\\name\"#", "raw\\name");
  ExpectParsed("\"\"", "");
  ExpectParsed("\"true\"", "true");
  ExpectParsed("\"1\"", "1");
}

void TestArgumentsOfEachKind() {
  ExpectParsed("n \"s\" bare #\"r\"#", "n \"s\" \"bare\" \"r\"");
  ExpectParsed("n 1 -2.5 0x1f 1e3", "n 1 -2.5 0x1f 1e3");
  ExpectParsed("n #true #false #null", "n #true #false #null");
  ExpectParsed("n #inf #-inf #nan", "n #inf #-inf #nan");
}

void TestProperties() {
  ExpectParsed("n a=1 b=\"x\" c=#true", "n a=1 b=\"x\" c=#true");
  ExpectParsed("n a = 1", "n a=1");
  ExpectParsed("n \"a b\"=1 #\"c\"#=2", "n a b=1 c=2");
  ExpectParsed("n 1 a=2 3", "n 1 3 a=2");
}

void TestArgumentsAndPropertiesKeepTheirOwnOrder() {
  ExpectParsed("n 1 a=2 3 b=4 5", "n 1 3 5 a=2 b=4");
}

void TestDuplicatePropertyKeepsItsPlaceAndItsLastValue() {
  ExpectParsed("n a=1 b=2 a=3", "n a=3 b=2");
}

void TestTypeAnnotations() {
  ExpectParsed("(t)n", "(t)n");
  ExpectParsed("n (u8)1 k=(f)2 (s)\"x\" (b)#true (z)#null",
               "n (u8)1 (s)\"x\" (b)#true (z)#null k=(f)2");
  ExpectParsed("( t )n", "(t)n");
  ExpectParsed("(t) n", "(t)n");
  ExpectParsed("(\"a b\")n", "(a b)n");
  ExpectParsed("n ( t /* c */ ) 1", "n (t)1");
}

void TestChildren() {
  ExpectParsed("n {}", "n {}");
  ExpectParsed("n { }", "n {}");
  ExpectParsed("n { c }", "n { c }");
  ExpectParsed("n {\n  a 1\n  b\n}", "n { a 1; b }");
  ExpectParsed("n { a; b; }", "n { a; b }");
  ExpectParsed("n { a { b { c } } }", "n { a { b { c } } }");
  ExpectParsed("n 1 k=2 { c }", "n 1 k=2 { c }");
  ExpectParsed("n {} ", "n {}");
}

void TestNodeTerminators() {
  ExpectParsed("a\nb", "a; b");
  ExpectParsed("a;b", "a; b");
  ExpectParsed("a; b;", "a; b");
  ExpectParsed("a // c\nb", "a; b");
  ExpectParsed("a\r\nb", "a; b");
  ExpectParsed("a 1;\n\n  b 2", "a 1; b 2");
}

void TestEscapedLineEndsContinueANode() {
  ExpectParsed("a 1 \\\n  2", "a 1 2");
  ExpectParsed("a \\\n  1 \\ // c\n  2", "a 1 2");
}

// "  (t)bb { c }": the child c is the eleventh code point of its line.
constexpr std::size_t kChildColumn = 11;

void ExpectPlace(const Node &node, std::size_t line, std::size_t column) {
  CHECK(node.line == line);
  CHECK(node.column == column);
}

void TestPlacesOfNodes() {
  const auto document = Parse("a\n  (t)bb { c }\n");
  CHECK(document.has_value());
  if (!document.has_value()) {
    return;
  }
  CHECK(document->nodes.size() == 2);
  ExpectPlace(document->nodes[0], 1, 1);
  ExpectPlace(document->nodes[1], 2, 3);
  ExpectPlace(document->nodes[1].children[0], 2, kChildColumn);
}

void TestSlashdashOnNodes() {
  ExpectParsed("/- a", "");
  ExpectParsed("/- a 1 k=2 { b }\nc", "c");
  ExpectParsed("a\n/- b\nc", "a; c");
  ExpectParsed("/-\n a\nb", "b");
  ExpectParsed("/- /* c */ a\nb", "b");
  ExpectParsed("n { /- a\n b }", "n { b }");
  ExpectParsed("/- a /- 1\nb", "b");
}

void TestSlashdashOnEntries() {
  ExpectParsed("n /- 1 2", "n 2");
  ExpectParsed("n 1 /-2 3", "n 1 3");
  ExpectParsed("n /- k=1 j=2", "n j=2");
  ExpectParsed("n /-\n 1 2", "n 2");
  ExpectParsed("n /- (t)1 2", "n 2");
  ExpectParsed("n a=1 /- a=2", "n a=1");
}

void TestSlashdashOnChildren() {
  ExpectParsed("n /- { c }", "n");
  ExpectParsed("n 1 /- { c } { d }", "n 1 { d }");
  ExpectParsed("n { d } /- { c }", "n { d }");
  ExpectParsed("n /- { a } { b } /- { c }", "n { b }");
  ExpectParsed("n /-\n{ c }", "n");
}

void TestErrorsInEntries() {
  ExpectParsed("n a=", "error 1:5: unexpected end of document");
  ExpectParsed("n a= ", "error 1:6: unexpected end of document");
  ExpectParsed("n =1", "error 1:3: unexpected =");
  ExpectParsed("n 1=2", "error 1:4: unexpected =");
  ExpectParsed("n a=b=c", "error 1:6: unexpected =");
  ExpectParsed("n a=/- 1", "error 1:5: unexpected /-");
  ExpectParsed("n (t)a=1", "error 1:7: unexpected =");
  ExpectParsed("n )", "error 1:3: unexpected )");
}

void TestErrorsInTypes() {
  ExpectParsed("()n", "error 1:2: unexpected )");
  ExpectParsed("(t n", "error 1:4: unexpected string");
  ExpectParsed("(t", "error 1:3: unexpected end of document");
  ExpectParsed("(t)", "error 1:4: unexpected end of document");
  ExpectParsed("(1)n", "error 1:2: unexpected number");
  ExpectParsed("(t)\nn", "error 1:4: unexpected line end");
  ExpectParsed("n (t)", "error 1:6: unexpected end of document");
  ExpectParsed("n (t)\n", "error 1:6: unexpected line end");
  ExpectParsed("n (t)=", "error 1:6: unexpected =");
  ExpectParsed("n ()1", "error 1:4: unexpected )");
  ExpectParsed("n (t u)1", "error 1:6: unexpected string");
}

void TestErrorsInNodes() {
  ExpectParsed("1", "error 1:1: unexpected number");
  ExpectParsed("#true", "error 1:1: unexpected keyword");
  ExpectParsed("=", "error 1:1: unexpected =");
  ExpectParsed("}", "error 1:1: unexpected }");
  ExpectParsed(";", "error 1:1: unexpected ;");
  ExpectParsed("a ;;", "error 1:4: unexpected ;");
  ExpectParsed("{", "error 1:1: unexpected {");
  ExpectParsed("/-", "error 1:3: unexpected end of document");
  ExpectParsed("/- ;", "error 1:4: unexpected ;");
  ExpectParsed("/-}", "error 1:3: unexpected }");
}

void TestErrorsInSpacing() {
  ExpectParsed("n\"a\"", "error 1:2: expected white space");
  ExpectParsed("n 1\"a\"", "error 1:4: expected white space");
  ExpectParsed("n \"a\"/-1", "error 1:6: expected white space");
  ExpectParsed("n(t)", "error 1:2: expected white space");
  ExpectParsed("n{}", "error 1:2: expected white space");
  ExpectParsed("n 1{}", "error 1:4: expected white space");
  ExpectParsed("n 1(t)2", "error 1:4: expected white space");
}

void TestErrorsInChildren() {
  ExpectParsed("n {", "error 1:4: unexpected end of document");
  ExpectParsed("n { a", "error 1:6: unexpected end of document");
  ExpectParsed("n { a\n", "error 2:1: unexpected end of document");
  ExpectParsed("n { ; }", "error 1:5: unexpected ;");
  ExpectParsed("n { } }", "error 1:7: unexpected }");
  ExpectParsed("n { a } b }", "error 1:9: entry after the children block");
  ExpectParsed("n {} {}", "error 1:6: second children block");
  ExpectParsed("n {} 1", "error 1:6: entry after the children block");
  ExpectParsed("n {} k=1", "error 1:6: entry after the children block");
  ExpectParsed("n /- {} 1", "error 1:9: entry after the children block");
  ExpectParsed("n {} /- 1", "error 1:9: entry after the children block");
  ExpectParsed("n {} (t)1", "error 1:6: entry after the children block");
}

void TestErrorsFromTheLexerKeepTheirPlace() {
  ExpectParsed("a \"b", "error 1:3: unterminated string");
  ExpectParsed("a\nb 0x", "error 2:3: invalid number");
  ExpectParsed("a /* b", "error 1:3: unterminated comment");
}

// The deepest nesting the parser takes, and a depth well beyond it.
constexpr int kDepthLimit = 64;
constexpr int kFarTooDeep = 70;

void TestNestingDepth() {
  std::string deep;
  std::string close;
  for (int level = 0; level < kDepthLimit; ++level) {
    deep += "a {";
    close += "}";
  }
  CHECK(Parse(deep + close).has_value());
  const auto too_deep = Parse("a {" + deep + close + "}");
  CHECK(!too_deep.has_value());
  if (!too_deep.has_value()) {
    CHECK(too_deep.error().problem == "nested too deeply");
    CHECK(too_deep.error().line == 1);
    CHECK(too_deep.error().column == 3 + (kDepthLimit * 3));
  }
}

void TestNestingDepthOfSlashdashedBlocks() {
  std::string deep;
  for (int level = 0; level < kFarTooDeep; ++level) {
    deep += "a /-{";
  }
  const auto document = Parse(deep);
  CHECK(!document.has_value());
  if (!document.has_value()) {
    CHECK(document.error().problem == "nested too deeply");
  }
}

// The conformance data: every input with an expected output must parse, and
// every other input (those ending _fail) must be refused.
constexpr const char *kCases =
    "vendor/test-data/dev.kdl.spec/src/tests/test_cases";

// The pinned 2.0.0 tag holds 319 inputs: 232 with an expected output and 87
// that end in _fail.
constexpr std::size_t kCaseCount = 319;
constexpr std::size_t kAcceptedCount = 232;

std::string ReadFile(const std::filesystem::path &path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::vector<std::filesystem::path> ListInputs(
    const std::filesystem::path &folder) {
  std::error_code error;
  std::vector<std::filesystem::path> inputs;
  for (std::filesystem::directory_iterator it(folder, error), end;
       !error && it != end; it.increment(error)) {
    if (it->path().extension() == ".kdl") {
      inputs.push_back(it->path());
    }
  }
  CHECK(!error);
  std::ranges::sort(inputs);
  return inputs;
}

void TestKdlOrgCases() {
  const std::filesystem::path root = kCases;
  const std::vector<std::filesystem::path> inputs = ListInputs(root / "input");
  CHECK(inputs.size() == kCaseCount);
  std::size_t accepted_count = 0;
  for (const auto &input : inputs) {
    std::error_code error;
    const bool accepted = std::filesystem::exists(
        root / "expected_kdl" / input.filename(), error);
    accepted_count += accepted ? 1 : 0;
    if (Parse(ReadFile(input)).has_value() != accepted) {
      std::cout << input.filename().string()
                << (accepted ? ": refused\n" : ": accepted\n");
      CHECK(false);
    }
  }
  CHECK(accepted_count == kAcceptedCount);
}

}  // namespace
// NOLINTEND(modernize-raw-string-literal)

int main() {
  TestEmptyDocuments();
  TestNodeNames();
  TestArgumentsOfEachKind();
  TestProperties();
  TestArgumentsAndPropertiesKeepTheirOwnOrder();
  TestDuplicatePropertyKeepsItsPlaceAndItsLastValue();
  TestTypeAnnotations();
  TestChildren();
  TestNodeTerminators();
  TestEscapedLineEndsContinueANode();
  TestPlacesOfNodes();
  TestSlashdashOnNodes();
  TestSlashdashOnEntries();
  TestSlashdashOnChildren();
  TestErrorsInEntries();
  TestErrorsInTypes();
  TestErrorsInNodes();
  TestErrorsInSpacing();
  TestErrorsInChildren();
  TestErrorsFromTheLexerKeepTheirPlace();
  TestNestingDepth();
  TestNestingDepthOfSlashdashedBlocks();
  TestKdlOrgCases();
  return check_status();
}
