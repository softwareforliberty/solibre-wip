// Covers: config-server R25, R26, R29, R58
//
// The file's side of the type table: reading each key from its node, the
// effective values of a `config` node, and the nodes and text the server
// writes.
#include "file/fixup.h"

#include <kdl.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../support/check.h"
#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"

// The values below are the type table's, digit by digit.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::Base;
using solibre::config::Colour;
using solibre::config::Constraints;
using solibre::config::DoubleText;
using solibre::config::Effective;
using solibre::config::EffectiveResult;
using solibre::config::IsGroupNode;
using solibre::config::KeyNode;
using solibre::config::KeySpec;
using solibre::config::Kind;
using solibre::config::LastChild;
using solibre::config::ParseInteger;
using solibre::config::ReadKey;
using solibre::config::ReadResult;
using solibre::config::ReadState;
using solibre::config::Scalar;
using solibre::config::SchemaTree;
using solibre::config::Value;
using solibre::config::ValueText;
using solibre::kdl::Node;
using solibre::kdl::Number;
using solibre::kdl::Parse;

Node NodeOf(const std::string &text) {
  auto parsed = Parse(text);
  CHECK(parsed.has_value());
  CHECK(parsed->nodes.size() == 1);
  return std::move(parsed->nodes.front());
}

KeySpec Key(Kind kind, Value fallback, Constraints constraints = {}) {
  KeySpec spec;
  spec.name = "k";
  spec.path = "k";
  spec.kind = kind;
  spec.default_value = std::move(fallback);
  spec.constraints = std::move(constraints);
  return spec;
}

KeySpec Plain(Base base, Value fallback) {
  return Key(Kind{base, false}, std::move(fallback));
}

// What reading `text` as a key of `spec` gives.
ReadResult Read(const KeySpec &spec, const std::string &text) {
  const Node node = NodeOf(text);
  return ReadKey(spec, &node);
}

bool IsValue(const ReadResult &result, const Value &value) {
  return result.state == ReadState::kValid && result.value == value;
}

void Expect(bool holds, const std::string &what) {
  CHECK(holds);
  if (!holds) {
    std::fputs(what.c_str(), stderr);
  }
}

void ExpectValue(const KeySpec &spec, const std::string &text,
                 const Value &value) {
  Expect(IsValue(Read(spec, text), value), text);
}

void ExpectInvalid(const KeySpec &spec, const std::string &text) {
  Expect(Read(spec, text).state == ReadState::kInvalid, text);
}

void ExpectValid(const KeySpec &spec, const std::string &text) {
  Expect(Read(spec, text).state == ReadState::kValid, text);
}

void ExpectText(const Value &value, const std::string &text) {
  Expect(ValueText(value) == text, text);
}

void ExpectDoubleText(double value, const std::string &text) {
  Expect(DoubleText(value) == text, text);
}

void ExpectInteger(const std::string &text,
                   std::optional<std::int64_t> expected) {
  Expect(ParseInteger(text) == expected, text);
}

void TestNoNodeIsMissing() {
  const ReadResult result =
      ReadKey(Plain(Base::kBool, Value::Bool(false)), nullptr);
  CHECK(result.state == ReadState::kMissing);
}

void TestABoolIsTrueOrFalse() {
  const KeySpec spec = Plain(Base::kBool, Value::Bool(false));
  ExpectValue(spec, "k #true", Value::Bool(true));
  ExpectValue(spec, "k #false", Value::Bool(false));
  ExpectInvalid(spec, "k 1");
  ExpectInvalid(spec, "k \"true\"");
  ExpectInvalid(spec, "k #null");
}

void TestAnIntIsAnIntegerWithEveryDigitKept() {
  const KeySpec spec = Plain(Base::kInt, Value::Int(0));
  ExpectValue(spec, "k 42", Value::Int(42));
  ExpectValue(spec, "k -7", Value::Int(-7));
  ExpectValue(spec, "k 9223372036854775807",
              Value::Int(std::numeric_limits<std::int64_t>::max()));
  ExpectValue(spec, "k -9223372036854775808",
              Value::Int(std::numeric_limits<std::int64_t>::min()));
  // 2^53 + 1 is a digit a double would lose.
  ExpectValue(spec, "k 9007199254740993", Value::Int(9007199254740993));
  ExpectValue(spec, "k 0xff", Value::Int(255));
  ExpectValue(spec, "k 0o17", Value::Int(15));
  ExpectValue(spec, "k 0b101", Value::Int(5));
  ExpectValue(spec, "k 1_000", Value::Int(1000));
}

