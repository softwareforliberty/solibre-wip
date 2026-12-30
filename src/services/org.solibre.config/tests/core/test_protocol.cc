// Covers: config-service R44, R45, R69
//
// The protocol's messages: each one encoded to the design's bytes and decoded
// back, the size the schema and the values have on the wire, and every way a
// message is rejected.
#include "core/protocol.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <span>
#include <string>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../spec_builders.h"
#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"

// The bytes and the counts below are the design's own layout.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::Base;
using solibre::config::Changed;
using solibre::config::ClientMessage;
using solibre::config::Close;
using solibre::config::Colour;
using solibre::config::Constraints;
using solibre::config::Conversion;
using solibre::config::ConvertOp;
using solibre::config::DecodeClient;
using solibre::config::DecodeService;
using solibre::config::DropOp;
using solibre::config::Encode;
using solibre::config::EncodedSchemaSize;
using solibre::config::EncodedSize;
using solibre::config::Hello;
using solibre::config::KeyValue;
using solibre::config::Kind;
using solibre::config::MapEnumOp;
using solibre::config::MigrationStep;
using solibre::config::MoveOp;
using solibre::config::Open;
using solibre::config::Opened;
using solibre::config::Refused;
using solibre::config::Scalar;
using solibre::config::SchemaTree;
using solibre::config::ServiceMessage;
using solibre::config::Value;
using solibre::config::Welcome;
using solibre::config::WireRefusal;
using solibre::config::WireScope;
using solibre::config::Write;
using solibre::config::Written;
using solibre::config::testing::GroupSpec;
using solibre::config::testing::Spec;

using Bytes = std::vector<std::byte>;

Bytes BytesOf(std::initializer_list<int> values) {
  Bytes bytes;
  bytes.reserve(values.size());
  for (const int value : values) {
    bytes.push_back(static_cast<std::byte>(value));
  }
  return bytes;
}

// The bytes of a message, for a test to cut or to extend.
template <typename Message>
Bytes Wire(const Message &message) {
  return Encode(message);
}

// A schema with a group, every kind of key, a list default and a step of
// each operation.
SchemaTree RichSchema() {
  SchemaTree tree;
  tree.version = 3;
  tree.Add(Spec("flag", Kind{.base = Base::kBool, .list = false},
                Value::Bool(true)));
  tree.Add(GroupSpec("ui"));
  Constraints whole;
  whole.has_range = true;
  whole.int_min = -5;
  whole.int_max = 50;
  tree.Add(Spec("ui/size", Kind{.base = Base::kInt, .list = false},
                Value::Int(7), whole));
  Constraints real;
  real.has_range = true;
  real.min = 0.5;
  real.max = 100.25;
  tree.Add(Spec("ui/ratio", Kind{.base = Base::kDouble, .list = false},
                Value::Double(3.5), real));
  Constraints text;
  text.max_length = 64;
  tree.Add(Spec("name", Kind{.base = Base::kString, .list = false},
                Value::String("caf\xc3\xa9"), text));
  Constraints names;
  names.enum_names = {"brush", "pen"};
  tree.Add(Spec("tool", Kind{.base = Base::kEnum, .list = false},
                Value::String("pen"), names));
  tree.Add(Spec("colour", Kind{.base = Base::kColour, .list = false},
                Value::OfColour(Colour::Rgba(1, 2, 3, 4))));
  Constraints list;
  list.has_range = true;
  list.int_min = 0;
  list.int_max = 9;
  list.max_count = 5;
  tree.Add(Spec("steps", Kind{.base = Base::kInt, .list = true},
                Value::List({Scalar(std::int64_t{1}), Scalar(std::int64_t{2})}),
                list));
  Constraints words;
  words.max_length = 8;
  words.max_count = 3;
  tree.Add(Spec("words", Kind{.base = Base::kString, .list = true},
                Value::List({}), words));
  tree.steps.push_back(MigrationStep{
      .from = 1,
      .ops = {
          MoveOp{.from = "old", .to = "ui/size"}, DropOp{"gone"},
          MapEnumOp{.path = "tool", .map = {{"a", "brush"}, {"b", "pen"}}},
          ConvertOp{.path = "ratio", .conversion = Conversion::kIntToDouble}}});
  tree.steps.push_back(MigrationStep{.from = 2, .ops = {}});
  return tree;
}

