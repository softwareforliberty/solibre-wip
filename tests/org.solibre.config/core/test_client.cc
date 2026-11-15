// Covers: config-server R7, R8, R9, R10, R12, R74, R75
//
// The library's session over scripted messages and times: the edits it
// applies, merges and sends, what Synced means, and the pending edits that
// keep another client's change out of Get.
#include "core/client.h"

#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../support/check.h"
#include "core/protocol.h"
#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"

// The numbers below are the spec's: milliseconds, the values limit and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::Base;
using solibre::config::Changed;
using solibre::config::ClientMessage;
using solibre::config::ClientSession;
using solibre::config::Close;
using solibre::config::Hello;
using solibre::config::KeyChange;
using solibre::config::KeyId;
using solibre::config::KeySpec;
using solibre::config::KeyValue;
using solibre::config::Kind;
using solibre::config::Open;
using solibre::config::Opened;
using solibre::config::SchemaTree;
using solibre::config::Scope;
using solibre::config::ServerMessage;
using solibre::config::SessionOptions;
using solibre::config::Value;
using solibre::config::Welcome;
using solibre::config::WireScope;
using solibre::config::Write;
using solibre::config::Written;

constexpr std::uint32_t kHandle = 7;

void Expect(bool holds, const std::string &what) {
  CHECK(holds);
  if (!holds) {
    std::fputs(what.c_str(), stderr);
  }
}

KeySpec Entry(const std::string &path, Kind kind, Value fallback,
              unsigned depth, bool is_group = false) {
  KeySpec spec;
  spec.path = path;
  spec.name = path.substr(
      path.rfind('/') == std::string::npos ? 0 : path.rfind('/') + 1);
  spec.depth = depth;
  spec.is_group = is_group;
  spec.kind = kind;
  spec.default_value = std::move(fallback);
  return spec;
}

// a and b: ints from 0 to 100 (1 and 2); g/c: a bool (false); text: a string
// of up to 4096 bytes ("").
SchemaTree Tree() {
  SchemaTree tree;
  tree.version = 3;
  KeySpec a = Entry("a", Kind{Base::kInt, false}, Value::Int(1), 0);
  a.constraints.has_range = true;
  a.constraints.int_min = 0;
  a.constraints.int_max = 100;
  tree.Add(a);
  KeySpec b = Entry("b", Kind{Base::kInt, false}, Value::Int(2), 0);
  b.constraints = a.constraints;
  tree.Add(b);
  tree.Add(Entry("g", Kind{}, Value::Bool(false), 0, true));
  tree.Add(Entry("g/c", Kind{Base::kBool, false}, Value::Bool(false), 1));
  tree.Add(Entry("text", Kind{Base::kString, false}, Value::String(""), 0));
  return tree;
}

constexpr KeyId kA = 0;
constexpr KeyId kB = 1;
constexpr KeyId kC = 2;

KeyChange Set(KeyId key, Value value) {
  return KeyChange{.key = key, .value = std::move(value)};
}

KeyValue Pair(const std::string &path, Value value) {
  return KeyValue{.path = path, .value = std::move(value)};
}

SessionOptions Options(bool autosave) {
  return SessionOptions{.scope = Scope::kMachine,
                        .app = "org.solibre.x",
                        .name = "settings",
                        .autosave = autosave};
}

using Paths = std::vector<std::string>;

// The session, and the helpers that take it through the exchanges and say
// what it did.
class Rig {
 public:
  explicit Rig(bool autosave = true) : session_(Tree(), Options(autosave)) {}

  ClientSession &Session() { return session_; }

  // Connects, and takes hello, welcome, open and opened, with the values the
  // server holds.
  void Open(double now, std::int64_t a = 1, std::int64_t b = 2) {
    session_.Connected(now);
    Expect(session_.TakeSends().size() == 1, "hello");
    Expect(session_.Received(ServerMessage(Welcome{1}), now), "welcome");
    Expect(session_.TakeSends().size() == 1, "open");
    const std::vector<Value> values = {Value::Int(a), Value::Int(b),
                                       Value::Bool(false), Value::String("")};
    Expect(session_.Received(ServerMessage(Opened{kHandle, values}), now),
           "opened");
  }

