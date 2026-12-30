// Covers: config-service R1, R2, R3
//
// The typed builder over the facade: what a struct's members become in the
// untyped schema (keys, groups, kinds, constraints, defaults, members and
// migrations), how a key's value is read from a `T` and written back, and the
// `invalid-schema` an unsound schema gets.
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "config.h"
#include "core/schema.h"
#include "core/types.h"
#include "sys/internal.h"

// The numbers below are the spec's: ranges, limits and depths.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::Base;
using solibre::config::Colour;
using solibre::config::Conversion;
using solibre::config::Convert;
using solibre::config::Drop;
using solibre::config::KeyId;
using solibre::config::KeySpec;
using solibre::config::Kind;
using solibre::config::MapEnum;
using solibre::config::MaxCount;
using solibre::config::MaxLength;
using solibre::config::Member;
using solibre::config::MigrationOp;
using solibre::config::OneOf;
using solibre::config::Range;
using solibre::config::Refusal;
using solibre::config::Rename;
using solibre::config::Scalar;
using solibre::config::Schema;
using solibre::config::SchemaTree;
using solibre::config::Value;
using solibre::config::detail::Internal;
using solibre::testing::Expect;

enum class Tool { kBrush, kPen, kEraser };

struct Paint {
  std::string foo = "bar";
  struct InitialStates {
    Tool initial_tool = Tool::kBrush;
    Colour color{0xFF0000};
    double stroke_size = 3.5;
  } initial_states;
  std::string unbound = "mine";
};

std::expected<Schema<Paint>, solibre::config::Error> PaintSchema() {
  return Schema<Paint>::Builder(2)
      .Key("foo", &Paint::foo, MaxLength{64})
      .Group("initial-states", &Paint::initial_states,
             [](auto &g) {
               g.Key("initial-tool", &Paint::InitialStates::initial_tool,
                     OneOf<Tool>{{Tool::kBrush, "brush"},
                                 {Tool::kPen, "pen"},
                                 {Tool::kEraser, "eraser"}});
               g.Key("color", &Paint::InitialStates::color);
               g.Key("stroke-size", &Paint::InitialStates::stroke_size,
                     Range<double>{.min = 0.5, .max = 100.0});
             })
      .MigrateFrom(1, {Rename("tool", "initial-states/initial-tool")})
      .Build();
}

SchemaTree TreeOf(
    const std::expected<Schema<Paint>, solibre::config::Error> &s) {
  CHECK(s.has_value());
  return s.has_value() ? Internal::Tree(*s) : SchemaTree{};
}

std::vector<std::string> PathsOf(const SchemaTree &tree) {
  std::vector<std::string> paths;
  paths.reserve(tree.entries.size());
  for (const KeySpec &entry : tree.entries) {
    paths.push_back(entry.path);
  }
  return paths;
}

// Where the member `at` sits within the struct `whole`.
template <class W, class M>
std::size_t OffsetIn(const W &whole, const M &at) {
  return std::bit_cast<std::uintptr_t>(&at) -
         std::bit_cast<std::uintptr_t>(&whole);
}

void TestEachKeyAndGroupIsAnEntryInOrderWithItsDepth() {
  const SchemaTree tree = TreeOf(PaintSchema());
  const std::vector<std::string> paths = {
      "foo", "initial-states", "initial-states/initial-tool",
      "initial-states/color", "initial-states/stroke-size"};
  CHECK(PathsOf(tree) == paths);
  CHECK(tree.version == 2);
  CHECK(tree.KeyCount() == 4);
  CHECK(tree.entries[1].is_group);
  CHECK(tree.entries[1].depth == 0);
  CHECK(tree.entries[2].depth == 1);
  CHECK(!tree.entries[2].is_group);
}

void TestEachKeyHasItsKindAndDefaultFromTheStruct() {
  const SchemaTree tree = TreeOf(PaintSchema());
  CHECK(tree.Key(0).kind == (Kind{Base::kString, false}));
  CHECK(tree.Key(0).default_value == Value::String("bar"));
  CHECK(tree.Key(1).kind == (Kind{Base::kEnum, false}));
  CHECK(tree.Key(1).default_value == Value::String("brush"));
  CHECK(tree.Key(2).kind == (Kind{Base::kColour, false}));
  CHECK(tree.Key(2).default_value == Value::OfColour(Colour{0xFF0000}));
  CHECK(tree.Key(3).kind == (Kind{Base::kDouble, false}));
  CHECK(tree.Key(3).default_value == Value::Double(3.5));
}