template <typename Message>
bool RoundTripsAsClient(const Message &message) {
  const auto decoded = DecodeClient(Wire(ClientMessage(message)));
  return decoded.has_value() && std::holds_alternative<Message>(*decoded) &&
         std::get<Message>(*decoded) == message;
}

template <typename Message>
bool RoundTripsAsService(const Message &message) {
  const auto decoded = DecodeService(Wire(ServiceMessage(message)));
  return decoded.has_value() && std::holds_alternative<Message>(*decoded) &&
         std::get<Message>(*decoded) == message;
}

// Every kind of value, a list of each kind of scalar and the empty list.
std::vector<Value> EveryValue() {
  return {Value::Bool(false),
          Value::Bool(true),
          Value::Int(0),
          Value::Int(std::numeric_limits<std::int64_t>::min()),
          Value::Int(std::numeric_limits<std::int64_t>::max()),
          Value::Double(-1.5e300),
          Value::Double(0.1),
          Value::String(""),
          Value::String("plain"),
          Value::String(std::string("a\0b", 3)),
          Value::String("\xe2\x82\xac"),
          Value::OfColour(Colour::Rgba(255, 0, 128, 7)),
          Value::List({}),
          Value::List({Scalar(true), Scalar(false)}),
          Value::List({Scalar(std::int64_t{-3}), Scalar(std::int64_t{4})}),
          Value::List({Scalar(0.25)}),
          Value::List({Scalar(std::string("x")), Scalar(std::string(""))}),
          Value::List({Scalar(Colour{0x112233})})};
}

void TestHelloRoundTripsAndIsTheDesignsBytes() {
  const Hello hello{.lowest = 1, .highest = 2, .app = "ab"};
  CHECK(RoundTripsAsClient(hello));
  CHECK(Wire(ClientMessage(hello)) ==
        BytesOf({1, 0, 0, 0, 1, 0, 2, 0, 2, 0, 'a', 'b'}));
}

void TestOpenRoundTripsWithAnySchemaAndEachScope() {
  for (const WireScope scope :
       {WireScope::kEdition, WireScope::kMachine, WireScope::kUser}) {
    CHECK(RoundTripsAsClient(Open{scope, "app-settings", RichSchema()}));
  }
  CHECK(RoundTripsAsClient(Open{WireScope::kEdition, "a", SchemaTree{}}));
}

void TestOpenIsItsHeaderItsScopeItsNameAndTheSchema() {
  const Open open{
      .scope = WireScope::kMachine, .name = "xy", .schema = RichSchema()};
  const Bytes bytes = Wire(ClientMessage(open));
  CHECK(bytes.size() == 4 + 1 + (2 + 2) + EncodedSchemaSize(open.schema));
  CHECK(bytes[0] == std::byte{2});
  CHECK(bytes[4] == std::byte{1});
}

void TestTheSizeOfEachSchemaIsWhatItsEncodingTakes() {
  for (const SchemaTree &tree : {SchemaTree{}, RichSchema()}) {
    const Open open{.scope = WireScope::kEdition, .name = "n", .schema = tree};
    CHECK(Wire(ClientMessage(open)).size() ==
          4 + 1 + (2 + 1) + EncodedSchemaSize(tree));
  }
}