void TestAnIntOutsideInt64OrNotAnIntegerIsInvalid() {
  const KeySpec spec = Plain(Base::kInt, Value::Int(0));
  ExpectInvalid(spec, "k 9223372036854775808");
  ExpectInvalid(spec, "k -9223372036854775809");
  ExpectInvalid(spec, "k 99999999999999999999");
  ExpectInvalid(spec, "k 1.5");
  ExpectInvalid(spec, "k 1.0");
  ExpectInvalid(spec, "k \"1\"");
  ExpectInvalid(spec, "k #true");
}

void TestAnIntOutsideItsRangeIsInvalid() {
  Constraints range;
  range.has_range = true;
  range.int_min = 1;
  range.int_max = 10;
  const KeySpec spec = Key(Kind{Base::kInt, false}, Value::Int(5), range);
  ExpectValue(spec, "k 1", Value::Int(1));
  ExpectValue(spec, "k 10", Value::Int(10));
  ExpectInvalid(spec, "k 0");
  ExpectInvalid(spec, "k 11");
}

void TestADoubleIsAFiniteNumberIntegerOrNot() {
  const KeySpec spec = Plain(Base::kDouble, Value::Double(0));
  ExpectValue(spec, "k 2.5", Value::Double(2.5));
  ExpectValue(spec, "k 3", Value::Double(3.0));
  ExpectValue(spec, "k -1e3", Value::Double(-1000.0));
  ExpectInvalid(spec, "k #inf");
  ExpectInvalid(spec, "k #-inf");
  ExpectInvalid(spec, "k #nan");
  ExpectInvalid(spec, "k \"2.5\"");
}

void TestADoubleOutsideItsRangeIsInvalid() {
  Constraints range;
  range.has_range = true;
  range.min = 0.5;
  range.max = 100.0;
  const KeySpec spec = Key(Kind{Base::kDouble, false}, Value::Double(3), range);
  ExpectValue(spec, "k 0.5", Value::Double(0.5));
  ExpectInvalid(spec, "k 0.25");
  ExpectInvalid(spec, "k 100.5");
}

void TestAStringIsAStringWithinItsLength() {
  Constraints limit;
  limit.max_length = 3;
  const KeySpec spec =
      Key(Kind{Base::kString, false}, Value::String(""), limit);
  ExpectValue(spec, "k \"abc\"", Value::String("abc"));
  ExpectValue(spec, "k \"\"", Value::String(""));
  ExpectInvalid(spec, "k \"abcd\"");
  ExpectInvalid(spec, "k 1");
  ExpectInvalid(spec, "k #true");
}

void TestAnEnumIsAStringNamingOneOfTheValues() {
  Constraints names;
  names.enum_names = {"brush", "pen"};
  const KeySpec spec =
      Key(Kind{Base::kEnum, false}, Value::String("brush"), names);
  ExpectValue(spec, "k \"pen\"", Value::String("pen"));
  ExpectInvalid(spec, "k \"eraser\"");
  ExpectInvalid(spec, "k 1");
}

void TestAColourIsAHashAndSixOrEightDigitsEitherCase() {
  const KeySpec spec = Plain(Base::kColour, Value::OfColour(Colour{0}));
  ExpectValue(spec, "k \"#ff0000\"", Value::OfColour(Colour{0xFF0000}));
  ExpectValue(spec, "k \"#FF00aa\"", Value::OfColour(Colour{0xFF00AA}));
  ExpectValue(spec, "k \"#01020304\"",
              Value::OfColour(Colour::Rgba(1, 2, 3, 4)));
  ExpectValue(spec, "k \"#0A0B0Cff\"", Value::OfColour(Colour{0x0A0B0C}));
  ExpectInvalid(spec, "k \"ff0000\"");
  ExpectInvalid(spec, "k \"#ff00\"");
  ExpectInvalid(spec, "k \"#ff00000\"");
  ExpectInvalid(spec, "k \"#gg0000\"");
  ExpectInvalid(spec, "k \"#ff00zz\"");
  ExpectInvalid(spec, "k 16711680");
}

