// Covers: config-service R60
//
// The probe's whole run against fakes: its command line, every line it prints
// and each exit status.
#include "probe/core/commands.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/schema.h"
#include "core/types.h"

// The numbers below are the spec's: waits in milliseconds and statuses.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::Base;
using solibre::config::KeyId;
using solibre::config::KeySpec;
using solibre::config::Kind;
using solibre::config::Value;
using solibre::config::probe::Command;
using solibre::config::probe::kExitNoService;
using solibre::config::probe::kExitOk;
using solibre::config::probe::kExitTimedOut;
using solibre::config::probe::kExitUsage;
using solibre::config::probe::kUsage;
using solibre::config::probe::Output;
using solibre::config::probe::ParseCommand;
using solibre::config::probe::ProbeConfig;
using solibre::config::probe::ProbeOpener;
using solibre::config::probe::RunCommand;
using solibre::config::probe::RunProbe;
using solibre::config::probe::VersionOf;
using solibre::testing::Expect;

using Args = std::vector<std::string_view>;
using Lines = std::vector<std::string>;

KeySpec Key(const std::string &path, Kind kind, Value fallback) {
  KeySpec spec;
  spec.name = path;
  spec.path = path;
  spec.kind = kind;
  spec.default_value = std::move(fallback);
  return spec;
}

// count (an int from 0 to 100), tool (brush or pen), title, tags (a list of
// strings of up to 2) and on.
std::vector<KeySpec> Keys() {
  KeySpec count =
      Key("count", Kind{.base = Base::kInt, .list = false}, Value::Int(1));
  count.constraints.has_range = true;
  count.constraints.int_min = 0;
  count.constraints.int_max = 100;
  KeySpec tool = Key("view/tool", Kind{.base = Base::kEnum, .list = false},
                     Value::String("brush"));
  tool.constraints.enum_names = {"brush", "pen"};
  KeySpec tags =
      Key("tags", Kind{.base = Base::kString, .list = true}, Value::List({}));
  tags.constraints.max_count = 2;
  return {
      count, tool,
      Key("title", Kind{.base = Base::kString, .list = false},
          Value::String("p")),
      tags,
      Key("on", Kind{.base = Base::kBool, .list = false}, Value::Bool(true))};
}

// The fakes' members are what the tests set and read.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
class FakeOutput final : public Output {
 public:
  void Line(const std::string &text) override { lines.push_back(text); }
  Lines lines;
};

// What the commands ask of the config, in order, and what it answers.
class FakeConfig final : public ProbeConfig {
 public:
  std::vector<Value> Current() override {
    calls.emplace_back("current");
    return values;
  }
  std::vector<std::string> Set(
      const std::vector<std::pair<KeyId, Value>> &keys) override {
    calls.emplace_back("set");
    set = keys;
    return rejected;
  }
  bool WaitSynced(double limit_ms) override {
    calls.push_back("synced " + std::to_string(static_cast<int>(limit_ms)));
    const bool answer = synced.empty() ? true : synced.front();
    if (!synced.empty()) {
      synced.erase(synced.begin());
    }
    return answer;
  }
  std::optional<std::vector<std::string>> WaitChange(double limit_ms) override {
    calls.push_back("change " + std::to_string(static_cast<int>(limit_ms)));
    return change;
  }

  std::vector<Value> values = {
      Value::Int(5), Value::String("pen"), Value::String("a b"),
      Value::List({solibre::config::Scalar(std::string("x"))}),
      Value::Bool(false)};
  /// The answers of the next `WaitSynced` calls, true when none are left.
  std::vector<bool> synced;
  std::vector<std::string> rejected;
  std::optional<std::vector<std::string>> change;
  std::vector<std::pair<KeyId, Value>> set;
  Lines calls;
};

class FakeOpener final : public ProbeOpener {
 public:
  std::vector<KeySpec> Keys(int version) override {
    calls.push_back("keys " + std::to_string(version));
    return ::Keys();
  }
  std::unique_ptr<ProbeConfig> Open(int version) override {
    calls.push_back("open " + std::to_string(version));
    if (!opens) {
      return nullptr;
    }
    auto config = std::make_unique<FakeConfig>();
    made = config.get();
    return config;
  }