void TestAnOpenAddsNoDetailOfAKeyOtherThanItsKindUses() {
  // A range on a key that is no number is not on the wire, and the size says
  // so.
  SchemaTree tree;
  tree.version = 1;
  Constraints limits;
  limits.has_range = true;
  tree.Add(Spec("s", Kind{.base = Base::kString, .list = false},
                Value::String("x"), limits));
  const Bytes bytes = Wire(ClientMessage(
      Open{.scope = WireScope::kEdition, .name = "n", .schema = tree}));
  CHECK(bytes.size() == 4 + 1 + (2 + 1) + EncodedSchemaSize(tree));
  const auto decoded = DecodeClient(bytes);
  CHECK(decoded.has_value());
  if (decoded) {
    const auto &open = std::get<Open>(*decoded);
    CHECK(!open.schema.entries[0].constraints.has_range);
  }
}

void TestWriteRoundTripsEachKindOfValue() {
  for (const Value &value : EveryValue()) {
    CHECK(RoundTripsAsClient(Write{9, {KeyValue{"a/b", value}}}));
  }
  CHECK(RoundTripsAsClient(Write{0, {}}));
  CHECK(RoundTripsAsClient(
      Write{0xFFFFFFFF,
            {KeyValue{"a", Value::Bool(true)}, KeyValue{"b", Value::Int(2)}}}));
}

void TestWriteIsItsHandleItsCountAndEachKeysPathAndValue() {
  CHECK(Wire(ClientMessage(Write{7, {KeyValue{"k", Value::Bool(true)}}})) ==
        BytesOf({3, 0, 0, 0, 7, 0, 0, 0, 1, 0, 1, 0, 'k', 0, 1}));
}

void TestCloseRoundTripsAndIsItsHandle() {
  CHECK(RoundTripsAsClient(Close{5}));
  CHECK(Wire(ClientMessage(Close{0x01020304})) ==
        BytesOf({4, 0, 0, 0, 4, 3, 2, 1}));
}

void TestWelcomeRoundTripsAndIsItsVersion() {
  CHECK(RoundTripsAsService(Welcome{1}));
  CHECK(Wire(ServiceMessage(Welcome{1})) == BytesOf({0x81, 0, 0, 0, 1, 0}));
}

void TestRefusedRoundTripsEachRefusal() {
  for (const WireRefusal refusal :
       {WireRefusal::kUnsupportedVersion, WireRefusal::kInvalidName,
        WireRefusal::kInvalidSchema, WireRefusal::kNotPermitted,
        WireRefusal::kLimit}) {
    CHECK(RoundTripsAsService(Refused{refusal}));
  }
  CHECK(Wire(ServiceMessage(Refused{WireRefusal::kLimit})) ==
        BytesOf({0x82, 0, 0, 0, 5}));
  CHECK(Wire(ServiceMessage(Refused{WireRefusal::kUnsupportedVersion})) ==
        BytesOf({0x82, 0, 0, 0, 1}));
}

void TestOpenedRoundTripsItsValuesByKey() {
  CHECK(RoundTripsAsService(Opened{3, EveryValue()}));
  CHECK(RoundTripsAsService(Opened{0, {}}));
}

void TestOpenedIsItsHandleItsCountAndEachValueAsEncodedSizeSays() {
  const std::vector<Value> values = EveryValue();
  CHECK(Wire(ServiceMessage(Opened{1, values})).size() ==
        4 + 4 + 2 + EncodedSize(values));
  CHECK(Wire(ServiceMessage(Opened{2, {Value::Int(1)}})) ==
        BytesOf({0x83, 0, 0, 0, 2, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0}));
}

void TestWrittenCarriesEachRejectedKeyWithTheValueTheServiceHolds() {
  for (const Value &value : EveryValue()) {
    CHECK(RoundTripsAsService(Written{4, {KeyValue{"x/y", value}}}));
  }
  CHECK(RoundTripsAsService(Written{4, {}}));
  CHECK(Wire(ServiceMessage(Written{1, {KeyValue{"k", Value::Bool(false)}}})) ==
        BytesOf({0x84, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 0, 'k', 0, 0}));
}

