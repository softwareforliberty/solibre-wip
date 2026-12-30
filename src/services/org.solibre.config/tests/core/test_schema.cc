// Covers: config-service R1, R4, R38
//
// The untyped schema and its checks: each of the Schema rules, in order, the
// message that names the key path and the rule, R38's comparison, the lookup of
// a key, and the validity of a value against its key's type and constraints.
#include "core/schema.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../spec_builders.h"
#include "core/types.h"

// The limits and the values below are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::Base;
using solibre::config::Check;
using solibre::config::Colour;
using solibre::config::Constraints;
using solibre::config::Conversion;
using solibre::config::ConvertOp;
using solibre::config::DropOp;
using solibre::config::EncodedSchemaSize;
using solibre::config::IsValid;
using solibre::config::KeyId;
using solibre::config::KeyIndex;
using solibre::config::KeySpec;
using solibre::config::Kind;
using solibre::config::kNoKey;
using solibre::config::MapEnumOp;
using solibre::config::Member;
using solibre::config::MigrationStep;
using solibre::config::MoveOp;
using solibre::config::Refusal;
using solibre::config::SameShape;
using solibre::config::Scalar;
using solibre::config::SchemaTree;
using solibre::config::Value;
using solibre::config::testing::GroupSpec;
using solibre::config::testing::Spec;

constexpr double kInfinity = std::numeric_limits<double>::infinity();

KeySpec Flag(const std::string &path) {
  return Spec(path, Kind{.base = Base::kBool, .list = false},
              Value::Bool(true));
}

KeySpec Number(const std::string &path, std::int64_t value = 5) {
  return Spec(path, Kind{.base = Base::kInt, .list = false}, Value::Int(value));
}

KeySpec Text(const std::string &path, const std::string &value = "x") {
  Constraints limits;
  limits.max_length = 4096;
  return Spec(path, Kind{.base = Base::kString, .list = false},
              Value::String(value), limits);
}

SchemaTree TreeOf(std::vector<KeySpec> entries, int version = 2) {
  SchemaTree tree;
  tree.version = version;
  for (KeySpec &spec : entries) {
    tree.Add(std::move(spec));
  }
  return tree;
}

// A tree of a group, a key in it and two keys beside it, which breaks no rule.
SchemaTree Sound() {
  return TreeOf({GroupSpec("ui"), Number("ui/size"), Flag("on"), Text("name")});
}

// Whether the tree breaks the rule at the path, by Check's message.
bool BreaksRule(const SchemaTree &tree, int rule, const std::string &path) {
  const auto checked = Check(tree);
  if (checked.has_value() ||
      checked.error().refusal != Refusal::kInvalidSchema) {
    return false;
  }
  const std::string &message = checked.error().message;
  return message.starts_with(path) &&
         message.contains("rule " + std::to_string(rule) + ":");
}

void TestASoundSchemaPasses() {
  CHECK(Check(Sound()).has_value());
  CHECK(Check(TreeOf({})).has_value());
}

void TestRule1TheVersionIsFrom1To65535() {
  CHECK(BreaksRule(TreeOf({Flag("a")}, 0), 1, "schema"));
  CHECK(BreaksRule(TreeOf({Flag("a")}, -1), 1, "schema"));
  CHECK(BreaksRule(TreeOf({Flag("a")}, 65536), 1, "schema"));
  CHECK(Check(TreeOf({Flag("a")}, 1)).has_value());
  CHECK(Check(TreeOf({Flag("a")}, 65535)).has_value());
}

void TestRule2EachNameFollowsTheKeyNameRule() {
  for (const char *bad : {"Color", "1st", "a_b", "a--b", "-a", "a-"}) {
    CHECK(BreaksRule(TreeOf({Flag(bad)}), 2, bad));
  }
  CHECK(BreaksRule(TreeOf({GroupSpec("ui"), Flag("ui/Big")}), 2, "ui/Big"));
}

void TestRule2ANameIsUniqueAmongItsSiblings() {
  CHECK(BreaksRule(TreeOf({Flag("a"), Number("a")}), 2, "a"));
  CHECK(
      BreaksRule(TreeOf({GroupSpec("g"), Flag("g/a"), Flag("g/a")}), 2, "g/a"));
  // The same name under another parent is another path.
  CHECK(Check(TreeOf({GroupSpec("g"), Flag("g/a"), Flag("a")})).has_value());
}