  bool opens = true;
  FakeConfig *made = nullptr;
  Lines calls;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

std::optional<Command> Parse(const Args &args) {
  return ParseCommand(args, Keys());
}

void ExpectNoCommand(const Args &args) {
  Expect(!Parse(args).has_value(), "no command for " + std::string(args[0]));
}

void TestTheVersionIsOneOrTwo() {
  CHECK(VersionOf(Args{"show", "1"}) == 1);
  CHECK(VersionOf(Args{"show", "2"}) == 2);
  CHECK(!VersionOf(Args{"show", "3"}).has_value());
  CHECK(!VersionOf(Args{"show", "0"}).has_value());
  CHECK(!VersionOf(Args{"show", "12"}).has_value());
  CHECK(!VersionOf(Args{"show", "x"}).has_value());
  CHECK(!VersionOf(Args{"show"}).has_value());
  CHECK(!VersionOf(Args{}).has_value());
}

void TestShowTakesOnlyAVersion() {
  const auto command = Parse(Args{"show", "1"});
  CHECK(command.has_value());
  if (command.has_value()) {
    CHECK(command->kind == Command::Kind::kShow);
  }
  ExpectNoCommand(Args{"show", "1", "extra"});
  ExpectNoCommand(Args{"show", "9"});
}

void TestSetTakesPathsAndValuesAsTheFileWritesThem() {
  const auto command =
      Parse(Args{"set", "2", "count=7", R"(view/tool="pen")", "on=#false",
                 R"(title="x y")", R"(tags="a" "b")"});
  CHECK(command.has_value());
  if (!command.has_value()) {
    return;
  }
  CHECK(command->kind == Command::Kind::kSet);
  CHECK(command->assignments.size() == 5);
  CHECK(command->assignments[0] == std::make_pair(KeyId{0}, Value::Int(7)));
  CHECK(command->assignments[1] ==
        std::make_pair(KeyId{1}, Value::String("pen")));
  CHECK(command->assignments[2] ==
        std::make_pair(KeyId{4}, Value::Bool(false)));
  CHECK(command->assignments[3] ==
        std::make_pair(KeyId{2}, Value::String("x y")));
}

void TestASetValueIsReadWithTheKeysChecks() {
  // A value of the key's type that fails its constraints is the library's to
  // reject, and prints `rejected <path>` (R60), so it parses.
  for (const char *over : {"count=101", "view/tool=\"eraser\"", "count=999",
                           R"(tags="a" "b" "c" "d" "e")"}) {
    CHECK(Parse(Args{"set", "2", over}).has_value());
  }
  ExpectNoCommand(Args{"set", "1", "count=\"seven\""});
  ExpectNoCommand(Args{"set", "1", "on=maybe"});
  ExpectNoCommand(Args{"set", "1", "count="});
}

void TestASetPathMustBeAKeyOfTheVersion() {
  ExpectNoCommand(Args{"set", "1", "nope=1"});
  ExpectNoCommand(Args{"set", "1", "view=1"});
  ExpectNoCommand(Args{"set", "1", "count"});
  ExpectNoCommand(Args{"set", "1"});
  ExpectNoCommand(Args{"set", "1", "count=1", "nope=1"});
}

void TestWatchTakesWholeSeconds() {
  const auto command = Parse(Args{"watch", "1", "10"});
  CHECK(command.has_value());
  if (command.has_value()) {
    CHECK(command->kind == Command::Kind::kWatch);
    CHECK(command->seconds == 10);
  }
  CHECK(Parse(Args{"watch", "1", "0"}).has_value());
  ExpectNoCommand(Args{"watch", "1"});
  ExpectNoCommand(Args{"watch", "1", "-1"});
  ExpectNoCommand(Args{"watch", "1", "1.5"});
  ExpectNoCommand(Args{"watch", "1", ""});
  ExpectNoCommand(Args{"watch", "1", "86401"});
  ExpectNoCommand(Args{"watch", "1", "10", "extra"});
}

void TestOtherWordsAreNoCommand() {
  ExpectNoCommand(Args{"list", "1"});
  ExpectNoCommand(Args{"", "1"});
  CHECK(!ParseCommand(Args{}, Keys()).has_value());
}

// Runs `command` against a fake config, and gives its status and lines.
struct Ran {
  int status = 0;
  Lines lines;
};

Ran Run(const Command &command, FakeConfig &config) {
  FakeOutput output;
  const int status = RunCommand(command, Keys(), config, output);
  return Ran{.status = status, .lines = output.lines};
}

Command Show() { return Command{}; }

void TestShowPrintsAKeyPathAndItsValueAsTheFileWritesItPerKey() {
  FakeConfig config;
  const Ran ran = Run(Show(), config);
  CHECK(ran.status == kExitOk);
  const Lines expected = {"count 5", "view/tool \"pen\"", "title \"a b\"",
                          "tags \"x\"", "on #false"};
  CHECK(ran.lines == expected);
  CHECK((config.calls == Lines{"synced 5000", "current"}));
}

void TestEveryCommandGivesNoServiceWhenTheFirstWaitPasses() {
  for (const Command::Kind kind :
       {Command::Kind::kShow, Command::Kind::kSet, Command::Kind::kWatch}) {
    FakeConfig config;
    config.synced = {false};
    const Ran ran =
        Run(Command{.kind = kind, .assignments = {}, .seconds = 1}, config);
    CHECK(ran.status == kExitNoService);
    CHECK((ran.lines == Lines{"config-probe: no service"}));
    CHECK((config.calls == Lines{"synced 5000"}));
  }
}

void TestSetEditsOnceAndPrintsEachRejectedPath() {
  FakeConfig config;
  config.rejected = {"count", "on"};
  const Command command{.kind = Command::Kind::kSet,
                        .assignments = {{0, Value::Int(7)}},
                        .seconds = 0};
  const Ran ran = Run(command, config);
  CHECK(ran.status == kExitOk);
  CHECK((ran.lines == Lines{"rejected count", "rejected on"}));
  CHECK((config.calls == Lines{"synced 5000", "set", "synced 5000"}));
  CHECK(config.set == command.assignments);
}

void TestSetGivesNoServiceWhenTheSecondWaitPasses() {
  FakeConfig config;
  config.synced = {true, false};
  const Ran ran = Run(Command{.kind = Command::Kind::kSet,
                              .assignments = {{0, Value::Int(7)}},
                              .seconds = 0},
                      config);
  CHECK(ran.status == kExitNoService);
  CHECK((ran.lines == Lines{"config-probe: no service"}));
}

void TestWatchPrintsWatchingThenTheChangesThenTheValues() {
  FakeConfig config;
  config.change = std::vector<std::string>{"count", "title"};
  const Ran ran = Run(
      Command{.kind = Command::Kind::kWatch, .assignments = {}, .seconds = 10},
      config);
  CHECK(ran.status == kExitOk);
  const Lines expected = {"watching",   "changed count",     "changed title",
                          "count 5",    "view/tool \"pen\"", "title \"a b\"",
                          "tags \"x\"", "on #false"};
  CHECK(ran.lines == expected);
  CHECK((config.calls == Lines{"synced 5000", "change 10000", "current"}));
}

void TestWatchThatRunsOutOfTimeExitsWithOne() {
  FakeConfig config;
  const Ran ran = Run(
      Command{.kind = Command::Kind::kWatch, .assignments = {}, .seconds = 3},
      config);
  CHECK(ran.status == kExitTimedOut);
  CHECK((ran.lines == Lines{"watching"}));
  CHECK((config.calls == Lines{"synced 5000", "change 3000"}));
}

Ran Probe(const Args &args, FakeOpener &opener) {
  FakeOutput output;
  const int status = RunProbe(args, opener, output);
  return Ran{.status = status, .lines = output.lines};
}

void TestAUsageErrorPrintsTheUsageLineAndOpensNothing() {
  const std::vector<Args> bad = {
      {},
      {"show"},
      {"show", "3"},
      {"list", "1"},
      {"show", "1", "extra"},
      {"set", "1", "nope=1"},
      {"watch", "1", "soon"},
  };
  for (const Args &args : bad) {
    FakeOpener opener;
    const Ran ran = Probe(args, opener);
    Expect(ran.status == kExitUsage, "status 2");
    Expect(ran.lines == Lines{std::string(kUsage)}, "the usage line");
    Expect(std::ranges::none_of(opener.calls,
                                [](const std::string &call) {
                                  return call.starts_with("open");
                                }),
           "no open");
  }
}

void TestAVersionThatIsNotKnownAsksForNoKeys() {
  FakeOpener opener;
  CHECK(Probe(Args{"show", "3"}, opener).status == kExitUsage);
  CHECK(opener.calls.empty());
}

void TestTheRunTakesTheKeysThenOpensThenRunsTheCommand() {
  FakeOpener opener;
  const Ran ran = Probe(Args{"show", "2"}, opener);
  CHECK(ran.status == kExitOk);
  CHECK((opener.calls == Lines{"keys 2", "open 2"}));
  CHECK(ran.lines.size() == 5);
  CHECK(opener.made != nullptr);
}

void TestAnOpenThatFailsGivesNoService() {
  FakeOpener opener;
  opener.opens = false;
  const Ran ran = Probe(Args{"show", "1"}, opener);
  CHECK(ran.status == kExitNoService);
  CHECK((ran.lines == Lines{"config-probe: no service"}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheVersionIsOneOrTwo();
  TestShowTakesOnlyAVersion();
  TestSetTakesPathsAndValuesAsTheFileWritesThem();
  TestASetValueIsReadWithTheKeysChecks();
  TestASetPathMustBeAKeyOfTheVersion();
  TestWatchTakesWholeSeconds();
  TestOtherWordsAreNoCommand();
  TestShowPrintsAKeyPathAndItsValueAsTheFileWritesItPerKey();
  TestEveryCommandGivesNoServiceWhenTheFirstWaitPasses();
  TestSetEditsOnceAndPrintsEachRejectedPath();
  TestSetGivesNoServiceWhenTheSecondWaitPasses();
  TestWatchPrintsWatchingThenTheChangesThenTheValues();
  TestWatchThatRunsOutOfTimeExitsWithOne();
  TestAUsageErrorPrintsTheUsageLineAndOpensNothing();
  TestAVersionThatIsNotKnownAsksForNoKeys();
  TestTheRunTakesTheKeysThenOpensThenRunsTheCommand();
  TestAnOpenThatFailsGivesNoService();
  return check_status();
}