void TestConstraintsReachTheUntypedSchema() {
  const SchemaTree tree = TreeOf(PaintSchema());
  CHECK(tree.Key(0).constraints.max_length == 64);
  const std::vector<std::string> names = {"brush", "pen", "eraser"};
  CHECK(tree.Key(1).constraints.enum_names == names);
  CHECK(!tree.Key(2).constraints.has_range);
  CHECK(tree.Key(3).constraints.has_range);
  CHECK(tree.Key(3).constraints.min == 0.5);
  CHECK(tree.Key(3).constraints.max == 100.0);
}

void TestEachMemberIsItsOffsetAndSizeWithinTheRootStruct() {
  const SchemaTree tree = TreeOf(PaintSchema());
  const Paint sample;
  CHECK(tree.Key(0).member ==
        (Member{OffsetIn(sample, sample.foo), sizeof(std::string)}));
  CHECK(tree.entries[1].member ==
        (Member{OffsetIn(sample, sample.initial_states),
                sizeof(Paint::InitialStates)}));
  CHECK(tree.Key(1).member ==
        (Member{OffsetIn(sample, sample.initial_states.initial_tool),
                sizeof(Tool)}));
  CHECK(
      tree.Key(2).member ==
      (Member{OffsetIn(sample, sample.initial_states.color), sizeof(Colour)}));
  CHECK(tree.Key(3).member ==
        (Member{OffsetIn(sample, sample.initial_states.stroke_size),
                sizeof(double)}));
}

void TestAMigrationStepIsKeptWithItsOperations() {
  const SchemaTree tree = TreeOf(PaintSchema());
  CHECK(tree.steps.size() == 1);
  CHECK(tree.steps[0].from == 1);
  CHECK(tree.steps[0].ops.size() == 1);
  CHECK(tree.steps[0].ops[0] == (MigrationOp{solibre::config::MoveOp{
                                    "tool", "initial-states/initial-tool"}}));
}

struct Deep {
  struct A {
    struct B {
      struct C {
        bool on = true;
      } c;
      std::int64_t count = 7;
    } b;
  } a;
};

void TestNestedGroupsComposeTheirPathsDepthsAndMembers() {
  const auto schema = Schema<Deep>::Builder(1)
                          .Group("a", &Deep::a,
                                 [](auto &a) {
                                   a.Group("b", &Deep::A::b, [](auto &b) {
                                     b.Group("c", &Deep::A::B::c, [](auto &c) {
                                       c.Key("on", &Deep::A::B::C::on);
                                     });
                                     b.Key("count", &Deep::A::B::count);
                                   });
                                 })
                          .Build();
  CHECK(schema.has_value());
  if (!schema.has_value()) {
    return;
  }
  const SchemaTree tree = Internal::Tree(*schema);
  const std::vector<std::string> paths = {"a", "a/b", "a/b/c", "a/b/c/on",
                                          "a/b/count"};
  CHECK(PathsOf(tree) == paths);
  CHECK(tree.entries[3].depth == 3);
  const Deep sample;
  CHECK(tree.Key(0).member.offset == OffsetIn(sample, sample.a.b.c.on));
  CHECK(tree.Key(1).member.offset == OffsetIn(sample, sample.a.b.count));
}

void TestAKeyIsReadFromAndWrittenToItsMemberByKeyId() {
  const auto schema = PaintSchema();
  CHECK(schema.has_value());
  if (!schema.has_value()) {
    return;
  }
  Paint paint;
  paint.initial_states.initial_tool = Tool::kEraser;
  Expect(Internal::Read(*schema, paint, 1) == Value::String("eraser"), "enum");
  Expect(Internal::Read(*schema, paint, 3) == Value::Double(3.5), "double");
  Paint fresh;
  Internal::Write(*schema, fresh, 0, Value::String("baz"));
  Internal::Write(*schema, fresh, 1, Value::String("pen"));
  Internal::Write(*schema, fresh, 3, Value::Double(9.0));
  CHECK(fresh.foo == "baz");
  CHECK(fresh.initial_states.initial_tool == Tool::kPen);
  CHECK(fresh.initial_states.stroke_size == 9.0);
}

void TestAValueThatIsNotAnEnumsNameLeavesTheMemberAsItWas() {
  const auto schema = PaintSchema();
  CHECK(schema.has_value());
  if (!schema.has_value()) {
    return;
  }
  Paint paint;
  paint.initial_states.initial_tool = Tool::kPen;
  Internal::Write(*schema, paint, 1, Value::String("nonesuch"));
  CHECK(paint.initial_states.initial_tool == Tool::kPen);
  Internal::Write(*schema, paint, 1, Value::Int(3));
  CHECK(paint.initial_states.initial_tool == Tool::kPen);
}