void TestRule2NoMemberIsBoundTwice() {
  SchemaTree tree = TreeOf({Number("a"), Number("b")});
  tree.entries[0].member = Member{.offset = 0, .size = 8};
  tree.entries[1].member = Member{.offset = 4, .size = 8};
  CHECK(BreaksRule(tree, 2, "b"));
  tree.entries[1].member = Member{.offset = 8, .size = 8};
  CHECK(Check(tree).has_value());
  tree.entries[1].member = Member{.offset = 0, .size = 8};
  CHECK(BreaksRule(tree, 2, "b"));
  tree.entries[1].member = Member{.offset = 7, .size = 1};
  CHECK(BreaksRule(tree, 2, "b"));
  tree.entries[0].member = Member{.offset = 8, .size = 8};
  tree.entries[1].member = Member{.offset = 0, .size = 8};
  CHECK(Check(tree).has_value());
}

void TestRule2AGroupMayHoldTheMembersOfItsKeys() {
  SchemaTree tree =
      TreeOf({GroupSpec("g"), Number("g/a"), Number("g/b"), Number("c")});
  tree.entries[0].member = Member{.offset = 0, .size = 16};
  tree.entries[1].member = Member{.offset = 0, .size = 8};
  tree.entries[2].member = Member{.offset = 8, .size = 8};
  tree.entries[3].member = Member{.offset = 16, .size = 8};
  CHECK(Check(tree).has_value());
}

void TestRule2AGroupMayHoldAGroupWithItsOwnMembers() {
  SchemaTree tree = TreeOf({GroupSpec("g"), GroupSpec("g/h"), Number("g/h/a"),
                            Number("g/b"), Number("c")});
  tree.entries[0].member = Member{.offset = 0, .size = 24};
  tree.entries[1].member = Member{.offset = 0, .size = 16};
  tree.entries[2].member = Member{.offset = 0, .size = 8};
  tree.entries[3].member = Member{.offset = 16, .size = 8};
  tree.entries[4].member = Member{.offset = 24, .size = 8};
  CHECK(Check(tree).has_value());
}

void TestRule2AGroupBoundTwiceIsCaught() {
  SchemaTree tree =
      TreeOf({GroupSpec("g"), GroupSpec("h"), Number("g/a"), Number("h/a")});
  tree.entries[0].member = Member{.offset = 0, .size = 8};
  tree.entries[1].member = Member{.offset = 0, .size = 8};
  CHECK(BreaksRule(tree, 2, "h"));
}

void TestRule2AMemberOfNoSizeIsNotBound() {
  SchemaTree tree = TreeOf({Number("a"), Number("b")});
  CHECK(Check(tree).has_value());
  tree.entries[0].member = Member{.offset = 0, .size = 8};
  CHECK(Check(tree).has_value());
}

void TestRule3AtMost512KeysAndGroups() {
  std::vector<KeySpec> entries;
  entries.reserve(513);
  for (int i = 0; i < 512; ++i) {
    entries.push_back(Flag("k" +
                           std::string(static_cast<std::size_t>(i / 26), 'a') +
                           std::string(1, static_cast<char>('a' + i % 26))));
  }
  CHECK(Check(TreeOf(entries)).has_value());
  entries.push_back(Flag("zzzzzzzzzzzzzzzzzzzzzzzzzzz"));
  CHECK(BreaksRule(TreeOf(entries), 3, "schema"));
}

// A chain of groups `levels` deep, ending in a key.
SchemaTree Chain(int levels) {
  std::vector<KeySpec> entries;
  std::string path;
  for (int level = 1; level < levels; ++level) {
    path += (path.empty() ? "" : "/") + std::string("g");
    entries.push_back(GroupSpec(path));
  }
  entries.push_back(Flag(path.empty() ? "k" : path + "/k"));
  return TreeOf(std::move(entries));
}

void TestRule3NestedAtMost8Deep() {
  CHECK(Check(Chain(8)).has_value());
  CHECK(BreaksRule(Chain(9), 3, "g/g/g/g/g/g/g/g/k"));
}