void TestAListTakesOneArgumentPerElementAndNoneWhenEmpty() {
  Constraints count;
  count.max_count = 3;
  const KeySpec spec = Key(Kind{Base::kInt, true}, Value::List({}), count);
  ExpectValue(spec, "k", Value::List({}));
  ExpectValue(spec, "k 1 2 3",
              Value::List({Scalar(std::int64_t{1}), Scalar(std::int64_t{2}),
                           Scalar(std::int64_t{3})}));
  ExpectInvalid(spec, "k 1 2 3 4");
  ExpectInvalid(spec, "k 1 \"two\"");
}

void TestEachElementOfAListMeetsTheElementsConstraints() {
  Constraints both;
  both.max_count = 4;
  both.has_range = true;
  both.int_min = 0;
  both.int_max = 5;
  const KeySpec spec = Key(Kind{Base::kInt, true}, Value::List({}), both);
  ExpectInvalid(spec, "k 1 6");
  ExpectValid(spec, "k 5 0");
}

void TestAScalarHasOneArgumentAndNothingElse() {
  const KeySpec spec = Plain(Base::kInt, Value::Int(0));
  ExpectInvalid(spec, "k");
  ExpectInvalid(spec, "k 1 2");
  ExpectInvalid(spec, "k 1 extra=2");
  ExpectInvalid(spec, "k extra=2");
  ExpectInvalid(spec, "k 1 { child }");
  ExpectInvalid(spec, "k { child }");
}

void TestAListWithPropertiesOrChildrenIsInvalid() {
  Constraints count;
  count.max_count = 3;
  const KeySpec spec = Key(Kind{Base::kInt, true}, Value::List({}), count);
  ExpectInvalid(spec, "k 1 extra=2");
  ExpectInvalid(spec, "k 1 { child }");
}

void TestTypeAnnotationsAreIgnored() {
  const KeySpec spec = Plain(Base::kInt, Value::Int(0));
  ExpectValue(spec, "(note)k (u8)7", Value::Int(7));
  const KeySpec text = Plain(Base::kString, Value::String(""));
  ExpectValue(text, "k (tag)\"x\"", Value::String("x"));
}

void TestTheLastNodeOfANameIsTheOneUsed() {
  const Node parent = NodeOf("config { a 1; b 2; a 3 }");
  CHECK(LastChild(parent, "a") == &parent.children[2]);
  CHECK(LastChild(parent, "b") == &parent.children[1]);
  CHECK(LastChild(parent, "missing") == nullptr);
}

void TestAGroupNodeHasChildrenAndNeitherArgumentNorProperty() {
  CHECK(IsGroupNode(NodeOf("g { }")));
  CHECK(IsGroupNode(NodeOf("g { a 1 }")));
  CHECK(!IsGroupNode(NodeOf("g")));
  CHECK(!IsGroupNode(NodeOf("g 1 { }")));
  CHECK(!IsGroupNode(NodeOf("g x=1 { }")));
}

KeySpec Entry(const std::string &path, Kind kind, Value fallback,
              unsigned depth, bool is_group = false) {
  KeySpec spec = Key(kind, std::move(fallback));
  spec.path = path;
  spec.name = path.substr(
      path.rfind('/') == std::string::npos ? 0 : path.rfind('/') + 1);
  spec.depth = depth;
  spec.is_group = is_group;
  return spec;
}

// foo, then a group g holding a and a group h holding b, then last.
SchemaTree Tree() {
  SchemaTree tree;
  tree.version = 2;
  tree.Add(Entry("foo", Kind{Base::kString, false}, Value::String("bar"), 0));
  tree.Add(Entry("g", Kind{}, Value::Bool(false), 0, true));
  tree.Add(Entry("g/a", Kind{Base::kInt, false}, Value::Int(1), 1));
  tree.Add(Entry("g/h", Kind{}, Value::Bool(false), 1, true));
  tree.Add(Entry("g/h/b", Kind{Base::kBool, false}, Value::Bool(true), 2));
  tree.Add(Entry("last", Kind{Base::kDouble, false}, Value::Double(2.5), 0));
  return tree;
}

EffectiveResult EffectiveOf(const std::string &text) {
  return Effective(NodeOf(text), Tree());
}