void TestChangedCarriesEachKeyWithItsEffectiveValue() {
  for (const Value &value : EveryValue()) {
    CHECK(RoundTripsAsService(Changed{4, {KeyValue{"x", value}}}));
  }
  CHECK(Wire(ServiceMessage(Changed{1, {KeyValue{"k", Value::Bool(true)}}})) ==
        BytesOf({0x85, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 0, 'k', 0, 1}));
}

// The one double an `opened` of that double reads back as.
double ReadBack(double number) {
  const auto decoded = DecodeService(Wire(
      ServiceMessage(Opened{.handle = 1, .values = {Value::Double(number)}})));
  CHECK(decoded.has_value());
  return decoded.has_value()
             ? std::get<double>(std::get<Opened>(*decoded).values[0].data)
             : 0.0;
}

void TestSpecialDoublesReadBackAsTheyWere() {
  for (const double number :
       {std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity(), 5e-324}) {
    CHECK(ReadBack(number) == number);
  }
  CHECK(std::signbit(ReadBack(-0.0)));
  CHECK(!std::signbit(ReadBack(0.0)));
  CHECK(std::isnan(ReadBack(std::nan(""))));
}

// What a decoder says of bytes, as its reason, or "" when it takes them.
std::string ClientReason(const Bytes &bytes) {
  const auto decoded = DecodeClient(bytes);
  return decoded.has_value() ? "" : decoded.error().reason;
}

std::string ServiceReason(const Bytes &bytes) {
  const auto decoded = DecodeService(bytes);
  return decoded.has_value() ? "" : decoded.error().reason;
}

void TestAnEmptyOrCutMessageIsTruncated() {
  CHECK(ClientReason({}) == "truncated");
  CHECK(ClientReason(BytesOf({1})) == "truncated");
  CHECK(ClientReason(BytesOf({1, 0, 0})) == "truncated");
  CHECK(ServiceReason({}) == "truncated");
}

// Whether the bytes are taken and each shorter prefix of them is not.
template <typename Reason>
bool OnlyWholeIsTaken(const Bytes &bytes, Reason reason) {
  bool whole = reason(bytes).empty();
  for (std::size_t cut = 0; cut < bytes.size(); ++cut) {
    const auto end = bytes.begin() + static_cast<std::ptrdiff_t>(cut);
    whole = whole && !reason(Bytes(bytes.begin(), end)).empty();
  }
  return whole;
}

void TestEveryProperPrefixOfAClientMessageIsRejected() {
  const Open open{
      .scope = WireScope::kEdition, .name = "n", .schema = RichSchema()};
  CHECK(OnlyWholeIsTaken(Wire(ClientMessage(Hello{1, 1, "org.example"})),
                         ClientReason));
  CHECK(OnlyWholeIsTaken(Wire(ClientMessage(open)), ClientReason));
  CHECK(OnlyWholeIsTaken(
      Wire(ClientMessage(Write{1, {KeyValue{"a", Value::String("xy")}}})),
      ClientReason));
  CHECK(OnlyWholeIsTaken(Wire(ClientMessage(Close{1})), ClientReason));
}

void TestEveryProperPrefixOfAServiceMessageIsRejected() {
  CHECK(OnlyWholeIsTaken(Wire(ServiceMessage(Welcome{1})), ServiceReason));
  CHECK(OnlyWholeIsTaken(Wire(ServiceMessage(Refused{WireRefusal::kLimit})),
                         ServiceReason));
  CHECK(OnlyWholeIsTaken(Wire(ServiceMessage(Opened{1, EveryValue()})),
                         ServiceReason));
  CHECK(OnlyWholeIsTaken(
      Wire(ServiceMessage(Written{1, {KeyValue{"a", Value::Int(1)}}})),
      ServiceReason));
  CHECK(OnlyWholeIsTaken(Wire(ServiceMessage(Changed{
                             1, {KeyValue{"a", Value::List({Scalar(true)})}}})),
                         ServiceReason));
}