void TestRule4ARangeHasFiniteBoundsAndMinAtMostMax() {
  Constraints range;
  range.has_range = true;
  range.int_min = 1;
  range.int_max = 10;
  CHECK(
      Check(TreeOf({Spec("n", Kind{Base::kInt, false}, Value::Int(5), range)}))
          .has_value());
  range.int_min = 10;
  range.int_max = 10;
  CHECK(
      Check(TreeOf({Spec("n", Kind{Base::kInt, false}, Value::Int(10), range)}))
          .has_value());
  range.int_min = 11;
  CHECK(BreaksRule(
      TreeOf({Spec("n", Kind{Base::kInt, false}, Value::Int(10), range)}), 4,
      "n"));
  Constraints reals;
  reals.has_range = true;
  reals.min = 0.5;
  reals.max = 0.25;
  CHECK(BreaksRule(TreeOf({Spec("d", Kind{Base::kDouble, false},
                                Value::Double(0.3), reals)}),
                   4, "d"));
  for (const double bad : {kInfinity, -kInfinity, std::nan("")}) {
    reals.min = 0;
    reals.max = bad;
    CHECK(BreaksRule(TreeOf({Spec("d", Kind{Base::kDouble, false},
                                  Value::Double(0), reals)}),
                     4, "d"));
    reals.min = bad;
    reals.max = 1;
    CHECK(BreaksRule(TreeOf({Spec("d", Kind{Base::kDouble, false},
                                  Value::Double(0), reals)}),
                     4, "d"));
  }
}

void TestRule4AMaxLengthIsFrom1To4096() {
  for (const std::uint32_t good : {1U, 64U, 4096U}) {
    Constraints limits;
    limits.max_length = good;
    CHECK(Check(TreeOf({Spec("s", Kind{Base::kString, false}, Value::String(""),
                             limits)}))
              .has_value());
  }
  for (const std::uint32_t bad : {0U, 4097U, 100000U}) {
    Constraints limits;
    limits.max_length = bad;
    CHECK(BreaksRule(TreeOf({Spec("s", Kind{Base::kString, false},
                                  Value::String(""), limits)}),
                     4, "s"));
  }
}

void TestRule4AMaxCountIsFrom1To256() {
  for (const std::uint32_t good : {1U, 256U}) {
    Constraints limits;
    limits.max_count = good;
    CHECK(Check(TreeOf({Spec("l", Kind{Base::kInt, true}, Value::List({}),
                             limits)}))
              .has_value());
  }
  for (const std::uint32_t bad : {0U, 257U}) {
    Constraints limits;
    limits.max_count = bad;
    CHECK(BreaksRule(
        TreeOf({Spec("l", Kind{Base::kInt, true}, Value::List({}), limits)}), 4,
        "l"));
  }
}

KeySpec EnumKey(const std::vector<std::string> &names,
                const std::string &default_name) {
  Constraints limits;
  limits.enum_names = names;
  return Spec("e", Kind{.base = Base::kEnum, .list = false},
              Value::String(default_name), limits);
}

void TestRule4AOneOfHas1To64UniqueKeyNames() {
  CHECK(Check(TreeOf({EnumKey({"a"}, "a")})).has_value());
  CHECK(Check(TreeOf({EnumKey({"a", "b-1"}, "b-1")})).has_value());
  CHECK(BreaksRule(TreeOf({EnumKey({}, "a")}), 4, "e"));
  CHECK(BreaksRule(TreeOf({EnumKey({"a", "a"}, "a")}), 4, "e"));
  CHECK(BreaksRule(TreeOf({EnumKey({"A"}, "A")}), 4, "e"));
  CHECK(BreaksRule(TreeOf({EnumKey({"a_b"}, "a_b")}), 4, "e"));
  std::vector<std::string> names;
  names.reserve(65);
  for (int i = 0; i < 64; ++i) {
    names.push_back("n" + std::string(1, static_cast<char>('a' + i / 8)) +
                    std::string(1, static_cast<char>('a' + i % 8)));
  }
  CHECK(Check(TreeOf({EnumKey(names, "naa")})).has_value());
  names.emplace_back("extra");
  CHECK(BreaksRule(TreeOf({EnumKey(names, "naa")}), 4, "e"));
}