void TestEveryKeyOfAnEmptyConfigIsMissingAndServedItsDefault() {
  const EffectiveResult result = EffectiveOf("config schema=2");
  CHECK(result.values.size() == 4);
  CHECK(result.values[0] == Value::String("bar"));
  CHECK(result.values[1] == Value::Int(1));
  CHECK(result.values[2] == Value::Bool(true));
  CHECK(result.values[3] == Value::Double(2.5));
  CHECK(result.invalid.empty());
  const std::vector<std::string> all = {"foo", "g/a", "g/h/b", "last"};
  CHECK(result.missing == all);
}

void TestStoredValidValuesAreServed() {
  const EffectiveResult result = EffectiveOf(
      "config schema=2 { foo \"x\"; g { a 5; h { b #false } }; last 1.5 }");
  CHECK(result.values[0] == Value::String("x"));
  CHECK(result.values[1] == Value::Int(5));
  CHECK(result.values[2] == Value::Bool(false));
  CHECK(result.values[3] == Value::Double(1.5));
  CHECK(result.invalid.empty());
  CHECK(result.missing.empty());
}

void TestAMissingKeyInAPresentGroupIsMissingAtItsDepth() {
  const EffectiveResult result =
      EffectiveOf("config schema=2 { foo \"x\"; g { a 5 }; last 1.5 }");
  CHECK(result.values[2] == Value::Bool(true));
  const std::vector<std::string> only = {"g/h/b"};
  CHECK(result.missing == only);
}

void TestAnInvalidKeyIsServedItsDefaultAndNamed() {
  const EffectiveResult result = EffectiveOf(
      "config schema=2 { foo 1; g { a \"no\"; h { b #true } }; last 1.5 }");
  CHECK(result.values[0] == Value::String("bar"));
  CHECK(result.values[1] == Value::Int(1));
  CHECK(result.values[2] == Value::Bool(true));
  const std::vector<std::string> bad = {"foo", "g/a"};
  CHECK(result.invalid == bad);
  CHECK(result.missing.empty());
}

void TestAGroupWhoseNodeIsNotAGroupMakesItsKeysInvalid() {
  const EffectiveResult result =
      EffectiveOf("config schema=2 { foo \"x\"; g 5; last 1.5 }");
  CHECK(result.values[1] == Value::Int(1));
  CHECK(result.values[2] == Value::Bool(true));
  const std::vector<std::string> bad = {"g/a", "g/h/b"};
  CHECK(result.invalid == bad);
  CHECK(result.missing.empty());
}

void TestAnInnerGroupThatIsNotAGroupMakesItsKeysInvalid() {
  const EffectiveResult result = EffectiveOf(
      "config schema=2 { foo \"x\"; g { a 5; h x=1 { b #false } }; last 1 }");
  CHECK(result.values[1] == Value::Int(5));
  CHECK(result.values[2] == Value::Bool(true));
  const std::vector<std::string> bad = {"g/h/b"};
  CHECK(result.invalid == bad);
}

void TestAGroupWithAnArgumentIsNotAGroup() {
  const EffectiveResult result =
      EffectiveOf("config schema=2 { g 1 { a 5 }; last 1 }");
  const std::vector<std::string> bad = {"g/a", "g/h/b"};
  CHECK(result.invalid == bad);
  CHECK(result.values[1] == Value::Int(1));
}

void TestAKeyNodeInPlaceOfAnInnerGroupMakesItsKeysInvalid() {
  const EffectiveResult result =
      EffectiveOf("config schema=2 { g { a 5; h 3 } }");
  const std::vector<std::string> bad = {"g/h/b"};
  CHECK(result.invalid == bad);
  CHECK(result.values[1] == Value::Int(5));
}

void TestOfSeveralNodesOfOneNameTheLastIsUsed() {
  const EffectiveResult result = EffectiveOf(
      R"(config schema=2 { foo "first"; foo "second"; g { a 2 }; g { a 3 } })");
  CHECK(result.values[0] == Value::String("second"));
  CHECK(result.values[1] == Value::Int(3));
}

void TestOfSeveralNodesOfOneNameAnInvalidLastIsInvalid() {
  const EffectiveResult result =
      EffectiveOf("config schema=2 { foo \"fine\"; foo 5 }");
  CHECK(result.values[0] == Value::String("bar"));
  const std::vector<std::string> bad = {"foo"};
  CHECK(result.invalid == bad);
}