  Paths Edit(std::vector<KeyChange> changes, double now) {
    return session_.Edit(changes, now);
  }

  // The server tells of changes made elsewhere.
  void ChangedElsewhere(std::vector<KeyValue> keys, double now) {
    Expect(session_.Received(ServerMessage(Changed{kHandle, std::move(keys)}),
                             now),
           "changed");
  }

  // The server answers the oldest write, rejecting the given keys.
  void Answer(double now, std::vector<KeyValue> rejected = {}) {
    Expect(session_.Received(
               ServerMessage(Written{kHandle, std::move(rejected)}), now),
           "written");
  }

  // The one message sent since last asked is a write of exactly `keys`.
  void ExpectWrite(const std::vector<KeyValue> &keys) {
    const std::vector<ClientMessage> sent = session_.TakeSends();
    const Write *write =
        sent.size() == 1 ? std::get_if<Write>(&sent.front()) : nullptr;
    Expect(write != nullptr && write->handle == kHandle && write->keys == keys,
           "a write of the given keys");
  }

  void ExpectNothingSent() {
    Expect(session_.TakeSends().empty(), "no message");
  }

  void ExpectValue(KeyId key, const Value &value) const {
    Expect(session_.Current()[key] == value, "Get's value");
  }

  void ExpectSynced(bool synced) const {
    Expect(session_.Synced() == synced, synced ? "synced" : "not synced");
  }

  void ExpectDue(std::optional<double> due) const {
    Expect(session_.Due() == due, "when a send is due");
  }

 private:
  ClientSession session_;
};

void TestANewSessionServesTheDefaultsAndSendsNothing() {
  Rig rig;
  CHECK(rig.Session().Current() == solibre::config::Defaults(Tree()));
  rig.ExpectNothingSent();
  rig.ExpectDue(std::nullopt);
  rig.ExpectSynced(false);
}

void TestConnectingSaysHelloThenOpensWithTheSchema() {
  Rig rig;
  rig.Session().Connected(0);
  const Hello hello{.lowest = 1, .highest = 1, .app = "org.solibre.x"};
  CHECK(rig.Session().TakeSends() == std::vector<ClientMessage>{hello});
  CHECK(rig.Session().Received(ServerMessage(Welcome{1}), 0));
  const Open open{
      .scope = WireScope::kMachine, .name = "settings", .schema = Tree()};
  CHECK(rig.Session().TakeSends() == std::vector<ClientMessage>{open});
}

void TestTheOpenedValuesAreGetsAndTheSessionIsSynced() {
  Rig rig;
  rig.Open(0, 5, 6);
  rig.ExpectValue(kA, Value::Int(5));
  rig.ExpectValue(kB, Value::Int(6));
  rig.ExpectSynced(true);
}

void TestAnEditAppliesOverTheCurrentValues() {
  Rig rig;
  rig.Open(0);
  CHECK(rig.Edit({Set(kA, Value::Int(9))}, 100).empty());
  rig.ExpectValue(kA, Value::Int(9));
  rig.ExpectValue(kB, Value::Int(2));
}

void TestAnEditAppliesOnlyTheKeysItNames() {
  Rig rig;
  rig.Open(0, 5, 6);
  CHECK(rig.Edit({Set(kB, Value::Int(60))}, 100).empty());
  rig.ExpectValue(kA, Value::Int(5));
}

void TestAKeyThatFailsItsChecksKeepsItsOldValueAndIsReturned() {
  Rig rig;
  rig.Open(0, 5, 6);
  const Paths kept =
      rig.Edit({Set(kB, Value::Int(101)), Set(kA, Value::Int(9))}, 100);
  CHECK(kept == Paths{"b"});
  rig.ExpectValue(kA, Value::Int(9));
  rig.ExpectValue(kB, Value::Int(6));
}