void TestRule5EachDefaultIsAValidValue() {
  Constraints range;
  range.has_range = true;
  range.int_min = 1;
  range.int_max = 10;
  CHECK(BreaksRule(
      TreeOf({Spec("n", Kind{Base::kInt, false}, Value::Int(11), range)}), 5,
      "n"));
  CHECK(BreaksRule(
      TreeOf({Spec("n", Kind{Base::kInt, false}, Value::String("5"))}), 5,
      "n"));
  CHECK(BreaksRule(TreeOf({EnumKey({"a", "b"}, "c")}), 5, "e"));
  CHECK(BreaksRule(TreeOf({Text("s", std::string(4097, 'x'))}), 5, "s"));
  CHECK(Check(TreeOf({Text("s", std::string(4096, 'x'))})).has_value());
}

void TestRule6EachStepHasAnNFromOneToBelowTheVersionAndUsedOnce() {
  SchemaTree tree = TreeOf({Flag("a")}, 3);
  tree.steps.push_back(MigrationStep{.from = 1, .ops = {}});
  tree.steps.push_back(MigrationStep{.from = 2, .ops = {}});
  CHECK(Check(tree).has_value());
  for (const int bad : {0, 3, 4, -1}) {
    SchemaTree broken = TreeOf({Flag("a")}, 3);
    broken.steps.push_back(MigrationStep{.from = bad, .ops = {}});
    CHECK(BreaksRule(broken, 6, "MigrateFrom(" + std::to_string(bad) + ")"));
  }
  SchemaTree twice = TreeOf({Flag("a")}, 3);
  twice.steps.push_back(MigrationStep{.from = 1, .ops = {}});
  twice.steps.push_back(MigrationStep{.from = 1, .ops = {}});
  CHECK(BreaksRule(twice, 6, "MigrateFrom(1)"));
}

SchemaTree WithOps(std::vector<solibre::config::MigrationOp> ops) {
  SchemaTree tree = TreeOf({Flag("a")}, 2);
  tree.steps.push_back(MigrationStep{.from = 1, .ops = std::move(ops)});
  return tree;
}

void TestRule6AnOperationMayNameKeyPathsOfUpTo8Names() {
  const std::string eight = "a/b/c/d/e/f/g/h";
  CHECK(Check(WithOps({MoveOp{"old", "new"}, DropOp{"x/y"},
                       MapEnumOp{"e", {{"a", "b"}}},
                       ConvertOp{"n", Conversion::kIntToDouble}}))
            .has_value());
  CHECK(Check(WithOps({MoveOp{eight, "new"}})).has_value());
  CHECK(Check(WithOps({MoveOp{"old", eight}})).has_value());
}

void TestRule6APathOf9NamesBreaksTheRuleInEachOperation() {
  const std::string nine = "a/b/c/d/e/f/g/h/i";
  CHECK(BreaksRule(WithOps({MoveOp{nine, "new"}}), 6, "MigrateFrom(1)"));
  CHECK(BreaksRule(WithOps({MoveOp{"old", nine}}), 6, "MigrateFrom(1)"));
  CHECK(BreaksRule(WithOps({DropOp{nine}}), 6, "MigrateFrom(1)"));
  CHECK(BreaksRule(WithOps({MapEnumOp{nine, {}}}), 6, "MigrateFrom(1)"));
  CHECK(BreaksRule(WithOps({ConvertOp{nine, Conversion::kToString}}), 6,
                   "MigrateFrom(1)"));
}

void TestRule6APathThatIsNoKeyPathBreaksTheRule() {
  for (const char *bad : {"", "A", "a//b", "/a", "a/", "1a"}) {
    CHECK(BreaksRule(WithOps({DropOp{bad}}), 6, "MigrateFrom(1)"));
    CHECK(BreaksRule(WithOps({MoveOp{bad, "x"}}), 6, "MigrateFrom(1)"));
    CHECK(BreaksRule(WithOps({MoveOp{"x", bad}}), 6, "MigrateFrom(1)"));
  }
}