void TestUnknownNodesAreIgnored() {
  const EffectiveResult result =
      EffectiveOf("config schema=2 { extra 1; foo \"x\"; g { more 2; a 4 } }");
  CHECK(result.values[0] == Value::String("x"));
  CHECK(result.values[1] == Value::Int(4));
  CHECK(result.invalid.empty());
}

void TestAKeyNodeHasTheNameAndOneArgumentAndNothingElse() {
  const Node truth = KeyNode("k", Value::Bool(true));
  CHECK(truth.name == "k");
  CHECK(truth.arguments.size() == 1);
  CHECK(truth.properties.empty());
  CHECK(!truth.has_children);
  CHECK(std::get<bool>(truth.arguments[0].data));
  CHECK(!truth.arguments[0].type.has_value());
}

void TestAKeyNodeWritesNumbersAsTheirKind() {
  const Node number = KeyNode("k", Value::Int(-12));
  const auto &parsed = std::get<Number>(number.arguments[0].data);
  CHECK(parsed.text == "-12");
  CHECK(parsed.is_integer);
  const Node real = KeyNode("k", Value::Double(2.5));
  CHECK(!std::get<Number>(real.arguments[0].data).is_integer);
}

void TestAKeyNodeWritesStringsAndColoursAsStrings() {
  const Node text = KeyNode("k", Value::String("hi"));
  CHECK(std::get<std::string>(text.arguments[0].data) == "hi");
  const Node colour = KeyNode("k", Value::OfColour(Colour{0xFF0000}));
  CHECK(std::get<std::string>(colour.arguments[0].data) == "#ff0000");
}

void TestAKeyNodeWritesAListAsOneArgumentPerElement() {
  const Node list = KeyNode(
      "k", Value::List({Scalar(std::int64_t{1}), Scalar(std::int64_t{2})}));
  CHECK(list.arguments.size() == 2);
  CHECK(KeyNode("k", Value::List({})).arguments.empty());
}

void TestEveryDigitOfAnInt64IsWritten() {
  ExpectText(Value::Int(9223372036854775807), "9223372036854775807");
  ExpectText(Value::Int(std::numeric_limits<std::int64_t>::min()),
             "-9223372036854775808");
  ExpectText(Value::Int(9007199254740993), "9007199254740993");
  ExpectText(Value::Int(0), "0");
}

void TestADoubleIsWrittenInItsShortestFormWithADotOrAnExponent() {
  ExpectDoubleText(3.0, "3.0");
  ExpectDoubleText(0.1, "0.1");
  ExpectDoubleText(2.5, "2.5");
  ExpectDoubleText(-0.0, "-0.0");
  ExpectDoubleText(1e300, "1e+300");
  ExpectDoubleText(1e-300, "1e-300");
  ExpectDoubleText(123456789.125, "123456789.125");
  ExpectText(Value::Double(3.0), "3.0");
  ExpectText(Value::Double(0.1), "0.1");
}

void TestADoubleReadsBackAsTheSameValue() {
  const std::array<double, 7> values = {
      0.1, 1.0 / 3.0, 1e22, 5e-324, 1.7976931348623157e308, -2.5, 100.0};
  const KeySpec spec = Plain(Base::kDouble, Value::Double(0));
  for (const double value : values) {
    const std::string text = ValueText(Value::Double(value));
    ExpectValue(spec, "k " + text, Value::Double(value));
  }
}

void TestAColourIsWrittenInLowerCaseAndOpaqueMeansSixDigits() {
  ExpectText(Value::OfColour(Colour{0xFF00AA}), "\"#ff00aa\"");
  ExpectText(Value::OfColour(Colour::Rgba(1, 2, 3, 4)), "\"#01020304\"");
  ExpectText(Value::OfColour(Colour::Rgba(0xAB, 0xCD, 0xEF, 0xFE)),
             "\"#abcdeffe\"");
  ExpectText(Value::OfColour(Colour{0}), "\"#000000\"");
}