void TestTrailingBytesAreRejected() {
  Bytes close = Wire(ClientMessage(Close{1}));
  close.push_back(std::byte{0});
  CHECK(ClientReason(close) == "trailing bytes");
  Bytes welcome = Wire(ServiceMessage(Welcome{1}));
  welcome.push_back(std::byte{0});
  CHECK(ServiceReason(welcome) == "trailing bytes");
}

void TestANonzeroFlagIsRejected() {
  Bytes close = Wire(ClientMessage(Close{1}));
  close[2] = std::byte{1};
  CHECK(ClientReason(close) == "nonzero flags");
  close[2] = std::byte{0};
  close[3] = std::byte{0x80};
  CHECK(ClientReason(close) == "nonzero flags");
  Bytes welcome = Wire(ServiceMessage(Welcome{1}));
  welcome[3] = std::byte{1};
  CHECK(ServiceReason(welcome) == "nonzero flags");
}

void TestAnUnknownMessageKindIsRejected() {
  for (const int kind : {0, 5, 0x81, 0xFF, 0x100, 0xFFFF}) {
    CHECK(ClientReason(BytesOf({kind & 0xFF, kind >> 8, 0, 0, 0, 0, 0, 0})) ==
          "unknown kind");
  }
  for (const int kind : {0, 1, 0x80, 0x86, 0xFFFF}) {
    CHECK(ServiceReason(BytesOf({kind & 0xFF, kind >> 8, 0, 0, 0, 0, 0, 0})) ==
          "unknown kind");
  }
}

void TestEachDecoderRefusesTheOtherSidesMessages() {
  CHECK(ClientReason(Wire(ServiceMessage(Welcome{1}))) == "unknown kind");
  CHECK(ServiceReason(Wire(ClientMessage(Close{1}))) == "unknown kind");
}

void TestAStringThatIsNotUtf8IsRejectedWhereverItSits() {
  Bytes hello =
      Wire(ClientMessage(Hello{.lowest = 1, .highest = 1, .app = "ab"}));
  hello[hello.size() - 1] = std::byte{0xFF};
  CHECK(ClientReason(hello) == "not UTF-8");
  Bytes write = Wire(ClientMessage(
      Write{.handle = 1,
            .keys = {KeyValue{.path = "a", .value = Value::String("xy")}}}));
  write[write.size() - 1] = std::byte{0xC0};
  CHECK(ClientReason(write) == "not UTF-8");
  Bytes path = Wire(ClientMessage(
      Write{.handle = 1,
            .keys = {KeyValue{.path = "a", .value = Value::Bool(true)}}}));
  path[12] = std::byte{0x80};
  CHECK(ClientReason(path) == "not UTF-8");
  Bytes name = Wire(ClientMessage(Open{
      .scope = WireScope::kEdition, .name = "ab", .schema = SchemaTree{}}));
  name[7] = std::byte{0xFE};
  CHECK(ClientReason(name) == "not UTF-8");
}

void TestAValueTagThatIsUnknownIsRejected() {
  Bytes write = Wire(ClientMessage(
      Write{.handle = 1,
            .keys = {KeyValue{.path = "a", .value = Value::Bool(true)}}}));
  CHECK(write[13] == std::byte{0});
  for (const int tag : {6, 7, 0x80, 0xFF}) {
    write[13] = static_cast<std::byte>(tag);
    CHECK(ClientReason(write) == "unknown tag");
  }
}

void TestABoolThatIsNeitherZeroNorOneIsRejected() {
  Bytes write = Wire(ClientMessage(
      Write{.handle = 1,
            .keys = {KeyValue{.path = "a", .value = Value::Bool(true)}}}));
  write[14] = std::byte{2};
  CHECK(ClientReason(write) == "unknown tag");
}

