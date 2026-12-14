// Covers: config-service R46
//
// The messages held for a connection: replies in order, a handle's held
// change events merged by key only when asked, the bytes counted on every
// change, and the point past which a connection is ended.
#include "service/core/outbox.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "core/protocol.h"
#include "core/types.h"

// The limits are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::Changed;
using solibre::config::Encode;
using solibre::config::KeyValue;
using solibre::config::Outbox;
using solibre::config::ServiceMessage;
using solibre::config::Value;
using solibre::config::Welcome;

KeyValue Pair(const std::string &path, Value value) {
  return KeyValue{.path = path, .value = std::move(value)};
}

std::vector<std::byte> Front(const Outbox &outbox) {
  const auto bytes = outbox.Front();
  return {bytes.begin(), bytes.end()};
}

ServiceMessage ChangedOf(std::uint32_t handle, std::vector<KeyValue> keys) {
  return ServiceMessage(Changed{.handle = handle, .changed = std::move(keys)});
}

void TestRepliesComeOutInTheOrderTheyWentIn() {
  Outbox outbox;
  outbox.PushReply(ServiceMessage(Welcome{.version = 1}));
  outbox.PushReply(ServiceMessage(Welcome{.version = 2}));
  CHECK(outbox.Held() == 2);
  CHECK(Front(outbox) == Encode(ServiceMessage(Welcome{.version = 1})));
  outbox.Pop();
  CHECK(Front(outbox) == Encode(ServiceMessage(Welcome{.version = 2})));
  outbox.Pop();
  CHECK(outbox.Empty());
  CHECK(outbox.Bytes() == 0);
}

void TestAChangeEventIsEncodedAsTheMessageItIs() {
  Outbox outbox;
  outbox.PushChanged(3, {Pair("a", Value::Int(1))}, false);
  CHECK(Front(outbox) == Encode(ChangedOf(3, {Pair("a", Value::Int(1))})));
}

void TestWithNoMergeEveryChangeEventIsAMessage() {
  Outbox outbox;
  outbox.PushChanged(1, {Pair("a", Value::Int(1))}, false);
  outbox.PushChanged(1, {Pair("a", Value::Int(2))}, false);
  CHECK(outbox.Held() == 2);
}

void TestMergedChangeEventsOfOneHandleMakeOneWithEachKeysLatestValue() {
  Outbox outbox;
  outbox.PushChanged(1, {Pair("a", Value::Int(1)), Pair("b", Value::Int(1))},
                     true);
  outbox.PushChanged(1, {Pair("b", Value::Int(2)), Pair("c", Value::Int(3))},
                     true);
  CHECK(outbox.Held() == 1);
  CHECK(Front(outbox) ==
        Encode(ChangedOf(1, {Pair("a", Value::Int(1)), Pair("b", Value::Int(2)),
                             Pair("c", Value::Int(3))})));
}

void TestAChangeEventIsNotMergedIntoAnotherHandlesOrAReply() {
  Outbox outbox;
  outbox.PushChanged(1, {Pair("a", Value::Int(1))}, true);
  outbox.PushChanged(2, {Pair("a", Value::Int(2))}, true);
  outbox.PushReply(ServiceMessage(Welcome{.version = 1}));
  outbox.PushChanged(2, {Pair("a", Value::Int(3))}, true);
  CHECK(outbox.Held() == 4);
}

void TestAlternatingHandlesEachMergeIntoTheirOwnHeldEvent() {
  Outbox outbox;
  for (int i = 0; i < 100; ++i) {
    outbox.PushChanged(1, {Pair("a", Value::Int(i))}, true);
    outbox.PushChanged(2, {Pair("b", Value::Int(i))}, true);
  }
  CHECK(outbox.Held() == 2);
  CHECK(Front(outbox) == Encode(ChangedOf(1, {Pair("a", Value::Int(99))})));
  outbox.Pop();
  CHECK(Front(outbox) == Encode(ChangedOf(2, {Pair("b", Value::Int(99))})));
}

void TestAChangeEventIsNeverMergedAcrossAReply() {
  Outbox outbox;
  outbox.PushChanged(1, {Pair("a", Value::Int(1))}, true);
  outbox.PushReply(ServiceMessage(Welcome{.version = 1}));
  outbox.PushChanged(1, {Pair("a", Value::Int(2))}, true);
  CHECK(outbox.Held() == 3);
}