void TestAMemberTheSchemaDoesNotBindIsNoKeyAndStaysItsDefault() {
  const auto schema = PaintSchema();
  CHECK(schema.has_value());
  if (!schema.has_value()) {
    return;
  }
  for (KeyId id = 0; id < 4; ++id) {
    Paint paint;
    paint.unbound = "changed";
    Internal::Write(*schema, paint, id, Internal::Read(*schema, Paint{}, id));
    CHECK(paint.unbound == "changed");
  }
  CHECK(Internal::Tree(*schema).KeyCount() == 4);
}

struct Lists {
  std::vector<std::int64_t> numbers = {1, 2};
  std::vector<Tool> tools = {Tool::kPen};
  std::vector<std::string> tags;
};

std::expected<Schema<Lists>, solibre::config::Error> ListsSchema() {
  return Schema<Lists>::Builder(1)
      .Key("numbers", &Lists::numbers, MaxCount{5},
           Range<int>{.min = 0, .max = 9})
      .Key("tools", &Lists::tools, MaxCount{3},
           OneOf<Tool>{{Tool::kBrush, "brush"}, {Tool::kPen, "pen"}})
      .Key("tags", &Lists::tags, MaxCount{4}, MaxLength{8})
      .Build();
}

void TestAListIsAKeyOfListKindWithItsConstraintsAndDefaultElements() {
  const auto schema = ListsSchema();
  CHECK(schema.has_value());
  if (!schema.has_value()) {
    return;
  }
  const SchemaTree tree = Internal::Tree(*schema);
  CHECK(tree.Key(0).kind == (Kind{Base::kInt, true}));
  CHECK(tree.Key(0).constraints.max_count == 5);
  CHECK(tree.Key(0).constraints.int_max == 9);
  CHECK(tree.Key(0).default_value ==
        Value::List({Scalar(std::int64_t{1}), Scalar(std::int64_t{2})}));
  CHECK(tree.Key(1).kind == (Kind{Base::kEnum, true}));
  CHECK(tree.Key(1).default_value == Value::List({Scalar(std::string("pen"))}));
  CHECK(tree.Key(2).default_value == Value::List({}));
}

void TestAListOfEnumsIsWrittenFromTheNamesOfItsElements() {
  const auto schema = ListsSchema();
  CHECK(schema.has_value());
  if (!schema.has_value()) {
    return;
  }
  Lists lists;
  Internal::Write(
      *schema, lists, 1,
      Value::List({Scalar(std::string("brush")), Scalar(std::string("pen"))}));
  CHECK((lists.tools == std::vector<Tool>{Tool::kBrush, Tool::kPen}));
  CHECK(
      Internal::Read(*schema, lists, 1) ==
      Value::List({Scalar(std::string("brush")), Scalar(std::string("pen"))}));
}

struct Flat {
  bool on = true;
  bool off = false;
  std::int64_t count = 5;
  Tool tool = Tool::kPen;
};

void TestMigrationStepsAreSortedAndEachOperationIsKept() {
  const auto schema =
      Schema<Flat>::Builder(4)
          .Key("on", &Flat::on)
          .MigrateFrom(3, {Drop("z")})
          .MigrateFrom(1, {Rename("a", "b"), MapEnum("m", {{"x", "y"}}),
                           Convert("n", Conversion::kIntToDouble)})
          .Build();
  CHECK(schema.has_value());
  if (!schema.has_value()) {
    return;
  }
  const SchemaTree tree = Internal::Tree(*schema);
  CHECK(tree.steps.size() == 2);
  CHECK(tree.steps[0].from == 1);
  CHECK(tree.steps[0].ops.size() == 3);
  CHECK(tree.steps[1].from == 3);
  CHECK(tree.steps[1].ops ==
        std::vector<MigrationOp>{solibre::config::DropOp{"z"}});
}

// Builds a schema and says its Build gave `invalid-schema` with a message that
// starts with `path` and names `rule`.
template <class T>
void ExpectInvalidSchema(
    const std::expected<Schema<T>, solibre::config::Error> &built,
    const std::string &path, int rule) {
  const std::string start = path + ": rule " + std::to_string(rule) + ":";
  Expect(!built.has_value() &&
             built.error().refusal == Refusal::kInvalidSchema &&
             built.error().message.starts_with(start),
         start);
}