void TestAValueOfAnotherKindIsKept() {
  Rig rig;
  rig.Open(0, 5, 6);
  CHECK(rig.Edit({Set(kA, Value::String("x"))}, 100) == Paths{"a"});
  rig.ExpectValue(kA, Value::Int(5));
}

void TestKeptPathsComeInSchemaOrderWhateverTheEditsOrder() {
  Rig rig;
  rig.Open(0);
  const Paths kept = rig.Edit({Set(kB, Value::Int(-1)), Set(kA, Value::Int(-1)),
                               Set(kC, Value::Int(3))},
                              100);
  CHECK((kept == Paths{"a", "b", "g/c"}));
}

void TestAKeySetToItsCurrentValueIsNotChangedAndSendsNothing() {
  Rig rig;
  rig.Open(0, 5, 6);
  CHECK(rig.Edit({Set(kA, Value::Int(5))}, 100).empty());
  rig.ExpectNothingSent();
  rig.ExpectDue(std::nullopt);
}

// Nine strings of up to 4096 bytes: seven fit in 32 KiB, an eighth does not.
struct Strings {
  static ClientSession Session() { return {Tree(), Options(true)}; }

  static SchemaTree Tree() {
    SchemaTree tree;
    tree.version = 1;
    for (int i = 0; i < 9; ++i) {
      KeySpec spec = Entry("s" + std::to_string(i), Kind{Base::kString, false},
                           Value::String(""), 0);
      spec.constraints.max_length = i == 0 ? 3 : 4096;
      tree.Add(spec);
    }
    return tree;
  }

  static std::vector<KeyChange> Big(KeyId first, KeyId last) {
    std::vector<KeyChange> changes;
    for (KeyId id = first; id <= last; ++id) {
      changes.push_back(Set(id, Value::String(std::string(4096, 'x'))));
    }
    return changes;
  }
};

void TestAnEditThatWouldPassTheValuesLimitAppliesNoneOfItsKeys() {
  ClientSession session = Strings::Session();
  CHECK(session.Edit(Strings::Big(1, 6), 0).empty());
  // Two more take the values past 32 KiB: neither applies, and both come back.
  CHECK((session.Edit(Strings::Big(7, 8), 0) == Paths{"s7", "s8"}));
  CHECK(session.Current()[7] == Value::String(""));
  CHECK(session.Current()[8] == Value::String(""));
  CHECK(session.Current()[1] == Value::String(std::string(4096, 'x')));
}

void TestTheKeysOfAnEditPastTheLimitIncludeThoseThatFailedTheirChecks() {
  ClientSession session = Strings::Session();
  CHECK(session.Edit(Strings::Big(1, 6), 0).empty());
  std::vector<KeyChange> changes = Strings::Big(7, 8);
  changes.push_back(Set(0, Value::String("too long")));
  const Paths kept = session.Edit(changes, 0);
  CHECK((kept == Paths{"s0", "s7", "s8"}));
}

void TestWithAutosaveAnEditIsSentAtOnceWithTheHandle() {
  Rig rig;
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9)), Set(kC, Value::Bool(true))}, 100);
  rig.ExpectWrite({Pair("a", Value::Int(9)), Pair("g/c", Value::Bool(true))});
}

void TestOneWriteEach50MillisecondsAndTheRestMergedKeepingTheLastValues() {
  Rig rig;
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9))}, 100);
  rig.ExpectWrite({Pair("a", Value::Int(9))});
  rig.Edit({Set(kA, Value::Int(10))}, 110);
  rig.Edit({Set(kB, Value::Int(20)), Set(kA, Value::Int(11))}, 120);
  rig.ExpectNothingSent();
  rig.ExpectDue(150.0);
  rig.Session().Tick(149);
  rig.ExpectNothingSent();
  rig.Session().Tick(150);
  rig.ExpectWrite({Pair("a", Value::Int(11)), Pair("b", Value::Int(20))});
  rig.ExpectDue(std::nullopt);
}

