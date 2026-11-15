// Covers: config-server R33, R34, R35, R36
//
// Migration over a stored document: each operation and conversion of the
// spec's tables, the chain of steps, and what is kept.
#include "file/migrate.h"

#include <kdl.h>

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "../../support/check.h"
#include "core/schema.h"
#include "core/types.h"

namespace {

using solibre::config::Conversion;
using solibre::config::ConvertOp;
using solibre::config::DropOp;
using solibre::config::MapEnumOp;
using solibre::config::Migrate;
using solibre::config::MigrateResult;
using solibre::config::MigrationOp;
using solibre::config::MigrationStep;
using solibre::config::MoveOp;
using solibre::config::SchemaTree;
using solibre::kdl::Document;
using solibre::kdl::Parse;
using solibre::kdl::Write;

Document DocumentOf(const std::string &text) {
  auto parsed = Parse(text);
  CHECK(parsed.has_value());
  return parsed.has_value() ? std::move(*parsed) : Document{};
}

// The text a document writes as: two documents are the same when this is.
std::string TextOf(const Document &document) {
  const auto written = Write(document);
  CHECK(written.has_value());
  return written.value_or("");
}

SchemaTree TreeOf(int version, std::vector<MigrationStep> steps) {
  SchemaTree tree;
  tree.version = version;
  tree.steps = std::move(steps);
  return tree;
}

// A schema of version 2 with one step from version 1.
SchemaTree OneStep(std::vector<MigrationOp> ops) {
  return TreeOf(2, {MigrationStep{.from = 1, .ops = std::move(ops)}});
}

// Migrates `before` from version 1 under `ops`, and whether it is `after`.
bool MigratesTo(const std::string &before, std::vector<MigrationOp> ops,
                const std::string &after) {
  const MigrateResult result =
      Migrate(DocumentOf(before), OneStep(std::move(ops)), 1);
  return !result.no_step && result.failures.empty() &&
         TextOf(result.document) == TextOf(DocumentOf(after));
}

void Expect(bool holds, const std::string &what) {
  CHECK(holds);
  if (!holds) {
    std::fputs(what.c_str(), stderr);
  }
}

void ExpectMigrates(const std::string &before, std::vector<MigrationOp> ops,
                    const std::string &after) {
  Expect(MigratesTo(before, std::move(ops), after), before);
}

// The failures' text: `<operation> at <path>`, each on a line.
std::string FailuresOf(const MigrateResult &result) {
  std::string text;
  for (const auto &failure : result.failures) {
    text += failure.operation + " at " + failure.path + "\n";
  }
  return text;
}

MoveOp Rename(std::string from, std::string to) {
  return MoveOp{.from = std::move(from), .to = std::move(to)};
}

ConvertOp Convert(std::string path, Conversion conversion) {
  return ConvertOp{.path = std::move(path), .conversion = conversion};
}

void TestRenameMovesAKey() {
  ExpectMigrates(R"(config schema=1 { tool "pen"; other 1 })",
                 {Rename("tool", "kind")},
                 R"(config schema=2 { other 1; kind "pen" })");
}

void TestRenameIntoAGroupMakesTheGroupsAlongTheWay() {
  ExpectMigrates(
      R"(config schema=1 { tool "pen" })",
      {Rename("tool", "initial-states/initial-tool")},
      R"(config schema=2 { initial-states { initial-tool "pen" } })");
  ExpectMigrates(R"(config schema=1 { tool "pen" })", {Rename("tool", "a/b/c")},
                 R"(config schema=2 { a { b { c "pen" } } })");
}

void TestRenameIntoAnExistingGroupAddsAfterItsKeys() {
  ExpectMigrates(R"(config schema=1 { g { x 1 }; tool "pen" })",
                 {Rename("tool", "g/y")},
                 R"(config schema=2 { g { x 1; y "pen" } })");
}

void TestRenameMovesAWholeGroupWithItsUnknownNodes() {
  ExpectMigrates(
      R"(config schema=1 { old { a 1; mystery "x"; deep { b 2 } } })",
      {Rename("old", "new")},
      R"(config schema=2 { new { a 1; mystery "x"; deep { b 2 } } })");
  ExpectMigrates("config schema=1 { old { a 1 } }", {Rename("old", "p/new")},
                 "config schema=2 { p { new { a 1 } } }");
}

void TestRenameReplacesWhatIsAtTheDestination() {
  ExpectMigrates(R"(config schema=1 { tool "pen"; kind "brush" })",
                 {Rename("tool", "kind")}, R"(config schema=2 { kind "pen" })");
  ExpectMigrates(R"(config schema=1 { tool "pen"; kind { a 1 } })",
                 {Rename("tool", "kind")}, R"(config schema=2 { kind "pen" })");
}

void TestRenameOfNothingDoesNothing() {
  ExpectMigrates("config schema=1 { other 1 }", {Rename("tool", "kind")},
                 "config schema=2 { other 1 }");
  ExpectMigrates("config schema=1 { other 1 }", {Rename("g/tool", "kind")},
                 "config schema=2 { other 1 }");
  ExpectMigrates("config schema=1 { g 1 }", {Rename("g/tool", "kind")},
                 "config schema=2 { g 1 }");
}

void TestRenameFailsWhenANodeAlongTheDestinationIsNotAGroup() {
  const MigrateResult result =
      Migrate(DocumentOf(R"(config schema=1 { tool "pen"; g 5 })"),
              OneStep({Rename("tool", "g/kind")}), 1);
  CHECK(FailuresOf(result) == "Rename at g/kind\n");
  CHECK(TextOf(result.document) ==
        TextOf(DocumentOf(R"(config schema=2 { tool "pen"; g 5 })")));
}

void TestRenameWorksOnTheLastNodeOfANameOnly() {
  ExpectMigrates(R"(config schema=1 { tool "first"; tool "last" })",
                 {Rename("tool", "kind")},
                 R"(config schema=2 { tool "first"; kind "last" })");
  ExpectMigrates("config schema=1 { g { a 1 }; g { b 2 } }",
                 {Rename("g/b", "g/c")},
                 "config schema=2 { g { a 1 }; g { c 2 } }");
}

void TestRenameReplacesTheLastNodeOfTheDestinationsNameOnly() {
  ExpectMigrates(R"(config schema=1 { tool "pen"; kind 1; kind 2 })",
                 {Rename("tool", "kind")},
                 R"(config schema=2 { kind 1; kind "pen" })");
}

void TestDropRemovesTheNodeAtAPath() {
  ExpectMigrates("config schema=1 { a 1; b 2 }", {DropOp{"a"}},
                 "config schema=2 { b 2 }");
  ExpectMigrates("config schema=1 { g { a 1; b 2 } }", {DropOp{"g/a"}},
                 "config schema=2 { g { b 2 } }");
  ExpectMigrates("config schema=1 { g { a 1 } }", {DropOp{"g"}},
                 "config schema=2 { }");
}

void TestDropOfNothingDoesNothing() {
  ExpectMigrates("config schema=1 { a 1 }", {DropOp{"b"}},
                 "config schema=2 { a 1 }");
  ExpectMigrates("config schema=1 { a 1 }", {DropOp{"g/b"}},
                 "config schema=2 { a 1 }");
  ExpectMigrates("config schema=1 { g 1 }", {DropOp{"g/b"}},
                 "config schema=2 { g 1 }");
}

void TestDropWorksOnTheLastNodeOfANameOnly() {
  ExpectMigrates("config schema=1 { a 1; a 2 }", {DropOp{"a"}},
                 "config schema=2 { a 1 }");
}

MapEnumOp Map(std::string path,
              std::vector<std::pair<std::string, std::string>> map) {
  return MapEnumOp{.path = std::move(path), .map = std::move(map)};
}

void TestMapEnumReplacesAMatchingString() {
  ExpectMigrates(R"(config schema=1 { tool "old" })",
                 {Map("tool", {{"old", "new"}, {"x", "y"}})},
                 R"(config schema=2 { tool "new" })");
  ExpectMigrates(R"(config schema=1 { tool "other" })",
                 {Map("tool", {{"old", "new"}})},
                 R"(config schema=2 { tool "other" })");
}

void TestMapEnumReplacesEachElementOfAListOfStrings() {
  ExpectMigrates(R"(config schema=1 { tools "old" "keep" "old" })",
                 {Map("tools", {{"old", "new"}})},
                 R"(config schema=2 { tools "new" "keep" "new" })");
  ExpectMigrates("config schema=1 { tools }", {Map("tools", {{"old", "new"}})},
                 "config schema=2 { tools }");
}

void TestMapEnumDoesNotChainOneMappingIntoAnother() {
  ExpectMigrates(R"(config schema=1 { tool "a" })",
                 {Map("tool", {{"a", "b"}, {"b", "c"}})},
                 R"(config schema=2 { tool "b" })");
}

void TestMapEnumOfNothingDoesNothing() {
  ExpectMigrates("config schema=1 { other 1 }", {Map("tool", {{"old", "new"}})},
                 "config schema=2 { other 1 }");
}

void TestMapEnumFailsOnAValueThatIsNotStrings() {
  const MigrateResult result =
      Migrate(DocumentOf("config schema=1 { tool 5; keep 1 }"),
              OneStep({Map("tool", {{"old", "new"}})}), 1);
  CHECK(FailuresOf(result) == "MapEnum at tool\n");
  // The key takes its default: its node is gone.
  CHECK(TextOf(result.document) ==
        TextOf(DocumentOf("config schema=2 { keep 1 }")));
  const MigrateResult mixed =
      Migrate(DocumentOf(R"(config schema=1 { tools "old" 5 })"),
              OneStep({Map("tools", {{"old", "new"}})}), 1);
  CHECK(FailuresOf(mixed) == "MapEnum at tools\n");
}

void ExpectConverts(const std::string &from, Conversion conversion,
                    const std::string &to) {
  ExpectMigrates("config schema=1 { k " + from + " }",
                 {Convert("k", conversion)},
                 "config schema=2 { k " + to + " }");
}

bool ConvertFails(const std::string &from, Conversion conversion) {
  const MigrateResult result =
      Migrate(DocumentOf("config schema=1 { k " + from + "; keep 1 }"),
              OneStep({Convert("k", conversion)}), 1);
  return result.failures.size() == 1 && result.failures[0].path == "k" &&
         result.failures[0].operation == "Convert" &&
         TextOf(result.document) ==
             TextOf(DocumentOf("config schema=2 { keep 1 }"));
}

void ExpectConvertFails(const std::string &from, Conversion conversion) {
  Expect(ConvertFails(from, conversion), from);
}

void TestIntToDoubleMakesTheSameValueADouble() {
  ExpectConverts("3", Conversion::kIntToDouble, "3.0");
  ExpectConverts("-7", Conversion::kIntToDouble, "-7.0");
  ExpectConverts("9007199254740993", Conversion::kIntToDouble,
                 "9007199254740992.0");
  ExpectConvertFails("3.5", Conversion::kIntToDouble);
  ExpectConvertFails(R"("3")", Conversion::kIntToDouble);
  ExpectConvertFails("#true", Conversion::kIntToDouble);
}

void TestDoubleToIntRoundsHalfAwayFromZero() {
  ExpectConverts("2.5", Conversion::kDoubleToInt, "3");
  ExpectConverts("-2.5", Conversion::kDoubleToInt, "-3");
  ExpectConverts("2.4", Conversion::kDoubleToInt, "2");
  ExpectConverts("-2.4", Conversion::kDoubleToInt, "-2");
  ExpectConverts("7", Conversion::kDoubleToInt, "7");
  ExpectConverts("-9223372036854775808.0", Conversion::kDoubleToInt,
                 "-9223372036854775808");
  // An integer of the file is already one, whatever a double could hold.
  ExpectConverts("9223372036854775807", Conversion::kDoubleToInt,
                 "9223372036854775807");
}

void TestDoubleToIntFailsOutsideInt64OrOnOtherTypes() {
  ExpectConvertFails("9223372036854775808.0", Conversion::kDoubleToInt);
  ExpectConvertFails("1e30", Conversion::kDoubleToInt);
  ExpectConvertFails("-1e30", Conversion::kDoubleToInt);
  ExpectConvertFails("#inf", Conversion::kDoubleToInt);
  ExpectConvertFails("#nan", Conversion::kDoubleToInt);
  ExpectConvertFails(R"("2")", Conversion::kDoubleToInt);
}

void TestToStringWritesABoolAnIntegerOrADoubleAsTheFileDoes() {
  ExpectConverts("#true", Conversion::kToString, R"("#true")");
  ExpectConverts("#false", Conversion::kToString, R"("#false")");
  ExpectConverts("42", Conversion::kToString, R"("42")");
  ExpectConverts("0x10", Conversion::kToString, R"("16")");
  ExpectConverts("2.5", Conversion::kToString, R"("2.5")");
  ExpectConverts("3.0", Conversion::kToString, R"("3.0")");
  ExpectConverts("9007199254740993", Conversion::kToString,
                 R"("9007199254740993")");
  ExpectConvertFails(R"("text")", Conversion::kToString);
  ExpectConvertFails("#null", Conversion::kToString);
  ExpectConvertFails("99999999999999999999", Conversion::kToString);
}

void TestStringToIntTakesADecimalStringWithinInt64() {
  ExpectConverts(R"("42")", Conversion::kStringToInt, "42");
  ExpectConverts(R"("-42")", Conversion::kStringToInt, "-42");
  ExpectConverts(R"("+42")", Conversion::kStringToInt, "42");
  ExpectConverts(R"("9223372036854775807")", Conversion::kStringToInt,
                 "9223372036854775807");
  ExpectConvertFails(R"("9223372036854775808")", Conversion::kStringToInt);
  ExpectConvertFails(R"("4.2")", Conversion::kStringToInt);
  ExpectConvertFails(R"("x")", Conversion::kStringToInt);
  ExpectConvertFails(R"("")", Conversion::kStringToInt);
  ExpectConvertFails(R"(" 4")", Conversion::kStringToInt);
  ExpectConvertFails(R"("4 ")", Conversion::kStringToInt);
  ExpectConvertFails(R"("0x10")", Conversion::kStringToInt);
  ExpectConvertFails("42", Conversion::kStringToInt);
}

void TestStringToDoubleTakesAFiniteNumber() {
  ExpectConverts(R"("2.5")", Conversion::kStringToDouble, "2.5");
  ExpectConverts(R"("-1e3")", Conversion::kStringToDouble, "-1000.0");
  ExpectConverts(R"("7")", Conversion::kStringToDouble, "7.0");
  ExpectConvertFails(R"("abc")", Conversion::kStringToDouble);
  ExpectConvertFails(R"("")", Conversion::kStringToDouble);
  ExpectConvertFails(R"("inf")", Conversion::kStringToDouble);
  ExpectConvertFails(R"("nan")", Conversion::kStringToDouble);
  ExpectConvertFails(R"("1e999")", Conversion::kStringToDouble);
  ExpectConvertFails(R"(" 1.5")", Conversion::kStringToDouble);
  ExpectConvertFails(R"("1.5x")", Conversion::kStringToDouble);
  ExpectConvertFails("2.5", Conversion::kStringToDouble);
}

void TestToListKeepsAScalarAsTheOneElementOfAList() {
  ExpectConverts("5", Conversion::kToList, "5");
  ExpectConverts(R"("a")", Conversion::kToList, R"("a")");
  ExpectConvertFails("1 2", Conversion::kToList);
  ExpectConvertFails("", Conversion::kToList);
}

void TestAConversionOfAGroupOrANodeWithPropertiesFails() {
  const MigrateResult group =
      Migrate(DocumentOf("config schema=1 { k { a 1 } }"),
              OneStep({Convert("k", Conversion::kToString)}), 1);
  CHECK(FailuresOf(group) == "Convert at k\n");
  const MigrateResult property =
      Migrate(DocumentOf("config schema=1 { k 1 x=2 }"),
              OneStep({Convert("k", Conversion::kToString)}), 1);
  CHECK(FailuresOf(property) == "Convert at k\n");
}

void TestAConversionOfNothingDoesNothing() {
  ExpectMigrates("config schema=1 { a 1 }",
                 {Convert("b", Conversion::kToString)},
                 "config schema=2 { a 1 }");
  ExpectMigrates("config schema=1 { a 1 }",
                 {Convert("g/b", Conversion::kToString)},
                 "config schema=2 { a 1 }");
}

void TestAConversionWorksOnTheLastNodeOfANameOnly() {
  ExpectMigrates("config schema=1 { k 1; k 2 }",
                 {Convert("k", Conversion::kIntToDouble)},
                 "config schema=2 { k 1; k 2.0 }");
}

void TestAConversionReachesAKeyInAGroup() {
  ExpectMigrates("config schema=1 { g { k 1 } }",
                 {Convert("g/k", Conversion::kIntToDouble)},
                 "config schema=2 { g { k 1.0 } }");
}

void TestOperationsRunInOrder() {
  ExpectMigrates("config schema=1 { a 1 }",
                 {Rename("a", "b"), Convert("b", Conversion::kToString),
                  Rename("b", "g/c")},
                 R"(config schema=2 { g { c "1" } })");
}

void TestAFailedOperationLeavesTheOthersToRun() {
  const MigrateResult result =
      Migrate(DocumentOf("config schema=1 { a 5; b 6; c 7 }"),
              OneStep({DropOp{"a"}, Convert("b", Conversion::kStringToInt),
                       Rename("c", "d")}),
              1);
  CHECK(FailuresOf(result) == "Convert at b\n");
  CHECK(TextOf(result.document) ==
        TextOf(DocumentOf("config schema=2 { d 7 }")));
}

void TestEachFailureIsListedInOrder() {
  const MigrateResult result =
      Migrate(DocumentOf(R"(config schema=1 { a "x"; b "y" })"),
              OneStep({Convert("a", Conversion::kStringToInt),
                       Convert("b", Conversion::kStringToDouble)}),
              1);
  CHECK(FailuresOf(result) == "Convert at a\nConvert at b\n");
}

void TestTheChainRunsEveryStepFromTheStoredVersionUp() {
  const SchemaTree tree =
      TreeOf(4, {MigrationStep{.from = 1, .ops = {Rename("a", "b")}},
                 MigrationStep{.from = 2, .ops = {Rename("b", "c")}},
                 MigrationStep{.from = 3, .ops = {Rename("c", "d")}}});
  const std::string original = "config schema=1 { a 1; z 0 }";
  const MigrateResult from_one = Migrate(DocumentOf(original), tree, 1);
  CHECK(!from_one.no_step);
  CHECK(TextOf(from_one.document) ==
        TextOf(DocumentOf("config schema=4 { z 0; d 1 }")));
  const MigrateResult from_two =
      Migrate(DocumentOf("config schema=2 { b 1 }"), tree, 2);
  CHECK(TextOf(from_two.document) ==
        TextOf(DocumentOf("config schema=4 { d 1 }")));
  const MigrateResult from_three =
      Migrate(DocumentOf("config schema=3 { c 1 }"), tree, 3);
  CHECK(TextOf(from_three.document) ==
        TextOf(DocumentOf("config schema=4 { d 1 }")));
}

void TestTheChainTakesStepsInOrderOfVersionWhateverTheOrderGiven() {
  const SchemaTree tree =
      TreeOf(3, {MigrationStep{.from = 2, .ops = {Rename("b", "c")}},
                 MigrationStep{.from = 1, .ops = {Rename("a", "b")}}});
  const MigrateResult result =
      Migrate(DocumentOf("config schema=1 { a 1 }"), tree, 1);
  CHECK(TextOf(result.document) ==
        TextOf(DocumentOf("config schema=3 { c 1 }")));
}

void TestAStepForAnotherVersionThanTheStoredOneIsNotTheStart() {
  // Versions 1 and 3 stored and 2 asked for: the server picks 1, and the
  // step for 1 is the only one run.
  const SchemaTree tree =
      TreeOf(2, {MigrationStep{.from = 1, .ops = {Rename("a", "b")}}});
  const MigrateResult result =
      Migrate(DocumentOf("config schema=1 { a 1 }"), tree, 1);
  CHECK(!result.no_step);
  CHECK(TextOf(result.document) ==
        TextOf(DocumentOf("config schema=2 { b 1 }")));
}

void TestNoStepForTheStoredVersionLeavesTheDocumentAndSaysSo() {
  const SchemaTree tree =
      TreeOf(3, {MigrationStep{.from = 2, .ops = {Rename("a", "b")}}});
  const std::string text = "config schema=1 { a 1 }";
  const MigrateResult result = Migrate(DocumentOf(text), tree, 1);
  CHECK(result.no_step);
  CHECK(result.failures.empty());
  CHECK(TextOf(result.document) == TextOf(DocumentOf(text)));
  CHECK(Migrate(DocumentOf(text), TreeOf(3, {}), 1).no_step);
}

void TestAnEmptyStepIsAStepThatOnlySetsTheVersion() {
  const SchemaTree tree = TreeOf(2, {MigrationStep{.from = 1, .ops = {}}});
  const MigrateResult result =
      Migrate(DocumentOf("config schema=1 { a 1 }"), tree, 1);
  CHECK(!result.no_step);
  CHECK(TextOf(result.document) ==
        TextOf(DocumentOf("config schema=2 { a 1 }")));
}

void TestNodesNoOperationTouchesStayAsTheyWere() {
  ExpectMigrates(
      R"(config schema=1 { keep 1; g { x "y"; unknown 2 }; mystery { z 3 } })",
      {Rename("tool", "kind")},
      R"(config schema=2 { keep 1; g { x "y"; unknown 2 }; mystery { z 3 } })");
}

void TestOtherTopLevelNodesAndConfigPropertiesAreKept() {
  ExpectMigrates(
      "first 1\nconfig schema=1 owner=\"me\" { tool \"pen\" }\nlast \"z\" { c "
      "}",
      {Rename("tool", "kind")},
      "first 1\nconfig schema=2 owner=\"me\" { kind \"pen\" }\nlast \"z\" { c "
      "}");
}

void TestOnlyTheLastConfigNodeIsMigrated() {
  ExpectMigrates(
      "config schema=1 { tool \"first\" }\nconfig schema=1 { tool \"last\" }",
      {Rename("tool", "kind")},
      "config schema=1 { tool \"first\" }\nconfig schema=2 { kind \"last\" }");
}

void TestTheSchemaPropertyIsTheNewVersionAndKeepsItsPlace() {
  const MigrateResult result =
      Migrate(DocumentOf("config a=1 schema=1 b=2 { }"), OneStep({}), 1);
  CHECK(TextOf(result.document) ==
        TextOf(DocumentOf("config a=1 schema=2 b=2 { }")));
}

void TestAConfigNodeWithoutASchemaGetsOne() {
  const MigrateResult result =
      Migrate(DocumentOf("config { a 1 }"), OneStep({}), 1);
  CHECK(TextOf(result.document) ==
        TextOf(DocumentOf("config schema=2 { a 1 }")));
}

void TestADocumentWithoutAConfigNodeIsLeftAsItWas() {
  const std::string text = "other 1";
  const MigrateResult result = Migrate(DocumentOf(text), OneStep({}), 1);
  CHECK(result.no_step);
  CHECK(TextOf(result.document) == TextOf(DocumentOf(text)));
}

}  // namespace

int main() {
  TestRenameMovesAKey();
  TestRenameIntoAGroupMakesTheGroupsAlongTheWay();
  TestRenameIntoAnExistingGroupAddsAfterItsKeys();
  TestRenameMovesAWholeGroupWithItsUnknownNodes();
  TestRenameReplacesWhatIsAtTheDestination();
  TestRenameOfNothingDoesNothing();
  TestRenameFailsWhenANodeAlongTheDestinationIsNotAGroup();
  TestRenameWorksOnTheLastNodeOfANameOnly();
  TestRenameReplacesTheLastNodeOfTheDestinationsNameOnly();
  TestDropRemovesTheNodeAtAPath();
  TestDropOfNothingDoesNothing();
  TestDropWorksOnTheLastNodeOfANameOnly();
  TestMapEnumReplacesAMatchingString();
  TestMapEnumReplacesEachElementOfAListOfStrings();
  TestMapEnumDoesNotChainOneMappingIntoAnother();
  TestMapEnumOfNothingDoesNothing();
  TestMapEnumFailsOnAValueThatIsNotStrings();
  TestIntToDoubleMakesTheSameValueADouble();
  TestDoubleToIntRoundsHalfAwayFromZero();
  TestDoubleToIntFailsOutsideInt64OrOnOtherTypes();
  TestToStringWritesABoolAnIntegerOrADoubleAsTheFileDoes();
  TestStringToIntTakesADecimalStringWithinInt64();
  TestStringToDoubleTakesAFiniteNumber();
  TestToListKeepsAScalarAsTheOneElementOfAList();
  TestAConversionOfAGroupOrANodeWithPropertiesFails();
  TestAConversionOfNothingDoesNothing();
  TestAConversionWorksOnTheLastNodeOfANameOnly();
  TestAConversionReachesAKeyInAGroup();
  TestOperationsRunInOrder();
  TestAFailedOperationLeavesTheOthersToRun();
  TestEachFailureIsListedInOrder();
  TestTheChainRunsEveryStepFromTheStoredVersionUp();
  TestTheChainTakesStepsInOrderOfVersionWhateverTheOrderGiven();
  TestAStepForAnotherVersionThanTheStoredOneIsNotTheStart();
  TestNoStepForTheStoredVersionLeavesTheDocumentAndSaysSo();
  TestAnEmptyStepIsAStepThatOnlySetsTheVersion();
  TestNodesNoOperationTouchesStayAsTheyWere();
  TestOtherTopLevelNodesAndConfigPropertiesAreKept();
  TestOnlyTheLastConfigNodeIsMigrated();
  TestTheSchemaPropertyIsTheNewVersionAndKeepsItsPlace();
  TestAConfigNodeWithoutASchemaGetsOne();
  TestADocumentWithoutAConfigNodeIsLeftAsItWas();
  return check_status();
}