void TestAVersionOutsideItsRuleIsInvalidAndNamesRule1() {
  ExpectInvalidSchema<Flat>(
      Schema<Flat>::Builder(0).Key("on", &Flat::on).Build(), "schema", 1);
  ExpectInvalidSchema<Flat>(
      Schema<Flat>::Builder(65536).Key("on", &Flat::on).Build(), "schema", 1);
}

void TestANameThatIsNoKeyNameIsInvalidAndNamesTheKey() {
  ExpectInvalidSchema<Flat>(
      Schema<Flat>::Builder(1).Key("Bad", &Flat::on).Build(), "Bad", 2);
}

void TestANameUsedTwiceOrAMemberBoundTwiceIsInvalid() {
  ExpectInvalidSchema<Flat>(
      Schema<Flat>::Builder(1).Key("a", &Flat::on).Key("a", &Flat::off).Build(),
      "a", 2);
  ExpectInvalidSchema<Flat>(
      Schema<Flat>::Builder(1).Key("a", &Flat::on).Key("b", &Flat::on).Build(),
      "b", 2);
}

void TestARangeThatIsBackwardsIsInvalidAtItsKey() {
  ExpectInvalidSchema<Flat>(
      Schema<Flat>::Builder(1)
          .Key("count", &Flat::count, Range<int>{.min = 9, .max = 1})
          .Build(),
      "count", 4);
}

void TestAnEnumNameOrValueUsedTwiceIsInvalidAtItsKeyInsideAGroup() {
  struct Holder {
    struct Inner {
      Tool tool = Tool::kPen;
    } inner;
  };
  ExpectInvalidSchema<Holder>(
      Schema<Holder>::Builder(1)
          .Group("inner", &Holder::inner,
                 [](auto &g) {
                   g.Key("tool", &Holder::Inner::tool,
                         OneOf<Tool>{{Tool::kBrush, "a"}, {Tool::kPen, "a"}});
                 })
          .Build(),
      "inner/tool", 4);
  ExpectInvalidSchema<Flat>(
      Schema<Flat>::Builder(1)
          .Key("tool", &Flat::tool,
               OneOf<Tool>{{Tool::kBrush, "a"}, {Tool::kBrush, "b"}})
          .Build(),
      "tool", 4);
}

void TestADefaultThatFailsItsConstraintsIsInvalidAtItsKey() {
  ExpectInvalidSchema<Flat>(
      Schema<Flat>::Builder(1)
          .Key("count", &Flat::count, Range<int>{.min = 10, .max = 20})
          .Build(),
      "count", 5);
}

void TestAStepFromAVersionNotBelowTheSchemasIsInvalid() {
  ExpectInvalidSchema<Flat>(Schema<Flat>::Builder(2)
                                .Key("on", &Flat::on)
                                .MigrateFrom(2, {Drop("z")})
                                .Build(),
                            "MigrateFrom(2)", 6);
}

void TestTheFirstRuleBrokenIsTheOneNamed() {
  ExpectInvalidSchema<Flat>(
      Schema<Flat>::Builder(0).Key("Bad", &Flat::on).Build(), "schema", 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEachKeyAndGroupIsAnEntryInOrderWithItsDepth();
  TestEachKeyHasItsKindAndDefaultFromTheStruct();
  TestConstraintsReachTheUntypedSchema();
  TestEachMemberIsItsOffsetAndSizeWithinTheRootStruct();
  TestAMigrationStepIsKeptWithItsOperations();
  TestNestedGroupsComposeTheirPathsDepthsAndMembers();
  TestAKeyIsReadFromAndWrittenToItsMemberByKeyId();
  TestAValueThatIsNotAnEnumsNameLeavesTheMemberAsItWas();
  TestAMemberTheSchemaDoesNotBindIsNoKeyAndStaysItsDefault();
  TestAListIsAKeyOfListKindWithItsConstraintsAndDefaultElements();
  TestAListOfEnumsIsWrittenFromTheNamesOfItsElements();
  TestMigrationStepsAreSortedAndEachOperationIsKept();
  TestAVersionOutsideItsRuleIsInvalidAndNamesRule1();
  TestANameThatIsNoKeyNameIsInvalidAndNamesTheKey();
  TestANameUsedTwiceOrAMemberBoundTwiceIsInvalid();
  TestARangeThatIsBackwardsIsInvalidAtItsKey();
  TestAnEnumNameOrValueUsedTwiceIsInvalidAtItsKeyInsideAGroup();
  TestADefaultThatFailsItsConstraintsIsInvalidAtItsKey();
  TestAStepFromAVersionNotBelowTheSchemasIsInvalid();
  TestTheFirstRuleBrokenIsTheOneNamed();
  return check_status();
}