void TestAnEditAfter50MillisecondsIsSentAtOnce() {
  Rig rig;
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9))}, 100);
  rig.ExpectWrite({Pair("a", Value::Int(9))});
  rig.Edit({Set(kB, Value::Int(9))}, 150);
  rig.ExpectWrite({Pair("b", Value::Int(9))});
}

void TestTheSpacingCountsFromTheLastWriteSent() {
  Rig rig;
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9))}, 100);
  rig.ExpectWrite({Pair("a", Value::Int(9))});
  rig.Edit({Set(kB, Value::Int(9))}, 120);
  rig.Session().Tick(150);
  rig.ExpectWrite({Pair("b", Value::Int(9))});
  // The merged write went at 150, so the next waits until 200.
  rig.Edit({Set(kA, Value::Int(10))}, 160);
  rig.ExpectDue(200.0);
}

void TestAnEditBeforeTheOpenRepliesIsSentOnceItDoes() {
  Rig rig;
  rig.Edit({Set(kA, Value::Int(9))}, 0);
  rig.ExpectValue(kA, Value::Int(9));
  rig.ExpectNothingSent();
  rig.Open(10);
  // The edit goes on, over the values the server sent.
  rig.ExpectValue(kA, Value::Int(9));
  rig.ExpectWrite({Pair("a", Value::Int(9))});
}

void TestWithoutAutosaveAnEditChangesGetAndSendsNothing() {
  Rig rig(false);
  rig.Open(0);
  CHECK(rig.Edit({Set(kA, Value::Int(9))}, 100).empty());
  rig.ExpectValue(kA, Value::Int(9));
  rig.ExpectNothingSent();
  rig.ExpectDue(std::nullopt);
}

void TestSaveSendsEveryEditSinceTheLastSaveMerged() {
  Rig rig(false);
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9))}, 100);
  rig.Edit({Set(kB, Value::Int(8)), Set(kA, Value::Int(10))}, 110);
  rig.Session().Save(120);
  rig.ExpectWrite({Pair("a", Value::Int(10)), Pair("b", Value::Int(8))});
  rig.Answer(130);
  rig.Session().Save(140);
  rig.ExpectNothingSent();
}

void TestSaveWithNothingUnsavedSendsNothing() {
  Rig rig(false);
  rig.Open(0);
  rig.Session().Save(100);
  rig.ExpectNothingSent();
}

void TestWithAutosaveSaveSendsTheMergedEditsNow() {
  Rig rig;
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9))}, 100);
  rig.ExpectWrite({Pair("a", Value::Int(9))});
  rig.Edit({Set(kB, Value::Int(9))}, 110);
  rig.ExpectNothingSent();
  rig.Session().Save(111);
  rig.ExpectWrite({Pair("b", Value::Int(9))});
  rig.ExpectDue(std::nullopt);
}

void TestSyncedIsFalseWhileAMergedSendIsDueOrAWriteIsUnanswered() {
  Rig rig;
  rig.Open(0);
  rig.ExpectSynced(true);
  rig.Edit({Set(kA, Value::Int(9))}, 100);
  rig.ExpectSynced(false);
  rig.ExpectWrite({Pair("a", Value::Int(9))});
  rig.ExpectSynced(false);
  rig.Edit({Set(kB, Value::Int(9))}, 110);
  rig.Answer(120);
  // The second edit is still merged, not yet sent.
  rig.ExpectSynced(false);
  rig.Session().Tick(150);
  rig.ExpectWrite({Pair("b", Value::Int(9))});
  rig.ExpectSynced(false);
  rig.Answer(160);
  rig.ExpectSynced(true);
}

void TestUnsavedEditsDoNotMakeSyncedFalse() {
  Rig rig(false);
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9))}, 100);
  rig.ExpectSynced(true);
  rig.Session().Save(110);
  rig.ExpectSynced(false);
}