void TestAListElementTagThatIsUnknownOrNotAScalarIsRejected() {
  const Bytes list = Wire(ClientMessage(Write{
      .handle = 1,
      .keys = {KeyValue{.path = "a", .value = Value::List({Scalar(true)})}}}));
  Bytes unknown = list;
  unknown[14] = std::byte{6};
  CHECK(ClientReason(unknown) == "unknown tag");
  Bytes nested = list;
  nested[14] = std::byte{5};
  CHECK(ClientReason(nested) == "unknown tag");
}

void TestAScopeARefusalAndAConversionThatAreUnknownAreRejected() {
  Bytes open = Wire(ClientMessage(
      Open{.scope = WireScope::kEdition, .name = "n", .schema = SchemaTree{}}));
  open[4] = std::byte{3};
  CHECK(ClientReason(open) == "unknown tag");
  Bytes refused = Wire(ServiceMessage(Refused{WireRefusal::kLimit}));
  refused[4] = std::byte{0};
  CHECK(ServiceReason(refused) == "unknown tag");
  refused[4] = std::byte{6};
  CHECK(ServiceReason(refused) == "unknown tag");
}

void TestAnEntryKindAnOperationAndAConversionThatAreUnknownAreRejected() {
  SchemaTree tree;
  tree.version = 2;
  tree.Add(
      Spec("a", Kind{.base = Base::kBool, .list = false}, Value::Bool(false)));
  tree.steps.push_back(MigrationStep{
      .from = 1,
      .ops = {ConvertOp{.path = "a", .conversion = Conversion::kToList}}});
  const Bytes good = Wire(ClientMessage(
      Open{.scope = WireScope::kEdition, .name = "n", .schema = tree}));
  CHECK(ClientReason(good).empty());
  const std::size_t entry_kind = 4 + 1 + (2 + 1) + 6 + 1;
  Bytes kind = good;
  CHECK(kind[entry_kind] == std::byte{1});
  for (const int bad : {7, 0x20, 0x11 + 6, 0x80}) {
    kind[entry_kind] = static_cast<std::byte>(bad);
    CHECK(ClientReason(kind) == "unknown tag");
  }
  Bytes operation = good;
  operation[good.size() - 1 - 3 - 1] = std::byte{9};
  CHECK(ClientReason(operation) == "unknown tag");
  Bytes conversion = good;
  conversion[good.size() - 1] = std::byte{6};
  CHECK(ClientReason(conversion) == "unknown tag");
}

SchemaTree GroupsOnly(std::size_t count) {
  SchemaTree tree;
  tree.version = 1;
  for (std::size_t i = 0; i < count; ++i) {
    tree.Add(GroupSpec("g" + std::to_string(i)));
  }
  return tree;
}

void TestACountPastItsLimitIsRejectedAndAtItsLimitTaken() {
  CHECK(ClientReason(Wire(ClientMessage(
                         Open{WireScope::kEdition, "n", GroupsOnly(512)})))
            .empty());
  CHECK(ClientReason(Wire(
            ClientMessage(Open{WireScope::kEdition, "n", GroupsOnly(513)}))) ==
        "count past a limit");
}

Bytes OpenWithEnumNames(std::size_t count) {
  Constraints limits;
  for (std::size_t i = 0; i < count; ++i) {
    limits.enum_names.push_back("n" + std::to_string(i));
  }
  SchemaTree tree;
  tree.version = 1;
  tree.Add(Spec("e", Kind{.base = Base::kEnum, .list = false},
                Value::String("n0"), limits));
  return Wire(ClientMessage(
      Open{.scope = WireScope::kEdition, .name = "n", .schema = tree}));
}

Bytes WriteOfAList(std::size_t count) {
  return Wire(ClientMessage(Write{
      .handle = 1,
      .keys = {KeyValue{
          .path = "l",
          .value = Value::List(std::vector<Scalar>(count, Scalar(true)))}}}));
}