// Seven keys of the longest default, and one more of the length given.
SchemaTree HeavyWithALastDefaultOf(std::size_t length) {
  std::vector<KeySpec> entries;
  for (const char *name : {"a", "b", "c", "d", "e", "f", "g"}) {
    entries.push_back(Text(name, std::string(4096, 'x')));
  }
  entries.push_back(Text("h", std::string(length, 'x')));
  return TreeOf(std::move(entries));
}

void TestRule7TheEncodedSchemaIsWithin32KiB() {
  const std::size_t room =
      32768 - EncodedSchemaSize(HeavyWithALastDefaultOf(0));
  CHECK(room <= 4096);
  CHECK(EncodedSchemaSize(HeavyWithALastDefaultOf(room)) == 32768);
  CHECK(Check(HeavyWithALastDefaultOf(room)).has_value());
  CHECK(EncodedSchemaSize(HeavyWithALastDefaultOf(room + 1)) == 32769);
  CHECK(BreaksRule(HeavyWithALastDefaultOf(room + 1), 7, "schema"));
}

void TestTheFirstRuleBrokenIsTheOneReported() {
  SchemaTree tree = TreeOf({Flag("Bad"), Number("Bad")}, 0);
  CHECK(BreaksRule(tree, 1, "schema"));
  tree.version = 2;
  CHECK(BreaksRule(tree, 2, "Bad"));
  Constraints limits;
  limits.max_length = 0;
  SchemaTree both =
      TreeOf({Flag("a"), Spec("s", Kind{.base = Base::kString, .list = false},
                              Value::String("zzz"), limits)});
  both.steps.push_back(MigrationStep{.from = 0, .ops = {}});
  CHECK(BreaksRule(both, 4, "s"));
}

void TestSameShapeIgnoresDefaultsAndMigrations() {
  const SchemaTree one = Sound();
  SchemaTree other = Sound();
  CHECK(SameShape(one, other));
  other.entries[1].default_value = Value::Int(9);
  other.steps.push_back(MigrationStep{.from = 1, .ops = {}});
  other.version = 7;
  CHECK(SameShape(one, other));
}

// Whether changing the second entry of a sound schema, in the way `change`
// does, makes it of another shape than the sound one.
template <typename Change>
bool ChangeMakesAnotherShape(Change change) {
  const SchemaTree base = Sound();
  SchemaTree changed = Sound();
  change(changed.entries[1]);
  return !SameShape(base, changed) && !SameShape(changed, base);
}

void TestSameShapeSeesEachDifferenceOfAnEntry() {
  CHECK(ChangeMakesAnotherShape([](KeySpec &spec) { spec.path = "ui/other"; }));
  CHECK(ChangeMakesAnotherShape([](KeySpec &spec) { spec.depth = 2; }));
  CHECK(ChangeMakesAnotherShape([](KeySpec &spec) { spec.is_group = true; }));
  CHECK(ChangeMakesAnotherShape(
      [](KeySpec &spec) { spec.kind.base = Base::kDouble; }));
  CHECK(ChangeMakesAnotherShape([](KeySpec &spec) { spec.kind.list = true; }));
}

void TestSameShapeSeesEachDifferenceOfAConstraint() {
  CHECK(ChangeMakesAnotherShape(
      [](KeySpec &spec) { spec.constraints.has_range = true; }));
  CHECK(ChangeMakesAnotherShape(
      [](KeySpec &spec) { spec.constraints.int_min = 1; }));
  CHECK(ChangeMakesAnotherShape(
      [](KeySpec &spec) { spec.constraints.int_max = 1; }));
  CHECK(
      ChangeMakesAnotherShape([](KeySpec &spec) { spec.constraints.min = 1; }));
  CHECK(
      ChangeMakesAnotherShape([](KeySpec &spec) { spec.constraints.max = 1; }));
  CHECK(ChangeMakesAnotherShape(
      [](KeySpec &spec) { spec.constraints.max_length = 5; }));
  CHECK(ChangeMakesAnotherShape(
      [](KeySpec &spec) { spec.constraints.max_count = 5; }));
  CHECK(ChangeMakesAnotherShape(
      [](KeySpec &spec) { spec.constraints.enum_names = {"a"}; }));
}

void TestSameShapeSeesAnEntryMoreOrLess() {
  const SchemaTree base = Sound();
  SchemaTree more = Sound();
  more.Add(Flag("extra"));
  CHECK(!SameShape(base, more));
  CHECK(!SameShape(more, base));
  CHECK(SameShape(TreeOf({}), TreeOf({})));
}