void TestWritesAreAnsweredInOrder() {
  Rig rig;
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9))}, 100);
  rig.ExpectWrite({Pair("a", Value::Int(9))});
  rig.Edit({Set(kB, Value::Int(9))}, 110);
  rig.Session().Tick(150);
  rig.ExpectWrite({Pair("b", Value::Int(9))});
  rig.Answer(160);
  rig.ExpectSynced(false);
  rig.Answer(170);
  rig.ExpectSynced(true);
}

void TestAChangeFromElsewhereToAKeyWithAnUnsavedOrMergedEditDoesNotChangeGet() {
  for (const bool autosave : {false, true}) {
    Rig rig(autosave);
    rig.Open(0);
    rig.Edit({Set(kA, Value::Int(9))}, 100);
    rig.ChangedElsewhere({Pair("a", Value::Int(50)), Pair("b", Value::Int(51))},
                         110);
    rig.ExpectValue(kA, Value::Int(9));
    rig.ExpectValue(kB, Value::Int(51));
  }
}

void TestASentEditMasksAChangeFromElsewhere() {
  Rig rig;
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9))}, 100);
  rig.ExpectWrite({Pair("a", Value::Int(9))});
  rig.Edit({Set(kA, Value::Int(10))}, 110);
  rig.ChangedElsewhere({Pair("a", Value::Int(50))}, 120);
  rig.ExpectValue(kA, Value::Int(10));
}

void TestOnceTheWriteIsAnsweredTheEditsValueIsTheServers() {
  Rig rig;
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9))}, 100);
  rig.ExpectWrite({Pair("a", Value::Int(9))});
  rig.ChangedElsewhere({Pair("a", Value::Int(50))}, 110);
  rig.Answer(120);
  rig.ExpectValue(kA, Value::Int(9));
  // A change from elsewhere now shows, the edit being answered.
  rig.ChangedElsewhere({Pair("a", Value::Int(60))}, 130);
  rig.ExpectValue(kA, Value::Int(60));
}

void TestARejectedKeyTakesTheValueTheServerHolds() {
  Rig rig;
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9)), Set(kB, Value::Int(8))}, 100);
  rig.ExpectWrite({Pair("a", Value::Int(9)), Pair("b", Value::Int(8))});
  rig.Answer(110, {Pair("a", Value::Int(4))});
  rig.ExpectValue(kA, Value::Int(4));
  rig.ExpectValue(kB, Value::Int(8));
  rig.ExpectSynced(true);
}

void TestANewerEditSurvivesTheAnswerToAnOlderWriteOfTheSameKey() {
  Rig rig;
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9))}, 100);
  rig.ExpectWrite({Pair("a", Value::Int(9))});
  rig.Edit({Set(kA, Value::Int(10))}, 110);
  rig.Answer(120);
  rig.ExpectValue(kA, Value::Int(10));
  rig.ExpectSynced(false);
  rig.Session().Tick(150);
  rig.ExpectWrite({Pair("a", Value::Int(10))});
  rig.Answer(160);
  rig.ExpectValue(kA, Value::Int(10));
  rig.ExpectSynced(true);
}

void TestARejectionOfAnOlderWriteDoesNotUndoANewerEdit() {
  Rig rig;
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9))}, 100);
  rig.ExpectWrite({Pair("a", Value::Int(9))});
  rig.Edit({Set(kA, Value::Int(10))}, 110);
  rig.Answer(120, {Pair("a", Value::Int(4))});
  rig.ExpectValue(kA, Value::Int(10));
}

void TestSaveOverwritesAChangeMadeElsewhereToAnUnsavedKey() {
  Rig rig(false);
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9))}, 100);
  rig.ChangedElsewhere({Pair("a", Value::Int(50))}, 110);
  rig.ExpectValue(kA, Value::Int(9));
  rig.Session().Save(120);
  rig.ExpectWrite({Pair("a", Value::Int(9))});
}