void TestChangeEventsDoNotCountAgainstThe64Replies() {
  Outbox outbox;
  for (int i = 0; i < 64; ++i) {
    outbox.PushReply(ServiceMessage(Welcome{.version = 1}));
    outbox.PushChanged(static_cast<std::uint32_t>(i),
                       {Pair("a", Value::Int(i))}, true);
  }
  CHECK(outbox.Held() == 128);
  CHECK(!outbox.Overfull());
  outbox.PushReply(ServiceMessage(Welcome{.version = 1}));
  CHECK(outbox.Overfull());
  outbox.Pop();
  outbox.Pop();
  CHECK(!outbox.Overfull());
}

void TestTheBytesAreCountedOnPushMergeAndPop() {
  Outbox outbox;
  outbox.PushReply(ServiceMessage(Welcome{.version = 1}));
  const std::size_t reply = outbox.Bytes();
  CHECK(reply > 0);
  outbox.PushChanged(1, {Pair("s", Value::String("x"))}, true);
  const std::size_t one = outbox.Bytes();
  CHECK(one > reply);
  outbox.PushChanged(1, {Pair("s", Value::String(std::string(100, 'y')))},
                     true);
  CHECK(outbox.Bytes() == one + 99);
  outbox.Pop();
  CHECK(outbox.Bytes() == one + 99 - reply);
  outbox.Pop();
  CHECK(outbox.Bytes() == 0);
}

void TestMoreThan64MessagesHeldIsOverfull() {
  Outbox outbox;
  for (int i = 0; i < 64; ++i) {
    outbox.PushReply(ServiceMessage(Welcome{.version = 1}));
  }
  CHECK(!outbox.Overfull());
  outbox.PushReply(ServiceMessage(Welcome{.version = 1}));
  CHECK(outbox.Overfull());
  outbox.Pop();
  CHECK(!outbox.Overfull());
}

void TestMoreThan256KiBHeldIsOverfull() {
  Outbox outbox;
  const std::string big(60000, 'v');
  for (int i = 0; i < 4; ++i) {
    outbox.PushChanged(static_cast<std::uint32_t>(i),
                       {Pair("s", Value::String(big))}, false);
  }
  CHECK(!outbox.Overfull());
  outbox.PushChanged(9, {Pair("s", Value::String(big))}, false);
  CHECK(outbox.Bytes() > Outbox::kMaxBytes);
  CHECK(outbox.Overfull());
}

void TestExactly256KiBHeldIsNotOverfullAndOneByteMoreIs() {
  Outbox outbox;
  outbox.PushChanged(1, {Pair("s", Value::String(""))}, false);
  const std::size_t empty = outbox.Bytes();
  outbox.Pop();
  // A string of n bytes makes the message n bytes longer.
  outbox.PushChanged(
      1,
      {Pair("s", Value::String(std::string(Outbox::kMaxBytes - empty, 'v')))},
      false);
  CHECK(outbox.Bytes() == Outbox::kMaxBytes);
  CHECK(!outbox.Overfull());
  outbox.PushChanged(2, {Pair("s", Value::String(""))}, false);
  CHECK(outbox.Overfull());
}

void TestAMergeThatGrowsTheHeldBytesPastTheLimitIsOverfull() {
  Outbox outbox;
  const std::string big(60000, 'v');
  for (std::uint32_t i = 0; i < 4; ++i) {
    outbox.PushChanged(i, {Pair("s", Value::String(big))}, false);
  }
  outbox.PushChanged(9, {Pair("a", Value::Int(1))}, true);
  CHECK(!outbox.Overfull());
  outbox.PushChanged(9, {Pair("s", Value::String(big))}, true);
  CHECK(outbox.Overfull());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestRepliesComeOutInTheOrderTheyWentIn();
  TestAChangeEventIsEncodedAsTheMessageItIs();
  TestWithNoMergeEveryChangeEventIsAMessage();
  TestMergedChangeEventsOfOneHandleMakeOneWithEachKeysLatestValue();
  TestAChangeEventIsNotMergedIntoAnotherHandlesOrAReply();
  TestAlternatingHandlesEachMergeIntoTheirOwnHeldEvent();
  TestAChangeEventIsNeverMergedAcrossAReply();
  TestChangeEventsDoNotCountAgainstThe64Replies();
  TestTheBytesAreCountedOnPushMergeAndPop();
  TestMoreThan64MessagesHeldIsOverfull();
  TestMoreThan256KiBHeldIsOverfull();
  TestExactly256KiBHeldIsNotOverfullAndOneByteMoreIs();
  TestAMergeThatGrowsTheHeldBytesPastTheLimitIsOverfull();
  return check_status();
}