void TestKeyIndexCountsTheKeysAloneInSchemaOrder() {
  const SchemaTree tree = Sound();
  CHECK(tree.KeyCount() == 3);
  CHECK(KeyIndex(tree, "ui/size") == 0);
  CHECK(KeyIndex(tree, "on") == 1);
  CHECK(KeyIndex(tree, "name") == 2);
  CHECK(tree.Key(2).path == "name");
}

void TestKeyIndexFindsNoKeyForAGroupOrAMissingPath() {
  const SchemaTree tree = Sound();
  CHECK(KeyIndex(tree, "ui") == kNoKey);
  CHECK(KeyIndex(tree, "missing") == kNoKey);
  CHECK(KeyIndex(tree, "ui/") == kNoKey);
  CHECK(KeyIndex(tree, "") == kNoKey);
  CHECK(KeyIndex(TreeOf({}), "a") == kNoKey);
}

// The bytes of the wire form of a schema, as the design lays it out: a header
// of the version, the entries and the steps (2 bytes each); each entry a depth
// and a kind (1 byte each), its name (2 bytes of length and the bytes), and for
// a key a flag byte, the range (16 bytes) when it has one, the most bytes of a
// string (4), the most elements of a list (2), the names of an enum (2 and
// each name's 2 and bytes) and the default; each step its `from` and its
// operations' count (2 bytes each) and each operation.
void TestTheEncodedSizeOfASmallSchemaIsItsBytes() {
  CHECK(EncodedSchemaSize(TreeOf({})) == 6);
  // 6 + (1 + 1 + 3 + 1 + (1 + 1)).
  CHECK(EncodedSchemaSize(TreeOf({Flag("a")})) == 14);
  // A group is its depth, kind and name alone: 6 + (2 + 3).
  CHECK(EncodedSchemaSize(TreeOf({GroupSpec("g")})) == 11);
  Constraints range;
  range.has_range = true;
  range.int_min = 1;
  range.int_max = 9;
  // 6 + (2 + 3 + 1 + 16 + (1 + 8)).
  CHECK(EncodedSchemaSize(TreeOf(
            {Spec("n", Kind{Base::kInt, false}, Value::Int(5), range)})) == 37);
  // 6 + (2 + 3 + 1 + 4 + (1 + 2 + 3)).
  CHECK(EncodedSchemaSize(TreeOf({Text("s", "abc")})) == 22);
  Constraints names;
  names.enum_names = {"on", "off"};
  // 6 + (2 + 3 + 1 + (2 + 4 + 5) + (1 + 2 + 2)).
  CHECK(EncodedSchemaSize(TreeOf({Spec("e", Kind{Base::kEnum, false},
                                       Value::String("on"), names)})) == 28);
  Constraints list;
  list.max_count = 3;
  // 6 + (2 + 3 + 1 + 2 + (1 + 1 + 2 + 2 * 8)).
  CHECK(EncodedSchemaSize(TreeOf({Spec(
            "l", Kind{Base::kInt, true},
            Value::List({Scalar(std::int64_t{1}), Scalar(std::int64_t{2})}),
            list)})) == 34);
}

void TestTheEncodedSizeCountsEachStepAndOperation() {
  SchemaTree tree = TreeOf({Flag("a")}, 9);
  const std::size_t base = EncodedSchemaSize(tree);
  tree.steps.push_back(MigrationStep{.from = 1, .ops = {}});
  CHECK(EncodedSchemaSize(tree) == base + 4);
  tree.steps[0].ops.emplace_back(MoveOp{.from = "ab", .to = "c"});
  CHECK(EncodedSchemaSize(tree) == base + 4 + (1 + 4 + 3));
  tree.steps[0].ops.emplace_back(DropOp{"xyz"});
  CHECK(EncodedSchemaSize(tree) == base + 4 + 8 + (1 + 5));
  tree.steps[0].ops.emplace_back(
      MapEnumOp{.path = "e", .map = {{"a", "bc"}, {"d", "e"}}});
  CHECK(EncodedSchemaSize(tree) == base + 4 + 8 + 6 + (1 + 3 + 2 + 7 + 6));
  tree.steps[0].ops.emplace_back(
      ConvertOp{.path = "n", .conversion = Conversion::kToList});
  CHECK(EncodedSchemaSize(tree) == base + 4 + 8 + 6 + 19 + (1 + 3 + 1));
}