Bytes WriteOfKeys(std::size_t count) {
  return Wire(ClientMessage(
      Write{.handle = 1,
            .keys = std::vector<KeyValue>(
                count, KeyValue{.path = "k", .value = Value::Bool(true)})}));
}

Bytes OpenedOfValues(std::size_t count) {
  return Wire(ServiceMessage(Opened{
      .handle = 1, .values = std::vector<Value>(count, Value::Bool(true))}));
}

void TestTheNamesOfAnEnumHaveALimit() {
  CHECK(ClientReason(OpenWithEnumNames(64)).empty());
  CHECK(ClientReason(OpenWithEnumNames(65)) == "count past a limit");
}

void TestTheElementsOfAListHaveALimit() {
  CHECK(ClientReason(WriteOfAList(256)).empty());
  CHECK(ClientReason(WriteOfAList(257)) == "count past a limit");
}

void TestTheKeysOfAWriteAndTheValuesOfAnOpenedHaveALimit() {
  CHECK(ClientReason(WriteOfKeys(512)).empty());
  CHECK(ClientReason(WriteOfKeys(513)) == "count past a limit");
  CHECK(ServiceReason(OpenedOfValues(512)).empty());
  CHECK(ServiceReason(OpenedOfValues(513)) == "count past a limit");
}

void TestAMessageOf64KiBIsTakenAndOneByteMoreIsRejected() {
  // 4 + 4 + 2 for the header, the handle and the count, then a path of one
  // byte (3 bytes), a tag, a length and the text.
  const std::size_t text = 65536 - (4 + 4 + 2 + 3 + 1 + 2);
  const Bytes exact = Wire(ClientMessage(Write{
      .handle = 1,
      .keys = {KeyValue{.path = "k",
                        .value = Value::String(std::string(text, 'x'))}}}));
  CHECK(exact.size() == 65536);
  CHECK(ClientReason(exact).empty());
  Bytes more = exact;
  more.push_back(std::byte{0});
  CHECK(ClientReason(more) == "message too long");
  CHECK(ClientReason(Bytes(70000, std::byte{0})) == "message too long");
}

void TestAnEntryNestedWrongIsRejected() {
  const SchemaTree tree = GroupsOnly(1);
  const Bytes good = Wire(ClientMessage(
      Open{.scope = WireScope::kEdition, .name = "n", .schema = tree}));
  const std::size_t depth = 4 + 1 + (2 + 1) + 6;
  Bytes deeper = good;
  CHECK(deeper[depth] == std::byte{0});
  deeper[depth] = std::byte{1};
  CHECK(ClientReason(deeper) == "bad structure");
  SchemaTree under_a_key;
  under_a_key.version = 1;
  under_a_key.Add(
      Spec("a", Kind{.base = Base::kBool, .list = false}, Value::Bool(true)));
  const Bytes child = Wire(ClientMessage(
      Open{.scope = WireScope::kEdition, .name = "n", .schema = under_a_key}));
  // A second entry one level down, under a key.
  SchemaTree two;
  two.version = 1;
  two.Add(
      Spec("a", Kind{.base = Base::kBool, .list = false}, Value::Bool(true)));
  two.Add(
      Spec("b", Kind{.base = Base::kBool, .list = false}, Value::Bool(true)));
  Bytes pair = Wire(ClientMessage(
      Open{.scope = WireScope::kEdition, .name = "n", .schema = two}));
  const std::size_t second = 4 + 1 + (2 + 1) + 6 + (1 + 1 + 3 + 1 + 2);
  CHECK(pair[second] == std::byte{0});
  pair[second] = std::byte{1};
  CHECK(ClientReason(pair) == "bad structure");
  CHECK(!child.empty());
}

