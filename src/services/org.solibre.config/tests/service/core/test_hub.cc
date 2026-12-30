// Covers: config-service R37, R39, R42, R44, R45, R46, R47, R48, R76
//
// The hub's connections against fake files, watches and log: access and the
// connection limits, the hello rules, each way a connection ends, what each
// request is answered with, the write rate and the notices other connections
// get.
#include "service/core/hub.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../spec_builders.h"
#include "core/protocol.h"
#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"
#include "fakes.h"
#include "service/core/access.h"
#include "service/core/configs.h"
#include "service/core/ports.h"

// The uids, limits and times are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::AccessPolicy;
using solibre::config::Changed;
using solibre::config::Close;
using solibre::config::ConnId;
using solibre::config::Encode;
using solibre::config::Hello;
using solibre::config::Hub;
using solibre::config::KeyValue;
using solibre::config::Open;
using solibre::config::Opened;
using solibre::config::Packet;
using solibre::config::Refused;
using solibre::config::SchemaTree;
using solibre::config::ServiceMessage;
using solibre::config::Value;
using solibre::config::WireRefusal;
using solibre::config::WireScope;
using solibre::config::Write;
using solibre::config::Written;
using solibre::config::testing::SettingsTree;

constexpr std::uint32_t kRoot = 0;
constexpr std::uint32_t kDisplay = 100;
constexpr std::uint32_t kApp = 102;
constexpr std::uint32_t kOther = 4242;
const char *const kDisplayApp = "org.solibre.display";

AccessPolicy Policy() {
  return AccessPolicy{.app_uid = kApp,
                      .systems = {{.uid = kDisplay, .bundle = kDisplayApp}},
                      .reserved = {kDisplayApp, "org.solibre.accounts"}};
}

KeyValue Pair(const std::string &path, Value value) {
  return KeyValue{.path = path, .value = std::move(value)};
}

// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Rig : solibre::config::testing::ConfigsRig {
  Hub hub{configs, Policy(), log};
  double now = 0;

  bool Connect(ConnId conn, std::uint32_t uid) {
    return hub.Accepted(conn, uid, now);
  }

  void Send(ConnId conn, const solibre::config::ClientMessage &message) {
    hub.Received(conn, Packet{.bytes = Encode(message)}, now);
  }

  // Everything held for the connection, decoded, taken off its outbox.
  std::vector<ServiceMessage> Drain(ConnId conn) {
    std::vector<ServiceMessage> messages;
    while (const auto front = hub.Front(conn)) {
      auto decoded = solibre::config::DecodeService(*front);
      CHECK(decoded.has_value());
      if (decoded.has_value()) {
        messages.push_back(std::move(*decoded));
      }
      hub.Pop(conn);
    }
    return messages;
  }

  bool SayHello(ConnId conn, const std::string &app = "org.example") {
    Send(conn, solibre::config::Hello{.lowest = 1, .highest = 1, .app = app});
    const auto replies = Drain(conn);
    return replies.size() == 1 &&
           std::holds_alternative<solibre::config::Welcome>(replies[0]);
  }

  // Connects `conn` as `uid` and says hello as `app`.
  void Join(ConnId conn, std::uint32_t uid = kApp,
            const std::string &app = "org.example") {
    CHECK(Connect(conn, uid));
    CHECK(SayHello(conn, app));
  }

  // Opens a config and returns its handle, or 0 for a refusal.
  std::uint32_t OpenConfig(ConnId conn, const std::string &name = "settings",
                           const SchemaTree &tree = SettingsTree()) {
    Send(conn, solibre::config::Open{
                   .scope = WireScope::kEdition, .name = name, .schema = tree});
    const auto replies = Drain(conn);
    if (replies.size() == 1 && std::holds_alternative<Opened>(replies[0])) {
      return std::get<Opened>(replies[0]).handle;
    }
    return 0;
  }

  // The refusal the connection was answered with, if it was.
  static WireRefusal RefusalOf(const std::vector<ServiceMessage> &replies) {
    CHECK(replies.size() == 1);
    const auto *refused =
        replies.empty() ? nullptr : std::get_if<Refused>(replies.data());
    CHECK(refused != nullptr);
    return refused == nullptr ? WireRefusal::kUnsupportedVersion
                              : refused->refusal;
  }

  // Whether every connection from `first` to `last` is accepted.
  bool ConnectRange(ConnId first, ConnId last, std::uint32_t uid) {
    bool all = true;
    for (ConnId conn = first; conn <= last; ++conn) {
      all = Connect(conn, uid) && all;
    }
    return all;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Whether the replies are one `written`.
bool IsWritten(const std::vector<ServiceMessage> &replies) {
  return replies.size() == 1 && std::holds_alternative<Written>(replies[0]);
}

bool Ends(const std::vector<ConnId> &ended, ConnId conn) {
  return std::ranges::find(ended, conn) != ended.end();
}

void TestTheHelloIsAnsweredWithTheProtocolVersion() {
  Rig rig;
  CHECK(rig.Connect(1, kApp));
  rig.Send(1, Hello{.lowest = 0, .highest = 5, .app = "org.example"});
  const auto replies = rig.Drain(1);
  CHECK(replies.size() == 1);
  CHECK(std::get<solibre::config::Welcome>(replies[0]).version == 1);
}

void TestAHelloThatSpeaksNoVersionOfOursIsRefusedAndEnded() {
  for (const auto &[lowest, highest] :
       {std::pair<std::uint16_t, std::uint16_t>{2, 3}, {0, 0}, {5, 2}}) {
    Rig rig;
    CHECK(rig.Connect(1, kApp));
    rig.Send(1, Hello{.lowest = lowest, .highest = highest, .app = "a.b"});
    CHECK(Rig::RefusalOf(rig.Drain(1)) == WireRefusal::kUnsupportedVersion);
    CHECK(Ends(rig.hub.TakeEnded(), 1));
  }
}

void TestAnAppIdThatBreaksItsRuleIsRefusedInvalidNameAndNeverLogged() {
  Rig rig;
  CHECK(rig.Connect(1, kApp));
  rig.Send(1, Hello{.lowest = 1,
                    .highest = 1,
                    .app = "org.example\nconfig-service: forged"});
  CHECK(Rig::RefusalOf(rig.Drain(1)) == WireRefusal::kInvalidName);
  CHECK(Ends(rig.hub.TakeEnded(), 1));
  CHECK(rig.log.lines.size() == 1);
  CHECK(rig.log.lines[0] ==
        "config-service: uid 102: refused an invalid app id: invalid-name");
}

void TestAnAppIdTheUidMayNotUseIsRefusedNotPermittedAndLogged() {
  Rig rig;
  CHECK(rig.Connect(1, kApp));
  rig.Send(1, Hello{.lowest = 1, .highest = 1, .app = kDisplayApp});
  CHECK(Rig::RefusalOf(rig.Drain(1)) == WireRefusal::kNotPermitted);
  CHECK(Ends(rig.hub.TakeEnded(), 1));
  CHECK(rig.log.lines ==
        std::vector<std::string>{
            "config-service: uid 102: refused org.solibre.display: "
            "not-permitted"});
}

void TestEachUidMayUseWhatTheAccessTableGivesIt() {
  Rig rig;
  CHECK(rig.Connect(1, kRoot));
  CHECK(rig.SayHello(1, kDisplayApp));
  CHECK(rig.Connect(2, kDisplay));
  CHECK(rig.SayHello(2, kDisplayApp));
  CHECK(rig.Connect(3, kDisplay));
  rig.Send(3, Hello{.lowest = 1, .highest = 1, .app = "org.example"});
  CHECK(Rig::RefusalOf(rig.Drain(3)) == WireRefusal::kNotPermitted);
  CHECK(rig.Connect(4, kOther));
  rig.Send(4, Hello{.lowest = 1, .highest = 1, .app = "org.example"});
  CHECK(Rig::RefusalOf(rig.Drain(4)) == WireRefusal::kNotPermitted);
}

void TestAConnectionThatSendsNoHelloIsEndedAfterFiveSeconds() {
  Rig rig;
  CHECK(rig.Connect(1, kApp));
  CHECK(rig.hub.NextDue() == 5000.0);
  rig.hub.Tick(4999);
  CHECK(rig.hub.TakeEnded().empty());
  rig.hub.Tick(5000);
  CHECK(Ends(rig.hub.TakeEnded(), 1));
  CHECK(rig.log.lines ==
        std::vector<std::string>{
            "config-service: uid 102: ended the connection: no hello within "
            "5 seconds"});
}

void TestAConnectionThatSaidHelloIsNotEndedByTheDeadline() {
  Rig rig;
  rig.Join(1);
  CHECK(!rig.hub.NextDue().has_value());
  rig.hub.Tick(60000);
  CHECK(rig.hub.TakeEnded().empty());
}

void TestAMessageBeforeHelloEndsTheConnection() {
  Rig rig;
  CHECK(rig.Connect(1, kApp));
  rig.Send(1, Close{.handle = 1});
  CHECK(Ends(rig.hub.TakeEnded(), 1));
  CHECK(rig.log.Count("ended the connection: a message before hello") == 1);
}

void TestASecondHelloEndsTheConnection() {
  Rig rig;
  rig.Join(1);
  rig.Send(1, Hello{.lowest = 1, .highest = 1, .app = "org.example"});
  CHECK(Ends(rig.hub.TakeEnded(), 1));
  CHECK(rig.log.Count("a second hello") == 1);
}

void TestEveryOtherBadPacketEndsTheConnectionAndIsLogged() {
  const std::vector<std::pair<Packet, std::string>> cases = {
      {Packet{.bytes = {std::byte{1}, std::byte{2}, std::byte{3}}},
       "truncated"},
      {Packet{.bytes = {}}, "an empty message"},
      {Packet{.bytes = Encode(Hello{.lowest = 1, .highest = 1, .app = "a.b"}),
              .truncated = true},
       "a message of more than 64 KiB"},
      {Packet{.bytes = Encode(Hello{.lowest = 1, .highest = 1, .app = "a.b"}),
              .had_control = true},
       "a message carrying descriptors"},
  };
  for (const auto &[packet, why] : cases) {
    Rig rig;
    CHECK(rig.Connect(1, kApp));
    rig.hub.Received(1, packet, 0);
    CHECK(Ends(rig.hub.TakeEnded(), 1));
    CHECK(rig.log.Count("ended the connection: " + why) == 1);
  }
}

void TestAHangUpClosesTheConnectionsConfigsAndForgetsIt() {
  Rig rig;
  rig.Join(1);
  CHECK(rig.OpenConfig(1) == 1);
  rig.hub.Received(1,
                   Packet{.bytes = {},
                          .truncated = false,
                          .had_control = false,
                          .closed = true},
                   10);
  CHECK(rig.hub.ConnectionCount() == 0);
  CHECK(rig.configs.EntryCount() == 0);
  CHECK(rig.log.lines.empty());
}

void TestAnEndedConnectionIsIgnoredAndForgottenOnceTheEdgeClosesIt() {
  Rig rig;
  rig.Join(1);
  rig.Send(1, Hello{.lowest = 1, .highest = 1, .app = "org.example"});
  rig.Send(1, Close{.handle = 1});
  CHECK(rig.log.lines.size() == 1);
  rig.hub.Closed(1);
  CHECK(rig.hub.ConnectionCount() == 0);
}

void TestThe129thConnectionIsRefused() {
  Rig rig;
  CHECK(rig.ConnectRange(1, 128, kRoot));
  CHECK(!rig.Connect(129, kRoot));
  CHECK(rig.hub.ConnectionCount() == 128);
}

void TestAppAndUidsWithNoAppIdShare96ConnectionsAndRootAndDisplayKeepTheRest() {
  Rig rig;
  CHECK(rig.ConnectRange(1, 48, kApp));
  CHECK(rig.ConnectRange(49, 96, kOther));
  CHECK(!rig.Connect(97, kApp));
  CHECK(!rig.Connect(98, kOther));
  // The 32 left are root's and the display's.
  CHECK(rig.ConnectRange(100, 115, kRoot));
  CHECK(rig.ConnectRange(116, 131, kDisplay));
  CHECK(!rig.Connect(200, kRoot));
  CHECK(rig.hub.ConnectionCount() == 128);
}

void TestAConnectionHungUpMakesRoomForAnother() {
  Rig rig;
  CHECK(rig.ConnectRange(1, 96, kApp));
  CHECK(!rig.Connect(97, kApp));
  rig.hub.HungUp(5, 0);
  CHECK(rig.Connect(97, kApp));
}

void TestOpenIsAnsweredWithAHandleAndTheValues() {
  Rig rig;
  rig.Join(1);
  rig.Send(1, Open{.scope = WireScope::kMachine,
                   .name = "settings",
                   .schema = SettingsTree()});
  const auto replies = rig.Drain(1);
  CHECK(replies.size() == 1);
  const auto &opened = std::get<Opened>(replies[0]);
  CHECK(opened.handle == 1);
  CHECK(opened.values == solibre::config::Defaults(SettingsTree()));
  CHECK(rig.OpenConfig(1, "other") == 2);
}

void TestAnOpenOfTheUserScopeIsRefusedNotPermitted() {
  Rig rig;
  rig.Join(1);
  rig.Send(1, Open{.scope = WireScope::kUser,
                   .name = "settings",
                   .schema = SettingsTree()});
  CHECK(Rig::RefusalOf(rig.Drain(1)) == WireRefusal::kNotPermitted);
  CHECK(rig.hub.TakeEnded().empty());
}

void TestAnOpenWithABadNameOrSchemaIsRefused() {
  Rig rig;
  rig.Join(1);
  rig.Send(1, Open{.scope = WireScope::kEdition,
                   .name = "Bad Name",
                   .schema = SettingsTree()});
  CHECK(Rig::RefusalOf(rig.Drain(1)) == WireRefusal::kInvalidName);
  SchemaTree broken = SettingsTree();
  broken.version = 0;
  rig.Send(
      1,
      Open{.scope = WireScope::kEdition, .name = "settings", .schema = broken});
  CHECK(Rig::RefusalOf(rig.Drain(1)) == WireRefusal::kInvalidSchema);
  CHECK(rig.hub.TakeEnded().empty());
  CHECK(rig.configs.EntryCount() == 0);
}

void TestA17thOpenOnOneConnectionIsRefusedLimit() {
  Rig rig;
  rig.Join(1);
  for (int i = 0; i < 16; ++i) {
    CHECK(rig.OpenConfig(1, "c" + std::to_string(i)) != 0);
  }
  rig.Send(1, Open{.scope = WireScope::kEdition,
                   .name = "c16",
                   .schema = SettingsTree()});
  CHECK(Rig::RefusalOf(rig.Drain(1)) == WireRefusal::kLimit);
  CHECK(rig.log.lines.back() ==
        "config-service: uid 102: refused org.example: limit");
}

void TestAnAppIdWith64ClientsRefusesAnotherOpenLimit() {
  Rig rig;
  for (ConnId conn = 1; conn <= 64; ++conn) {
    rig.Join(conn);
    CHECK(rig.OpenConfig(conn, "c" + std::to_string(conn)) != 0);
  }
  rig.Join(65);
  rig.Send(65, Open{.scope = WireScope::kEdition,
                    .name = "c65",
                    .schema = SettingsTree()});
  CHECK(Rig::RefusalOf(rig.Drain(65)) == WireRefusal::kLimit);
}

void TestAWriteIsAnsweredWithTheKeysTheServiceRejected() {
  Rig rig;
  rig.Join(1);
  const std::uint32_t handle = rig.OpenConfig(1);
  rig.Send(1, Write{.handle = handle,
                    .keys = {Pair("n", Value::Int(99)),
                             Pair("a", Value::String("ok"))}});
  const auto replies = rig.Drain(1);
  CHECK(replies.size() == 1);
  const auto &written = std::get<Written>(replies[0]);
  CHECK(written.handle == handle);
  CHECK(written.rejected == std::vector<KeyValue>{Pair("n", Value::Int(1))});
}

void TestAWriteToAHandleTheConnectionDoesNotHoldEndsIt() {
  Rig rig;
  rig.Join(1);
  rig.Join(2);
  const std::uint32_t handle = rig.OpenConfig(1);
  // Another connection's handle is no handle of this one.
  rig.Send(2, Write{.handle = handle, .keys = {}});
  CHECK(Ends(rig.hub.TakeEnded(), 2));
  CHECK(rig.log.Count("a handle the connection doesn't hold") == 1);
}

void TestACloseOfAHandleNotHeldEndsTheConnectionAndAHeldOneFreesIt() {
  Rig rig;
  rig.Join(1);
  const std::uint32_t handle = rig.OpenConfig(1);
  rig.Send(1, Close{.handle = handle});
  CHECK(rig.configs.EntryCount() == 0);
  CHECK(rig.hub.TakeEnded().empty());
  rig.Send(1, Close{.handle = handle});
  CHECK(Ends(rig.hub.TakeEnded(), 1));
}

void TestAWriteNamingAKeyItsSchemaLacksEndsTheConnectionAndLogsNoPath() {
  Rig rig;
  rig.Join(1);
  const std::uint32_t handle = rig.OpenConfig(1);
  rig.Send(
      1, Write{.handle = handle, .keys = {Pair("secret-path", Value::Int(1))}});
  CHECK(Ends(rig.hub.TakeEnded(), 1));
  CHECK(rig.log.lines.size() == 1);
  CHECK(rig.log.Count("secret-path") == 0);
  CHECK(rig.log.Count("ended the connection: a write naming a key path") == 1);
}

void TestAWritePastTheValuesLimitIsRefusedLimitAndTheConnectionStays() {
  Rig rig;
  rig.Join(1);
  SchemaTree tree;
  tree.version = 2;
  std::vector<KeyValue> keys;
  for (int i = 0; i < 9; ++i) {
    const std::string name = "k" + std::to_string(i);
    tree.Add(solibre::config::testing::KeyEntry(
        name,
        solibre::config::Kind{.base = solibre::config::Base::kString,
                              .list = false},
        Value::String(""), 0));
    keys.push_back(Pair(name, Value::String(std::string(3800, 'v'))));
  }
  const std::uint32_t handle = rig.OpenConfig(1, "big", tree);
  rig.Send(1, Write{.handle = handle, .keys = keys});
  CHECK(Rig::RefusalOf(rig.Drain(1)) == WireRefusal::kLimit);
  CHECK(rig.hub.TakeEnded().empty());
}

void TestThe1001stWriteInASecondIsRefusedLimitAndTheWindowThenResets() {
  Rig rig;
  rig.Join(1);
  const std::uint32_t handle = rig.OpenConfig(1);
  for (int i = 0; i < 1000; ++i) {
    rig.now = 10 + i * 0.5;
    rig.Send(1, Write{.handle = handle, .keys = {}});
    const auto replies = rig.Drain(1);
    CHECK(IsWritten(replies));
  }
  rig.now = 600;
  rig.Send(1, Write{.handle = handle, .keys = {}});
  CHECK(Rig::RefusalOf(rig.Drain(1)) == WireRefusal::kLimit);
  // The window runs from the first write, at 0, to just before 1000.
  rig.now = 999;
  rig.Send(1, Write{.handle = handle, .keys = {}});
  CHECK(Rig::RefusalOf(rig.Drain(1)) == WireRefusal::kLimit);
  rig.now = 1000;
  rig.Send(1, Write{.handle = handle, .keys = {}});
  const auto replies = rig.Drain(1);
  CHECK(IsWritten(replies));
}

void TestAWriteReachesTheOtherConnectionsWithTheConfigOpen() {
  Rig rig;
  rig.Join(1);
  rig.Join(2);
  const std::uint32_t one = rig.OpenConfig(1);
  const std::uint32_t two = rig.OpenConfig(2);
  static_cast<void>(rig.hub.TakeDirty());
  rig.Send(1, Write{.handle = one, .keys = {Pair("a", Value::String("new"))}});
  CHECK(rig.hub.TakeDirty() == std::set<ConnId>({1, 2}));
  CHECK(rig.Drain(1).size() == 1);
  const auto events = rig.Drain(2);
  CHECK(events.size() == 1);
  const auto &changed = std::get<Changed>(events[0]);
  CHECK(changed.handle == two);
  CHECK(changed.changed ==
        std::vector<KeyValue>{Pair("a", Value::String("new"))});
}

// Two connections join and open the config, and the first writes a of 1.
std::uint32_t JoinTwoAndWriteFromOne(Rig &rig) {
  rig.Join(1);
  rig.Join(2);
  const std::uint32_t one = rig.OpenConfig(1);
  rig.OpenConfig(2);
  rig.Send(1, Write{.handle = one, .keys = {Pair("a", Value::String("1"))}});
  return one;
}

void TestTwoWritesGiveAConnectionThatCanTakeMessagesTwoEvents() {
  Rig rig;
  const std::uint32_t one = JoinTwoAndWriteFromOne(rig);
  rig.Send(1, Write{.handle = one, .keys = {Pair("a", Value::String("2"))}});
  CHECK(rig.Drain(2).size() == 2);
}

void TestAConnectionThatCantTakeMessagesGetsOneMergedEvent() {
  Rig rig;
  const std::uint32_t one = JoinTwoAndWriteFromOne(rig);
  // The edge couldn't send it: the message is held.
  rig.hub.Flushed(2, 0);
  rig.Send(1, Write{.handle = one, .keys = {Pair("a", Value::String("2"))}});
  rig.Send(1, Write{.handle = one, .keys = {Pair("n", Value::Int(5))}});
  // The first event was never sent, so the two that followed went into it.
  const auto events = rig.Drain(2);
  CHECK(events.size() == 1);
  const auto &changed = std::get<Changed>(events[0]);
  const std::vector<KeyValue> merged = {Pair("a", Value::String("2")),
                                        Pair("n", Value::Int(5))};
  CHECK(changed.changed == merged);
}

void TestAConnectionHoldingMoreThan64MessagesIsEndedWhenTheEdgeFlushes() {
  Rig rig;
  rig.Join(1);
  rig.Join(2);
  const std::uint32_t one = rig.OpenConfig(1);
  rig.OpenConfig(2);
  for (int i = 0; i < 65; ++i) {
    rig.Send(2, Open{.scope = WireScope::kEdition,
                     .name = i % 2 == 0 ? "x" : "Bad Name",
                     .schema = SettingsTree()});
  }
  rig.hub.Flushed(2, 0);
  CHECK(Ends(rig.hub.TakeEnded(), 2));
  CHECK(rig.log.Count("more replies held") == 1);
  static_cast<void>(one);
}

void TestTheReplyPast64EndsTheConnectionAtOnceAndTheRestOfTheTurnIsIgnored() {
  Rig rig;
  rig.Join(1);
  rig.Join(2);
  for (int i = 0; i < 70; ++i) {
    rig.Send(
        2,
        Open{.scope = WireScope::kUser, .name = "x", .schema = SettingsTree()});
  }
  CHECK(Ends(rig.hub.TakeEnded(), 2));
  CHECK(rig.log.Count("more replies held") == 1);
  CHECK(rig.Drain(2).size() == 65);
}

void TestChangeEventsPast256KiBEndTheConnectionAtOnce() {
  Rig rig;
  rig.Join(1);
  rig.Join(2);
  SchemaTree tree;
  tree.version = 2;
  solibre::config::KeySpec text = solibre::config::testing::KeyEntry(
      "a",
      solibre::config::Kind{.base = solibre::config::Base::kString,
                            .list = true},
      Value::List({}), 0);
  text.constraints.max_count = 8;
  tree.Add(text);
  std::vector<std::uint32_t> mine;
  for (int i = 0; i < 10; ++i) {
    const std::string name = "c" + std::to_string(i);
    mine.push_back(rig.OpenConfig(1, name, tree));
    CHECK(mine.back() != 0);
    CHECK(rig.OpenConfig(2, name, tree) != 0);
  }
  // Connection 2 takes nothing, so each write's event is held.
  rig.hub.Flushed(2, 0);
  // Eight strings of 4000 bytes fill a config's 32 KiB of values.
  const Value big = Value::List(std::vector<solibre::config::Scalar>(
      8, solibre::config::Scalar(std::string(4000, 'v'))));
  for (const std::uint32_t handle : mine) {
    rig.Send(1, Write{.handle = handle, .keys = {Pair("a", big)}});
  }
  CHECK(Ends(rig.hub.TakeEnded(), 2));
  CHECK(rig.log.Count("more replies held") == 1);
}

void TestAConnectionHoldingFewMessagesIsNotEndedByAFlush() {
  Rig rig;
  rig.Join(1);
  rig.Send(
      1,
      Open{.scope = WireScope::kUser, .name = "x", .schema = SettingsTree()});
  rig.hub.Flushed(1, 0);
  CHECK(rig.hub.TakeEnded().empty());
}

void TestDirtyAndEndedConnectionsAreGivenOnce() {
  Rig rig;
  rig.Join(1);
  rig.OpenConfig(1);
  rig.Send(1, Close{.handle = 7});
  CHECK(!rig.hub.TakeDirty().empty());
  CHECK(rig.hub.TakeDirty().empty());
  CHECK(rig.hub.TakeEnded().size() == 1);
  CHECK(rig.hub.TakeEnded().empty());
}

void TestSixtyFourConfigsFailingWithNoSpaceAndClosedRefuseTheNextOpenLimit() {
  Rig rig;
  for (ConnId conn = 1; conn <= 64; ++conn) {
    rig.Join(conn, kApp, "org.app" + std::to_string(conn));
    const std::uint32_t handle = rig.OpenConfig(conn);
    rig.Send(
        conn,
        Write{.handle = handle,
              .keys = {Pair("a", Value::String("v" + std::to_string(conn)))}});
    rig.Drain(conn);
  }
  rig.files.write_error = 28;
  rig.hub.Tick(1000);
  for (ConnId conn = 1; conn <= 64; ++conn) {
    rig.hub.HungUp(conn, 2000);
  }
  CHECK(rig.configs.EntryCount() == 64);
  rig.Join(65, kApp, "org.app65");
  rig.Send(65, Open{.scope = WireScope::kEdition,
                    .name = "settings",
                    .schema = SettingsTree()});
  CHECK(Rig::RefusalOf(rig.Drain(65)) == WireRefusal::kLimit);
  CHECK(rig.hub.TakeEnded().empty());
  // A config that was kept opens again with the value it held.
  rig.Join(66, kApp, "org.app7");
  rig.Send(66, Open{.scope = WireScope::kEdition,
                    .name = "settings",
                    .schema = SettingsTree()});
  const auto replies = rig.Drain(66);
  CHECK(replies.size() == 1);
  CHECK(std::get<Opened>(replies[0]).values[0] == Value::String("v7"));
}

void TestAFileChangeIsPassedToTheRegistry() {
  Rig rig;
  rig.Join(1);
  rig.OpenConfig(1);
  rig.Drain(1);
  static_cast<void>(rig.hub.TakeDirty());
  rig.files.Edit(
      solibre::config::testing::SettingsAddress(),
      "config schema=2 {\n a \"hand\"\n n 3\n g {\n  b #true\n }\n}\n");
  rig.hub.FileChanged(solibre::config::testing::SettingsAddress(), 100);
  CHECK(rig.hub.NextDue() == 300.0);
  rig.hub.Tick(300);
  const auto events = rig.Drain(1);
  CHECK(events.size() == 1);
  if (!events.empty() && std::holds_alternative<Changed>(events[0])) {
    CHECK(!std::get<Changed>(events[0]).changed.empty());
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheHelloIsAnsweredWithTheProtocolVersion();
  TestAHelloThatSpeaksNoVersionOfOursIsRefusedAndEnded();
  TestAnAppIdThatBreaksItsRuleIsRefusedInvalidNameAndNeverLogged();
  TestAnAppIdTheUidMayNotUseIsRefusedNotPermittedAndLogged();
  TestEachUidMayUseWhatTheAccessTableGivesIt();
  TestAConnectionThatSendsNoHelloIsEndedAfterFiveSeconds();
  TestAConnectionThatSaidHelloIsNotEndedByTheDeadline();
  TestAMessageBeforeHelloEndsTheConnection();
  TestASecondHelloEndsTheConnection();
  TestEveryOtherBadPacketEndsTheConnectionAndIsLogged();
  TestAHangUpClosesTheConnectionsConfigsAndForgetsIt();
  TestAnEndedConnectionIsIgnoredAndForgottenOnceTheEdgeClosesIt();
  TestThe129thConnectionIsRefused();
  TestAppAndUidsWithNoAppIdShare96ConnectionsAndRootAndDisplayKeepTheRest();
  TestAConnectionHungUpMakesRoomForAnother();
  TestOpenIsAnsweredWithAHandleAndTheValues();
  TestAnOpenOfTheUserScopeIsRefusedNotPermitted();
  TestAnOpenWithABadNameOrSchemaIsRefused();
  TestA17thOpenOnOneConnectionIsRefusedLimit();
  TestAnAppIdWith64ClientsRefusesAnotherOpenLimit();
  TestAWriteIsAnsweredWithTheKeysTheServiceRejected();
  TestAWriteToAHandleTheConnectionDoesNotHoldEndsIt();
  TestACloseOfAHandleNotHeldEndsTheConnectionAndAHeldOneFreesIt();
  TestAWriteNamingAKeyItsSchemaLacksEndsTheConnectionAndLogsNoPath();
  TestAWritePastTheValuesLimitIsRefusedLimitAndTheConnectionStays();
  TestThe1001stWriteInASecondIsRefusedLimitAndTheWindowThenResets();
  TestAWriteReachesTheOtherConnectionsWithTheConfigOpen();
  TestTwoWritesGiveAConnectionThatCanTakeMessagesTwoEvents();
  TestAConnectionThatCantTakeMessagesGetsOneMergedEvent();
  TestAConnectionHoldingMoreThan64MessagesIsEndedWhenTheEdgeFlushes();
  TestTheReplyPast64EndsTheConnectionAtOnceAndTheRestOfTheTurnIsIgnored();
  TestChangeEventsPast256KiBEndTheConnectionAtOnce();
  TestAConnectionHoldingFewMessagesIsNotEndedByAFlush();
  TestDirtyAndEndedConnectionsAreGivenOnce();
  TestSixtyFourConfigsFailingWithNoSpaceAndClosedRefuseTheNextOpenLimit();
  TestAFileChangeIsPassedToTheRegistry();
  return check_status();
}