Constraints Limited(std::uint32_t max_length) {
  Constraints limits;
  limits.max_length = max_length;
  return limits;
}

Constraints Ranged(std::int64_t low, std::int64_t high) {
  Constraints limits;
  limits.has_range = true;
  limits.int_min = low;
  limits.int_max = high;
  return limits;
}

Constraints RangedDoubles(double low, double high) {
  Constraints limits;
  limits.has_range = true;
  limits.min = low;
  limits.max = high;
  return limits;
}

KeySpec Typed(Base base, bool list, Constraints limits) {
  return Spec("k", Kind{.base = base, .list = list}, Value::Bool(false),
              std::move(limits));
}

void TestABoolIsValidAsABoolAlone() {
  const KeySpec spec = Typed(Base::kBool, false, {});
  CHECK(IsValid(spec, Value::Bool(true)));
  CHECK(IsValid(spec, Value::Bool(false)));
  CHECK(!IsValid(spec, Value::Int(1)));
  CHECK(!IsValid(spec, Value::String("true")));
  CHECK(!IsValid(spec, Value::List({})));
}

void TestAnIntIsValidWithinItsInclusiveRange() {
  const KeySpec spec = Typed(Base::kInt, false, Ranged(-5, 5));
  CHECK(IsValid(spec, Value::Int(-5)));
  CHECK(IsValid(spec, Value::Int(0)));
  CHECK(IsValid(spec, Value::Int(5)));
  CHECK(!IsValid(spec, Value::Int(-6)));
  CHECK(!IsValid(spec, Value::Int(6)));
  CHECK(!IsValid(spec, Value::Double(1)));
  const KeySpec free = Typed(Base::kInt, false, {});
  CHECK(IsValid(free, Value::Int(std::numeric_limits<std::int64_t>::min())));
  CHECK(IsValid(free, Value::Int(std::numeric_limits<std::int64_t>::max())));
}

void TestADoubleIsValidWithinItsInclusiveRange() {
  const KeySpec spec = Typed(Base::kDouble, false, RangedDoubles(0.5, 100));
  CHECK(IsValid(spec, Value::Double(0.5)));
  CHECK(IsValid(spec, Value::Double(100)));
  CHECK(IsValid(spec, Value::Double(3.5)));
  CHECK(!IsValid(spec, Value::Double(0.49)));
  CHECK(!IsValid(spec, Value::Double(100.01)));
  CHECK(!IsValid(spec, Value::Int(5)));
}

void TestADoubleIsValidWhenFinite() {
  const KeySpec free = Typed(Base::kDouble, false, {});
  CHECK(IsValid(free, Value::Double(-1e300)));
  CHECK(!IsValid(free, Value::Double(kInfinity)));
  CHECK(!IsValid(free, Value::Double(-kInfinity)));
  CHECK(!IsValid(free, Value::Double(std::nan(""))));
}

void TestAStringIsValidWithinItsMostBytesAndWhenUtf8() {
  const KeySpec spec = Typed(Base::kString, false, Limited(4));
  CHECK(IsValid(spec, Value::String("")));
  CHECK(IsValid(spec, Value::String("abcd")));
  CHECK(!IsValid(spec, Value::String("abcde")));
  CHECK(IsValid(spec, Value::String("\xc3\xa9\xc3\xa9")));
  CHECK(!IsValid(spec, Value::String("\xc3\xa9\xc3\xa9\xc3\xa9")));
  CHECK(!IsValid(spec, Value::String("\xff")));
  CHECK(!IsValid(spec, Value::Int(1)));
}

void TestAnEnumIsValidWhenItIsOneOfItsNames() {
  Constraints names;
  names.enum_names = {"brush", "pen"};
  const KeySpec spec = Typed(Base::kEnum, false, names);
  CHECK(IsValid(spec, Value::String("brush")));
  CHECK(IsValid(spec, Value::String("pen")));
  CHECK(!IsValid(spec, Value::String("pencil")));
  CHECK(!IsValid(spec, Value::String("")));
  CHECK(!IsValid(spec, Value::Int(0)));
}