void TestADepthCannotJumpPastTheLastGroupsChild() {
  SchemaTree tree;
  tree.version = 1;
  tree.Add(GroupSpec("g"));
  tree.Add(GroupSpec("g/h"));
  Bytes bytes = Wire(ClientMessage(
      Open{.scope = WireScope::kEdition, .name = "n", .schema = tree}));
  CHECK(ClientReason(bytes).empty());
  const std::size_t second = 4 + 1 + (2 + 1) + 6 + (1 + 1 + 3);
  CHECK(bytes[second] == std::byte{1});
  bytes[second] = std::byte{2};
  CHECK(ClientReason(bytes) == "bad structure");
}

void TestADecodedEntryHasItsPathFromItsParents() {
  SchemaTree tree;
  tree.version = 1;
  tree.Add(GroupSpec("a"));
  tree.Add(GroupSpec("a/b"));
  tree.Add(Spec("a/b/c", Kind{.base = Base::kBool, .list = false},
                Value::Bool(true)));
  tree.Add(
      Spec("a/d", Kind{.base = Base::kBool, .list = false}, Value::Bool(true)));
  tree.Add(
      Spec("e", Kind{.base = Base::kBool, .list = false}, Value::Bool(true)));
  const auto decoded = DecodeClient(Wire(ClientMessage(
      Open{.scope = WireScope::kEdition, .name = "n", .schema = tree})));
  CHECK(decoded.has_value());
  if (decoded) {
    const SchemaTree &back = std::get<Open>(*decoded).schema;
    CHECK(back.entries[2].path == "a/b/c");
    CHECK(back.entries[3].path == "a/d");
    CHECK(back.entries[4].path == "e");
    CHECK(back.KeyCount() == 3);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestHelloRoundTripsAndIsTheDesignsBytes();
  TestOpenRoundTripsWithAnySchemaAndEachScope();
  TestOpenIsItsHeaderItsScopeItsNameAndTheSchema();
  TestTheSizeOfEachSchemaIsWhatItsEncodingTakes();
  TestAnOpenAddsNoDetailOfAKeyOtherThanItsKindUses();
  TestWriteRoundTripsEachKindOfValue();
  TestWriteIsItsHandleItsCountAndEachKeysPathAndValue();
  TestCloseRoundTripsAndIsItsHandle();
  TestWelcomeRoundTripsAndIsItsVersion();
  TestRefusedRoundTripsEachRefusal();
  TestOpenedRoundTripsItsValuesByKey();
  TestOpenedIsItsHandleItsCountAndEachValueAsEncodedSizeSays();
  TestWrittenCarriesEachRejectedKeyWithTheValueTheServiceHolds();
  TestChangedCarriesEachKeyWithItsEffectiveValue();
  TestSpecialDoublesReadBackAsTheyWere();
  TestAnEmptyOrCutMessageIsTruncated();
  TestEveryProperPrefixOfAClientMessageIsRejected();
  TestEveryProperPrefixOfAServiceMessageIsRejected();
  TestTrailingBytesAreRejected();
  TestANonzeroFlagIsRejected();
  TestAnUnknownMessageKindIsRejected();
  TestEachDecoderRefusesTheOtherSidesMessages();
  TestAStringThatIsNotUtf8IsRejectedWhereverItSits();
  TestAValueTagThatIsUnknownIsRejected();
  TestABoolThatIsNeitherZeroNorOneIsRejected();
  TestAListElementTagThatIsUnknownOrNotAScalarIsRejected();
  TestAScopeARefusalAndAConversionThatAreUnknownAreRejected();
  TestAnEntryKindAnOperationAndAConversionThatAreUnknownAreRejected();
  TestACountPastItsLimitIsRejectedAndAtItsLimitTaken();
  TestTheNamesOfAnEnumHaveALimit();
  TestTheElementsOfAListHaveALimit();
  TestTheKeysOfAWriteAndTheValuesOfAnOpenedHaveALimit();
  TestAMessageOf64KiBIsTakenAndOneByteMoreIsRejected();
  TestAnEntryNestedWrongIsRejected();
  TestADepthCannotJumpPastTheLastGroupsChild();
  TestADecodedEntryHasItsPathFromItsParents();
  return check_status();
}