void TestOtherValuesAreWrittenAsTheFileWritesThem() {
  ExpectText(Value::Bool(true), "#true");
  ExpectText(Value::Bool(false), "#false");
  ExpectText(Value::String("a b"), "\"a b\"");
  ExpectText(Value::String("say \"hi\""), R"("say \"hi\"")");
  ExpectText(Value::List({}), "");
  ExpectText(Value::List({Scalar(std::int64_t{1}), Scalar(std::int64_t{2}),
                          Scalar(std::int64_t{3})}),
             "1 2 3");
  ExpectText(Value::List({Scalar(std::string("a")), Scalar(std::string("b"))}),
             R"("a" "b")");
}

void TestAStringThatIsNotUtf8HasNoText() {
  ExpectText(Value::String("\xff"), "");
}

void TestIntegerTextIsParsedByItsBase() {
  ExpectInteger("12", 12);
  ExpectInteger("+12", 12);
  ExpectInteger("-12", -12);
  ExpectInteger("1_2", 12);
  ExpectInteger("0xFF", 255);
  ExpectInteger("-0x10", -16);
  ExpectInteger("0o7", 7);
  ExpectInteger("0b11", 3);
  ExpectInteger("9223372036854775807",
                std::numeric_limits<std::int64_t>::max());
  ExpectInteger("-9223372036854775808",
                std::numeric_limits<std::int64_t>::min());
  ExpectInteger("9223372036854775808", std::nullopt);
  ExpectInteger("-9223372036854775809", std::nullopt);
  ExpectInteger("", std::nullopt);
  ExpectInteger("-", std::nullopt);
  ExpectInteger("0x", std::nullopt);
  ExpectInteger("12a", std::nullopt);
  ExpectInteger("1.5", std::nullopt);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestNoNodeIsMissing();
  TestABoolIsTrueOrFalse();
  TestAnIntIsAnIntegerWithEveryDigitKept();
  TestAnIntOutsideInt64OrNotAnIntegerIsInvalid();
  TestAnIntOutsideItsRangeIsInvalid();
  TestADoubleIsAFiniteNumberIntegerOrNot();
  TestADoubleOutsideItsRangeIsInvalid();
  TestAStringIsAStringWithinItsLength();
  TestAnEnumIsAStringNamingOneOfTheValues();
  TestAColourIsAHashAndSixOrEightDigitsEitherCase();
  TestAListTakesOneArgumentPerElementAndNoneWhenEmpty();
  TestEachElementOfAListMeetsTheElementsConstraints();
  TestAScalarHasOneArgumentAndNothingElse();
  TestAListWithPropertiesOrChildrenIsInvalid();
  TestTypeAnnotationsAreIgnored();
  TestTheLastNodeOfANameIsTheOneUsed();
  TestAGroupNodeHasChildrenAndNeitherArgumentNorProperty();
  TestEveryKeyOfAnEmptyConfigIsMissingAndServedItsDefault();
  TestStoredValidValuesAreServed();
  TestAMissingKeyInAPresentGroupIsMissingAtItsDepth();
  TestAnInvalidKeyIsServedItsDefaultAndNamed();
  TestAGroupWhoseNodeIsNotAGroupMakesItsKeysInvalid();
  TestAnInnerGroupThatIsNotAGroupMakesItsKeysInvalid();
  TestAGroupWithAnArgumentIsNotAGroup();
  TestAKeyNodeInPlaceOfAnInnerGroupMakesItsKeysInvalid();
  TestOfSeveralNodesOfOneNameTheLastIsUsed();
  TestOfSeveralNodesOfOneNameAnInvalidLastIsInvalid();
  TestUnknownNodesAreIgnored();
  TestAKeyNodeHasTheNameAndOneArgumentAndNothingElse();
  TestAKeyNodeWritesNumbersAsTheirKind();
  TestAKeyNodeWritesStringsAndColoursAsStrings();
  TestAKeyNodeWritesAListAsOneArgumentPerElement();
  TestEveryDigitOfAnInt64IsWritten();
  TestADoubleIsWrittenInItsShortestFormWithADotOrAnExponent();
  TestADoubleReadsBackAsTheSameValue();
  TestAColourIsWrittenInLowerCaseAndOpaqueMeansSixDigits();
  TestOtherValuesAreWrittenAsTheFileWritesThem();
  TestAStringThatIsNotUtf8HasNoText();
  TestIntegerTextIsParsedByItsBase();
  return check_status();
}
