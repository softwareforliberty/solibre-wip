// Covers: pinned-folders R16
//
// What a connection holds: the order, the one newest `changed` after the last
// answer, and when it is too much.
#include "service/core/outbox.h"

#include <cstddef>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "core/wire.h"

// The limits are the spec's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::pinned_places::Packet;
using solibre::pinned_places::service::Outbox;

constexpr std::size_t kKiB = 1024;
constexpr std::size_t kBigPacket = 64 * kKiB;
constexpr std::size_t kHalfPacket = 32 * kKiB;
constexpr std::size_t kLargePacket = 40 * kKiB;

// A packet of `size` bytes, all `mark`.
Packet Of(int mark, std::size_t size = 1) {
  Packet packet(size, static_cast<std::byte>(mark));
  return packet;
}

// What `outbox` holds, first to last, by each packet's first byte; empties it.
std::vector<int> Drained(Outbox &outbox) {
  std::vector<int> marks;
  while (const Packet *front = outbox.Front()) {
    marks.push_back(static_cast<int>(front->front()));
    outbox.Pop();
  }
  return marks;
}

void TestPacketsComeOutInTheOrderTheyWentIn() {
  Outbox outbox;
  CHECK(outbox.Empty());
  CHECK(outbox.Front() == nullptr);
  outbox.PushAnswer(Of(1));
  outbox.PushChanged(Of(2));
  outbox.PushAnswer(Of(3));
  CHECK(!outbox.Empty());
  CHECK((Drained(outbox) == std::vector<int>{1, 2, 3}));
  CHECK(outbox.Empty());
}

void TestAChangedReplacesTheHeldChangedAfterTheLastAnswer() {
  Outbox outbox;
  outbox.PushAnswer(Of(1));
  outbox.PushChanged(Of(2));
  outbox.PushChanged(Of(3));
  CHECK((Drained(outbox) == std::vector<int>{1, 3}));
}

void TestAChangedNeverReplacesOneBeforeAnAnswer() {
  Outbox outbox;
  outbox.PushChanged(Of(1));
  outbox.PushAnswer(Of(2));
  outbox.PushChanged(Of(3));
  outbox.PushChanged(Of(4));
  CHECK((Drained(outbox) == std::vector<int>{1, 2, 4}));
}

void TestAChangedWithNoAnswerHeldReplacesTheHeldChanged() {
  Outbox outbox;
  outbox.PushChanged(Of(1));
  outbox.PushChanged(Of(2));
  CHECK((Drained(outbox) == std::vector<int>{2}));
}

void TestPast64AnswersIsOverfull() {
  Outbox outbox;
  for (int i = 0; i < 64; ++i) {
    outbox.PushAnswer(Of(i));
  }
  CHECK(!outbox.Overfull());
  outbox.PushAnswer(Of(64));
  CHECK(outbox.Overfull());
  outbox.Pop();
  CHECK(!outbox.Overfull());
}

void TestPast64KiBIsOverfull() {
  Outbox outbox;
  outbox.PushAnswer(Of(1, kBigPacket));
  CHECK(!outbox.Overfull());
  outbox.PushChanged(Of(2));
  CHECK(outbox.Overfull());
  outbox.Pop();
  CHECK(!outbox.Overfull());
}

void TestAReplacedChangedStopsCountingItsBytes() {
  Outbox outbox;
  outbox.PushAnswer(Of(1, kHalfPacket));
  outbox.PushChanged(Of(2, kHalfPacket));
  outbox.PushChanged(Of(3, kHalfPacket));
  CHECK(!outbox.Overfull());
}

void TestChangedsAreNotAnswersInTheCount() {
  Outbox outbox;
  for (int i = 0; i < 100; ++i) {
    outbox.PushChanged(Of(i));
    outbox.PushAnswer(Of(i));
    outbox.Pop();
  }
  CHECK(!outbox.Overfull());
}

void TestClearDropsEverything() {
  Outbox outbox;
  outbox.PushAnswer(Of(1, kLargePacket));
  outbox.PushAnswer(Of(2, kLargePacket));
  CHECK(outbox.Overfull());
  outbox.Clear();
  CHECK(outbox.Empty());
  CHECK(!outbox.Overfull());
  outbox.PushChanged(Of(3));
  CHECK((Drained(outbox) == std::vector<int>{3}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestPacketsComeOutInTheOrderTheyWentIn();
  TestAChangedReplacesTheHeldChangedAfterTheLastAnswer();
  TestAChangedNeverReplacesOneBeforeAnAnswer();
  TestAChangedWithNoAnswerHeldReplacesTheHeldChanged();
  TestPast64AnswersIsOverfull();
  TestPast64KiBIsOverfull();
  TestAReplacedChangedStopsCountingItsBytes();
  TestChangedsAreNotAnswersInTheCount();
  TestClearDropsEverything();
  return check_status();
}
