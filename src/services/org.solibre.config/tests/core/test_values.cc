// Covers: config-service R3, R8, R38
//
// A config's values: indexed by key, the defaults of a schema, the keys two
// sets of values differ in, and the size a value has on the wire.
#include "core/values.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "core/schema.h"
#include "core/types.h"

// The sizes below are the design's wire layout, byte by byte.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::Base;
using solibre::config::Colour;
using solibre::config::Defaults;
using solibre::config::Diff;
using solibre::config::EncodedSize;
using solibre::config::KeyId;
using solibre::config::KeySpec;
using solibre::config::Kind;
using solibre::config::Scalar;
using solibre::config::SchemaTree;
using solibre::config::Value;
using solibre::config::Values;

KeySpec KeyOf(const std::string &path, Kind kind, Value default_value) {
  KeySpec spec;
  spec.name = path.substr(
      path.rfind('/') == std::string::npos ? 0 : path.rfind('/') + 1);
  spec.path = path;
  spec.kind = kind;
  spec.default_value = std::move(default_value);
  return spec;
}

KeySpec GroupOf(const std::string &path) {
  KeySpec spec = KeyOf(path, Kind{}, Value::Bool(false));
  spec.is_group = true;
  return spec;
}

// A group around the second and third of four keys.
SchemaTree Tree() {
  SchemaTree tree;
  tree.version = 1;
  tree.Add(KeyOf("first", Kind{.base = Base::kBool, .list = false},
                 Value::Bool(true)));
  tree.Add(GroupOf("g"));
  tree.Add(KeyOf("g/second", Kind{.base = Base::kInt, .list = false},
                 Value::Int(7)));
  tree.Add(KeyOf("g/third", Kind{.base = Base::kString, .list = false},
                 Value::String("x")));
  tree.Add(KeyOf("fourth", Kind{.base = Base::kDouble, .list = false},
                 Value::Double(2.5)));
  return tree;
}

void TestTheDefaultsAreEachKeysDefaultInKeyOrderAndGroupsHaveNone() {
  const Values defaults = Defaults(Tree());
  CHECK(defaults.size() == 4);
  CHECK(defaults[0] == Value::Bool(true));
  CHECK(defaults[1] == Value::Int(7));
  CHECK(defaults[2] == Value::String("x"));
  CHECK(defaults[3] == Value::Double(2.5));
}

void TestASchemaOfNoKeysHasNoValues() {
  CHECK(Defaults(SchemaTree{}).empty());
  SchemaTree groups;
  groups.Add(GroupOf("g"));
  CHECK(Defaults(groups).empty());
}

void TestNoDifferenceIsNoKeys() {
  const Values values = Defaults(Tree());
  CHECK(Diff(values, values).empty());
  CHECK(Diff({}, {}).empty());
}

void TestDiffGivesTheChangedKeysInKeyOrder() {
  const Values before = Defaults(Tree());
  Values after = before;
  after[2] = Value::String("y");
  CHECK(Diff(before, after) == std::vector<KeyId>{2});
  after[0] = Value::Bool(false);
  after[3] = Value::Double(3);
  CHECK(Diff(before, after) == (std::vector<KeyId>{0, 2, 3}));
  CHECK(Diff(after, before) == (std::vector<KeyId>{0, 2, 3}));
}

void TestAValueOfAnotherKindIsADifference() {
  const Values before = {Value::Int(1)};
  const Values after = {Value::Double(1)};
  CHECK(Diff(before, after) == std::vector<KeyId>{0});
}

void TestDiffComparesEachElementOfAList() {
  const Values before = {
      Value::List({Scalar(std::int64_t{1}), Scalar(std::int64_t{2})})};
  CHECK(Diff(before, before).empty());
  CHECK(Diff(before, {Value::List({Scalar(std::int64_t{1}),
                                   Scalar(std::int64_t{3})})}) ==
        std::vector<KeyId>{0});
  CHECK(Diff(before, {Value::List({Scalar(std::int64_t{1})})}) ==
        std::vector<KeyId>{0});
  CHECK(Diff(before, {Value::List({})}) == std::vector<KeyId>{0});
}

void TestAKeyOneSetLacksDiffersWhicheverSetIsShort() {
  const Values one = {Value::Int(1)};
  const Values two = {Value::Int(1), Value::Int(2)};
  CHECK(Diff(one, two) == std::vector<KeyId>{1});
  CHECK(Diff(two, one) == std::vector<KeyId>{1});
  CHECK(Diff({}, two) == (std::vector<KeyId>{0, 1}));
}

void TestAColourDiffersByEachChannel() {
  const Values before = {Value::OfColour(Colour::Rgba(1, 2, 3, 4))};
  CHECK(Diff(before, {Value::OfColour(Colour::Rgba(1, 2, 3, 4))}).empty());
  CHECK(Diff(before, {Value::OfColour(Colour::Rgba(9, 2, 3, 4))}).size() == 1);
  CHECK(Diff(before, {Value::OfColour(Colour::Rgba(1, 9, 3, 4))}).size() == 1);
  CHECK(Diff(before, {Value::OfColour(Colour::Rgba(1, 2, 9, 4))}).size() == 1);
  CHECK(Diff(before, {Value::OfColour(Colour::Rgba(1, 2, 3, 9))}).size() == 1);
}

void TestEachScalarIsATagAndItsPayload() {
  CHECK(EncodedSize(Value::Bool(true)) == 2);
  CHECK(EncodedSize(Value::Int(-5)) == 9);
  CHECK(EncodedSize(Value::Double(0.5)) == 9);
  CHECK(EncodedSize(Value::OfColour(Colour{0x112233})) == 5);
  CHECK(EncodedSize(Value::String("")) == 3);
  CHECK(EncodedSize(Value::String("abcde")) == 8);
}

void TestAListIsATagAnElementTagACountAndItsPayloads() {
  CHECK(EncodedSize(Value::List({})) == 4);
  CHECK(EncodedSize(Value::List(
            {Scalar(std::int64_t{1}), Scalar(std::int64_t{2})})) == 4 + 8 + 8);
  CHECK(EncodedSize(Value::List({Scalar(true), Scalar(false), Scalar(true)})) ==
        4 + 3);
  CHECK(EncodedSize(Value::List({Scalar(0.5)})) == 4 + 8);
  CHECK(EncodedSize(Value::List({Scalar(Colour{1}), Scalar(Colour{2})})) ==
        4 + 8);
  CHECK(EncodedSize(Value::List({Scalar(std::string("ab")),
                                 Scalar(std::string(""))})) == 4 + 4 + 2);
}

void TestTheSizeOfValuesIsTheSumOfEachValue() {
  CHECK(EncodedSize(Values{}) == 0);
  CHECK(EncodedSize(Defaults(Tree())) == 2 + 9 + 4 + 9);
  const Values two = {Value::Bool(true), Value::String("abc")};
  CHECK(EncodedSize(two) == 2 + 6);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheDefaultsAreEachKeysDefaultInKeyOrderAndGroupsHaveNone();
  TestASchemaOfNoKeysHasNoValues();
  TestNoDifferenceIsNoKeys();
  TestDiffGivesTheChangedKeysInKeyOrder();
  TestAValueOfAnotherKindIsADifference();
  TestDiffComparesEachElementOfAList();
  TestAKeyOneSetLacksDiffersWhicheverSetIsShort();
  TestAColourDiffersByEachChannel();
  TestEachScalarIsATagAndItsPayload();
  TestAListIsATagAnElementTagACountAndItsPayloads();
  TestTheSizeOfValuesIsTheSumOfEachValue();
  return check_status();
}