void TestAColourIsValidAsAColourAlone() {
  const KeySpec spec = Typed(Base::kColour, false, {});
  CHECK(IsValid(spec, Value::OfColour(Colour{0xFF0000})));
  CHECK(IsValid(spec, Value::OfColour(Colour::Rgba(1, 2, 3, 0))));
  CHECK(!IsValid(spec, Value::String("#ff0000")));
}

void TestAListIsValidWithinItsMostElementsAndByEachElement() {
  Constraints limits = Ranged(0, 9);
  limits.max_count = 2;
  const KeySpec spec = Typed(Base::kInt, true, limits);
  CHECK(IsValid(spec, Value::List({})));
  CHECK(IsValid(spec, Value::List({Scalar(std::int64_t{1})})));
  CHECK(IsValid(
      spec, Value::List({Scalar(std::int64_t{1}), Scalar(std::int64_t{9})})));
  CHECK(!IsValid(spec,
                 Value::List({Scalar(std::int64_t{1}), Scalar(std::int64_t{2}),
                              Scalar(std::int64_t{3})})));
  CHECK(!IsValid(spec, Value::List({Scalar(std::int64_t{10})})));
  CHECK(!IsValid(spec, Value::List({Scalar(true)})));
  CHECK(!IsValid(spec, Value::Int(1)));
}

void TestAGroupHoldsNoValue() {
  const KeySpec spec = GroupSpec("g");
  CHECK(!IsValid(spec, Value::Bool(false)));
  CHECK(!IsValid(spec, Value::List({})));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestASoundSchemaPasses();
  TestRule1TheVersionIsFrom1To65535();
  TestRule2EachNameFollowsTheKeyNameRule();
  TestRule2ANameIsUniqueAmongItsSiblings();
  TestRule2NoMemberIsBoundTwice();
  TestRule2AGroupMayHoldTheMembersOfItsKeys();
  TestRule2AGroupMayHoldAGroupWithItsOwnMembers();
  TestRule2AGroupBoundTwiceIsCaught();
  TestRule2AMemberOfNoSizeIsNotBound();
  TestRule3AtMost512KeysAndGroups();
  TestRule3NestedAtMost8Deep();
  TestRule4ARangeHasFiniteBoundsAndMinAtMostMax();
  TestRule4AMaxLengthIsFrom1To4096();
  TestRule4AMaxCountIsFrom1To256();
  TestRule4AOneOfHas1To64UniqueKeyNames();
  TestRule5EachDefaultIsAValidValue();
  TestRule6EachStepHasAnNFromOneToBelowTheVersionAndUsedOnce();
  TestRule6AnOperationMayNameKeyPathsOfUpTo8Names();
  TestRule6APathOf9NamesBreaksTheRuleInEachOperation();
  TestRule6APathThatIsNoKeyPathBreaksTheRule();
  TestRule7TheEncodedSchemaIsWithin32KiB();
  TestTheFirstRuleBrokenIsTheOneReported();
  TestSameShapeIgnoresDefaultsAndMigrations();
  TestSameShapeSeesEachDifferenceOfAnEntry();
  TestSameShapeSeesEachDifferenceOfAConstraint();
  TestSameShapeSeesAnEntryMoreOrLess();
  TestKeyIndexCountsTheKeysAloneInSchemaOrder();
  TestKeyIndexFindsNoKeyForAGroupOrAMissingPath();
  TestTheEncodedSizeOfASmallSchemaIsItsBytes();
  TestTheEncodedSizeCountsEachStepAndOperation();
  TestABoolIsValidAsABoolAlone();
  TestAnIntIsValidWithinItsInclusiveRange();
  TestADoubleIsValidWithinItsInclusiveRange();
  TestADoubleIsValidWhenFinite();
  TestAStringIsValidWithinItsMostBytesAndWhenUtf8();
  TestAnEnumIsValidWhenItIsOneOfItsNames();
  TestAColourIsValidAsAColourAlone();
  TestAListIsValidWithinItsMostElementsAndByEachElement();
  TestAGroupHoldsNoValue();
  return check_status();
}