void TestClosingSendsTheMergedEditsWithoutWaitingAndThenCloses() {
  Rig rig;
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9))}, 100);
  rig.ExpectWrite({Pair("a", Value::Int(9))});
  rig.Edit({Set(kB, Value::Int(8))}, 110);
  rig.Session().Closing(120);
  const std::vector<ClientMessage> sends = rig.Session().TakeSends();
  CHECK(sends.size() == 2);
  CHECK(std::holds_alternative<Write>(sends.front()));
  CHECK(std::get<Close>(sends.back()) == Close{kHandle});
}

void TestClosingDiscardsUnsavedEditsAndSendsOnlyTheClose() {
  Rig rig(false);
  rig.Open(0);
  rig.Edit({Set(kA, Value::Int(9))}, 100);
  rig.Session().Closing(120);
  const std::vector<ClientMessage> sends = rig.Session().TakeSends();
  CHECK(sends.size() == 1);
  CHECK(std::get<Close>(sends.front()) == Close{kHandle});
}

void TestClosingAnUnconnectedSessionSendsNothing() {
  Rig rig;
  rig.Edit({Set(kA, Value::Int(9))}, 0);
  rig.Session().Closing(120);
  rig.ExpectNothingSent();
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestANewSessionServesTheDefaultsAndSendsNothing();
  TestConnectingSaysHelloThenOpensWithTheSchema();
  TestTheOpenedValuesAreGetsAndTheSessionIsSynced();
  TestAnEditAppliesOverTheCurrentValues();
  TestAnEditAppliesOnlyTheKeysItNames();
  TestAKeyThatFailsItsChecksKeepsItsOldValueAndIsReturned();
  TestAValueOfAnotherKindIsKept();
  TestKeptPathsComeInSchemaOrderWhateverTheEditsOrder();
  TestAKeySetToItsCurrentValueIsNotChangedAndSendsNothing();
  TestAnEditThatWouldPassTheValuesLimitAppliesNoneOfItsKeys();
  TestTheKeysOfAnEditPastTheLimitIncludeThoseThatFailedTheirChecks();
  TestWithAutosaveAnEditIsSentAtOnceWithTheHandle();
  TestOneWriteEach50MillisecondsAndTheRestMergedKeepingTheLastValues();
  TestAnEditAfter50MillisecondsIsSentAtOnce();
  TestTheSpacingCountsFromTheLastWriteSent();
  TestAnEditBeforeTheOpenRepliesIsSentOnceItDoes();
  TestWithoutAutosaveAnEditChangesGetAndSendsNothing();
  TestSaveSendsEveryEditSinceTheLastSaveMerged();
  TestSaveWithNothingUnsavedSendsNothing();
  TestWithAutosaveSaveSendsTheMergedEditsNow();
  TestSyncedIsFalseWhileAMergedSendIsDueOrAWriteIsUnanswered();
  TestUnsavedEditsDoNotMakeSyncedFalse();
  TestWritesAreAnsweredInOrder();
  TestAChangeFromElsewhereToAKeyWithAnUnsavedOrMergedEditDoesNotChangeGet();
  TestASentEditMasksAChangeFromElsewhere();
  TestOnceTheWriteIsAnsweredTheEditsValueIsTheServers();
  TestARejectedKeyTakesTheValueTheServerHolds();
  TestANewerEditSurvivesTheAnswerToAnOlderWriteOfTheSameKey();
  TestARejectionOfAnOlderWriteDoesNotUndoANewerEdit();
  TestSaveOverwritesAChangeMadeElsewhereToAnUnsavedKey();
  TestClosingSendsTheMergedEditsWithoutWaitingAndThenCloses();
  TestClosingDiscardsUnsavedEditsAndSendsOnlyTheClose();
  TestClosingAnUnconnectedSessionSendsNothing();
  return check_status();
}
